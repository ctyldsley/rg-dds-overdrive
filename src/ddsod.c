// libddsod: LCD overdrive inside SurfaceFlinger for the Anbernic RG DDS.
//
// Preloaded into surfaceflinger. Wraps a handful of EGL/GLES entry points so it can
// recognise the compositor's final per-display render target and, just before the
// frame's fence is created, rewrite it in place: each pixel that changed since the
// previous frame is replaced by the value from a measured overdrive table (lut.h),
// indexed by its previous and new level. No extra frame of latency: the corrected
// pixels go out in the same refresh.
//
// persist.ddsod.mode   0 off (not even loaded), 1 loaded/passthrough, 2 log only, 3 overdrive
// persist.ddsod.rise   strength of the table for brightening pixels, percent (default 100)
// persist.ddsod.fall   strength of the table for darkening pixels, percent (default 115:
//                      the table as measured is slightly gentle on falls to dark greys)
// persist.ddsod.split  1 = correct only half of each screen (side-by-side comparison)
// persist.ddsod.stats  1 = log frame statistics once a second
// persist.ddsod.saturation  colour strength in percent, see repaint.c (default: leave alone)
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <android/log.h>
#include <sys/system_properties.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <fcntl.h>

#include "lut.h"

#define TAG "ddsod"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, TAG, __VA_ARGS__)
#define EXPORT __attribute__((visibility("default")))

static int g_mode = 1;
static int g_split;
static float g_rise = 1.0f, g_fall = 1.15f;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_logbudget = 400;

static int prop_int(const char *name, int def) {
    char v[PROP_VALUE_MAX] = "";
    if (__system_property_get(name, v) <= 0) return def;
    return atoi(v);
}
static void read_props(void) {
    g_mode = prop_int("persist.ddsod.mode", 1);
    g_rise = prop_int("persist.ddsod.rise", 100) / 100.0f;
    g_fall = prop_int("persist.ddsod.fall", 115) / 100.0f;
    g_split = prop_int("persist.ddsod.split", 0); // debug: correct only half of each screen
}

// ---- real entry points -------------------------------------------------------------
static EGLImageKHR (*r_eglCreateImageKHR)(EGLDisplay, EGLContext, EGLenum, EGLClientBuffer, const EGLint *);
static EGLBoolean (*r_eglDestroyImageKHR)(EGLDisplay, EGLImageKHR);
static EGLSyncKHR (*r_eglCreateSyncKHR)(EGLDisplay, EGLenum, const EGLint *);
static __eglMustCastToProperFunctionPointerType (*r_eglGetProcAddress)(const char *);
static void (*r_glEGLImageTargetTexture2DOES)(GLenum, GLeglImageOES);
static void (*r_glFramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
static void (*r_glBindFramebuffer)(GLenum, GLuint);
static void (*r_glDeleteTextures)(GLsizei, const GLuint *);
static void (*r_glDeleteFramebuffers)(GLsizei, const GLuint *);

static void resolve(void) {
    static int done;
    if (done) return;
    r_eglCreateImageKHR = dlsym(RTLD_NEXT, "eglCreateImageKHR");
    r_eglDestroyImageKHR = dlsym(RTLD_NEXT, "eglDestroyImageKHR");
    r_eglCreateSyncKHR = dlsym(RTLD_NEXT, "eglCreateSyncKHR");
    r_eglGetProcAddress = dlsym(RTLD_NEXT, "eglGetProcAddress");
    r_glEGLImageTargetTexture2DOES = dlsym(RTLD_NEXT, "glEGLImageTargetTexture2DOES");
    r_glFramebufferTexture2D = dlsym(RTLD_NEXT, "glFramebufferTexture2D");
    r_glBindFramebuffer = dlsym(RTLD_NEXT, "glBindFramebuffer");
    r_glDeleteTextures = dlsym(RTLD_NEXT, "glDeleteTextures");
    r_glDeleteFramebuffers = dlsym(RTLD_NEXT, "glDeleteFramebuffers");
    done = 1;
}

__attribute__((constructor)) static void init(void) {
    read_props();
    resolve();
    LOGI("loaded into pid %d, mode=%d rise=%.2f fall=%.2f", getpid(), g_mode, g_rise, g_fall);
}

// ---- tracking tables ---------------------------------------------------------------
#define N 96
typedef struct { void *img; int w, h, fmt; uint64_t usage; } ImgRec;
typedef struct { GLuint tex; int w, h, fmt; uint64_t usage; } TexRec;
typedef struct { GLuint fbo, tex; int w, h; int target; } FboRec;
static ImgRec g_img[N];
static TexRec g_tex[N];
static FboRec g_fbo[N];
static int g_pending = -1; // index into g_fbo of a display target bound for drawing this frame

static int is_display_size(int w, int h) {
    return w == 720 && (h == 1200 || h == 960);
}

// ANativeWindowBuffer (LP64): magic@0, width@56, height@60, format@68, usage@104
static int describe(EGLClientBuffer b, int *w, int *h, int *fmt, uint64_t *usage) {
    const uint8_t *p = (const uint8_t *)b;
    if (!p) return 0;
    int32_t magic;
    memcpy(&magic, p, 4);
    if (magic != 0x5f626672) return 0; // '_bfr'
    memcpy(w, p + 56, 4);
    memcpy(h, p + 60, 4);
    memcpy(fmt, p + 68, 4);
    memcpy(usage, p + 104, 8);
    return 1;
}

// ---- overdrive pass ----------------------------------------------------------------
typedef struct {
    int w, h, valid;
    GLuint texC, texP, fboC, fboP;
    GLuint query[2];
    int qpending[2], qidx;
    int still; // consecutive frames known to have no change
} Disp;
static Disp g_disp[2];
static EGLContext g_ctx = EGL_NO_CONTEXT;
static GLuint g_prog, g_vao, g_lut;
static GLint g_uK, g_uSplit;
static unsigned g_frames, g_qmiss, g_qany;

static const char *VS =
    "#version 300 es\n"
    "void main(){ vec2 p=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));"
    " gl_Position=vec4(p*2.0-1.0,0.0,1.0); }\n";
#define LUT_STR2(x) #x
#define LUT_STR(x) LUT_STR2(x)
#define LUT_N_STR LUT_STR(DDSOD_LUT_N)
static const char *FS =
    "#version 300 es\n"
    "precision highp float;\n"
    "uniform sampler2D uC; uniform sampler2D uP; uniform sampler2D uL;\n"
    "uniform vec2 uK; uniform float uSplit; out vec4 o;\n"
    "const float N=float(" LUT_N_STR ");\n"
    "float od(float c,float p){ return texture(uL,vec2(c,p)*((N-1.0)/N)+0.5/N).r; }\n"
    "void main(){ ivec2 xy=ivec2(gl_FragCoord.xy);\n"
    " if(uSplit>0.0 && gl_FragCoord.y>uSplit) discard;\n"
    " vec4 c=texelFetch(uC,xy,0); vec3 p=texelFetch(uP,xy,0).rgb; vec3 d=c.rgb-p;\n"
    " if(all(lessThan(abs(d),vec3(0.003)))) discard;\n"
    " vec3 t=vec3(od(c.r,p.r),od(c.g,p.g),od(c.b,p.b));\n"
    " vec3 k=mix(vec3(uK.y),vec3(uK.x),step(0.0,d));\n"
    " o=vec4(clamp(c.rgb+k*(t-c.rgb),0.0,1.0),c.a); }\n";

static GLuint compile(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512] = "";
        glGetShaderInfoLog(s, sizeof log, NULL, log);
        LOGI("shader compile failed: %s", log);
        return 0;
    }
    return s;
}

// The overdrive table as a texture: x = new level, y = previous level. The built-in table
// can be replaced, without rebuilding, by a raw file of the same size in the module.
#define LUT_FILE "/system/etc/ddsod_lut.bin"
static GLuint make_lut(void) {
    static unsigned char file[DDSOD_LUT_N * DDSOD_LUT_N];
    const unsigned char *data = ddsod_lut;
    int fd = open(LUT_FILE, O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        if (read(fd, file, sizeof file) == (ssize_t)sizeof file) { data = file; LOGI("using table from " LUT_FILE); }
        close(fd);
    }
    // Upload with known unpack state, then put the renderer's own state back.
    GLint al, rl, sp, sr, pbo, tex;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &al);
    glGetIntegerv(GL_UNPACK_ROW_LENGTH, &rl);
    glGetIntegerv(GL_UNPACK_SKIP_PIXELS, &sp);
    glGetIntegerv(GL_UNPACK_SKIP_ROWS, &sr);
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &pbo);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, DDSOD_LUT_N, DDSOD_LUT_N, 0, GL_RED, GL_UNSIGNED_BYTE, data);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, (GLuint)tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, al);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, rl);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, sp);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, sr);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, (GLuint)pbo);
    return t;
}

static int ensure_program(void) {
    if (g_prog) return 1;
    GLuint vs = compile(GL_VERTEX_SHADER, VS), fs = compile(GL_FRAGMENT_SHADER, FS);
    if (!vs || !fs) return 0;
    GLuint p = glCreateProgram();
    glAttachShader(p, vs);
    glAttachShader(p, fs);
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { LOGI("program link failed"); return 0; }
    GLint cur = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &cur);
    glUseProgram(p);
    glUniform1i(glGetUniformLocation(p, "uC"), 0);
    glUniform1i(glGetUniformLocation(p, "uP"), 1);
    glUniform1i(glGetUniformLocation(p, "uL"), 2);
    g_uK = glGetUniformLocation(p, "uK");
    g_uSplit = glGetUniformLocation(p, "uSplit");
    glUseProgram(cur);
    glGenVertexArrays(1, &g_vao);
    g_lut = make_lut();
    g_prog = p;
    return 1;
}

static GLuint make_tex(int w, int h) {
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

static Disp *ensure_disp(int w, int h) {
    Disp *d = &g_disp[h == 1200 ? 0 : 1];
    if (d->w == w && d->h == h) return d;
    memset(d, 0, sizeof *d);
    d->w = w; d->h = h;
    d->texC = make_tex(w, h);
    d->texP = make_tex(w, h);
    GLuint f[2];
    glGenFramebuffers(2, f);
    d->fboC = f[0]; d->fboP = f[1];
    r_glBindFramebuffer(GL_FRAMEBUFFER, d->fboC);
    r_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, d->texC, 0);
    r_glBindFramebuffer(GL_FRAMEBUFFER, d->fboP);
    r_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, d->texP, 0);
    glGenQueries(2, d->query);
    LOGI("display state created %dx%d", w, h);
    return d;
}

#ifdef DDSOD_PROBE
// Developer build only: log what the compositor hands over at the centres of a 4x3 grid.
static void probe(int w, int h) {
    char line[400]; int n = 0;
    for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) {
        unsigned char p[4];
        glReadPixels(w * (2 * r + 1) / 6, h * (2 * c + 1) / 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
        n += snprintf(line + n, sizeof line - n, " %d,%d,%d", p[0], p[1], p[2]);
    }
    LOGI("probe %dx%d:%s", w, h, line);
}
#endif

void ddsod_request_frame(void); // repaint.c
void ddsod_start(void);
void ddsod_repaint_stats(unsigned *sent, unsigned *failed);

static void overdrive(FboRec *t) {
    EGLContext ctx = eglGetCurrentContext();
    if (g_ctx == EGL_NO_CONTEXT) g_ctx = ctx;
    if (ctx != g_ctx) return;

    // ---- save the state Skia believes it owns
    GLint dfb, rfb, prog, vao, act, tex0, tex1, tex2, smp0, smp1, smp2, vp[4];
    GLboolean sc, bl, dp, st, cf, rd, cm[4];
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &dfb);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &rfb);
    glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &act);
    glGetIntegerv(GL_VIEWPORT, vp);
    glGetBooleanv(GL_COLOR_WRITEMASK, cm);
    sc = glIsEnabled(GL_SCISSOR_TEST); bl = glIsEnabled(GL_BLEND);
    dp = glIsEnabled(GL_DEPTH_TEST);   st = glIsEnabled(GL_STENCIL_TEST);
    cf = glIsEnabled(GL_CULL_FACE);    rd = glIsEnabled(GL_RASTERIZER_DISCARD);
    glActiveTexture(GL_TEXTURE2);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex2);
    glGetIntegerv(GL_SAMPLER_BINDING, &smp2);
    glActiveTexture(GL_TEXTURE1);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex1);
    glGetIntegerv(GL_SAMPLER_BINDING, &smp1);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex0);
    glGetIntegerv(GL_SAMPLER_BINDING, &smp0);

    int requested = 0;
    if (ensure_program()) {
        Disp *d = ensure_disp(t->w, t->h);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_RASTERIZER_DISCARD);
        glColorMask(1, 1, 1, 1);
        // cur (as composed) -> texC
        r_glBindFramebuffer(GL_READ_FRAMEBUFFER, t->fbo);
        r_glBindFramebuffer(GL_DRAW_FRAMEBUFFER, d->fboC);
        glBlitFramebuffer(0, 0, d->w, d->h, 0, 0, d->w, d->h, GL_COLOR_BUFFER_BIT, GL_NEAREST);

#ifdef DDSOD_PROBE
        if (d->h == 1200) { r_glBindFramebuffer(GL_READ_FRAMEBUFFER, d->fboC); probe(d->w, d->h); }
#endif

        // Did earlier frames change anything? (non-blocking; results arrive a frame late)
        int q = d->qidx;
        for (int i = 0; i < 2; i++) {
            if (!d->qpending[i]) continue;
            GLuint avail = 0, any = 1;
            glGetQueryObjectuiv(d->query[i], GL_QUERY_RESULT_AVAILABLE, &avail);
            if (!avail) { g_qmiss++; continue; }
            glGetQueryObjectuiv(d->query[i], GL_QUERY_RESULT, &any);
            d->qpending[i] = 0;
            if (any) { d->still = 0; g_qany++; } else d->still++;
        }

        if (d->valid) {
            glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST);
            glDisable(GL_STENCIL_TEST); glDisable(GL_CULL_FACE);
            r_glBindFramebuffer(GL_DRAW_FRAMEBUFFER, t->fbo);
            glViewport(0, 0, d->w, d->h);
            glUseProgram(g_prog);
            glUniform2f(g_uK, g_rise, g_fall);
            glUniform1f(g_uSplit, g_split ? d->h * 0.5f : 0.0f);
            glBindVertexArray(g_vao);
            glBindSampler(0, 0);
            glBindTexture(GL_TEXTURE_2D, d->texC);
            glActiveTexture(GL_TEXTURE1);
            glBindSampler(1, 0);
            glBindTexture(GL_TEXTURE_2D, d->texP);
            glActiveTexture(GL_TEXTURE2);
            glBindSampler(2, 0);
            glBindTexture(GL_TEXTURE_2D, g_lut);
            if (!d->qpending[q]) glBeginQuery(GL_ANY_SAMPLES_PASSED, d->query[q]);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            if (!d->qpending[q]) { glEndQuery(GL_ANY_SAMPLES_PASSED); d->qpending[q] = 1; }
            d->qidx ^= 1;
            // An overshoot may now be on screen. Make sure another frame follows, until
            // one is known to have been identical to its predecessor.
            if (d->still < 1) requested = 1;
        }
        // cur becomes prev
        GLuint x = d->texC; d->texC = d->texP; d->texP = x;
        x = d->fboC; d->fboC = d->fboP; d->fboP = x;
        d->valid = 1;
    }

    // ---- restore
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, tex2); glBindSampler(2, smp2);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, tex1); glBindSampler(1, smp1);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex0); glBindSampler(0, smp0);
    glActiveTexture(act);
    glBindVertexArray(vao);
    glUseProgram(prog);
    r_glBindFramebuffer(GL_DRAW_FRAMEBUFFER, dfb);
    r_glBindFramebuffer(GL_READ_FRAMEBUFFER, rfb);
    glViewport(vp[0], vp[1], vp[2], vp[3]);
    glColorMask(cm[0], cm[1], cm[2], cm[3]);
    if (sc) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);
    if (bl) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    if (dp) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
    if (st) glEnable(GL_STENCIL_TEST); else glDisable(GL_STENCIL_TEST);
    if (cf) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
    if (rd) glEnable(GL_RASTERIZER_DISCARD); else glDisable(GL_RASTERIZER_DISCARD);

    if (requested) ddsod_request_frame();
}

// ---- diagnostics: count draw calls between fences ------------------------------------
static unsigned g_draws;
#define COUNTED(ret, name, params, args) \
    EXPORT ret name params { static ret (*r) params; if (!r) r = dlsym(RTLD_NEXT, #name); g_draws++; r args; }
COUNTED(void, glDrawArrays, (GLenum m, GLint f, GLsizei c), (m, f, c))
COUNTED(void, glDrawElements, (GLenum m, GLsizei c, GLenum t, const void *i), (m, c, t, i))
COUNTED(void, glDrawRangeElements, (GLenum m, GLuint a, GLuint b, GLsizei c, GLenum t, const void *i), (m, a, b, c, t, i))
COUNTED(void, glDrawArraysInstanced, (GLenum m, GLint f, GLsizei c, GLsizei n), (m, f, c, n))
COUNTED(void, glDrawElementsInstanced, (GLenum m, GLsizei c, GLenum t, const void *i, GLsizei n), (m, c, t, i, n))
static unsigned g_flushes;
EXPORT void glFlush(void) { static void (*r)(void); if (!r) r = dlsym(RTLD_NEXT, "glFlush"); g_flushes++; r(); }

// ---- wrappers ----------------------------------------------------------------------
EXPORT EGLImageKHR eglCreateImageKHR(EGLDisplay dpy, EGLContext ctx, EGLenum target,
                                     EGLClientBuffer buffer, const EGLint *attrs) {
    resolve();
    EGLImageKHR img = r_eglCreateImageKHR(dpy, ctx, target, buffer, attrs);
    if (g_mode < 1 || img == EGL_NO_IMAGE_KHR || target != EGL_NATIVE_BUFFER_ANDROID) return img;
    int w, h, fmt; uint64_t usage;
    if (!describe(buffer, &w, &h, &fmt, &usage)) return img;
    pthread_mutex_lock(&g_lock);
    int slot = -1;
    for (int i = 0; i < N; i++) if (!g_img[i].img) { slot = i; break; }
    if (slot >= 0) g_img[slot] = (ImgRec){img, w, h, fmt, usage};
    pthread_mutex_unlock(&g_lock);
    if (g_mode == 2 && g_logbudget > 0 && is_display_size(w, h)) {
        g_logbudget--;
        LOGI("image %p %dx%d fmt=%d usage=0x%llx", img, w, h, fmt, (unsigned long long)usage);
    }
    return img;
}

EXPORT EGLBoolean eglDestroyImageKHR(EGLDisplay dpy, EGLImageKHR img) {
    resolve();
    if (g_mode >= 1) {
        pthread_mutex_lock(&g_lock);
        for (int i = 0; i < N; i++) if (g_img[i].img == img) g_img[i].img = NULL;
        pthread_mutex_unlock(&g_lock);
    }
    return r_eglDestroyImageKHR(dpy, img);
}

EXPORT void glEGLImageTargetTexture2DOES(GLenum target, GLeglImageOES image) {
    resolve();
    r_glEGLImageTargetTexture2DOES(target, image);
    if (g_mode < 1 || target != GL_TEXTURE_2D) return;
    GLint tex = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < N; i++) {
        if (g_img[i].img != image) continue;
        int slot = -1;
        for (int j = 0; j < N; j++) if (g_tex[j].tex == (GLuint)tex) { slot = j; break; }
        if (slot < 0) for (int j = 0; j < N; j++) if (!g_tex[j].tex) { slot = j; break; }
        if (slot >= 0) g_tex[slot] = (TexRec){(GLuint)tex, g_img[i].w, g_img[i].h, g_img[i].fmt, g_img[i].usage};
        break;
    }
    pthread_mutex_unlock(&g_lock);
}

EXPORT void glFramebufferTexture2D(GLenum target, GLenum attachment, GLenum textarget,
                                   GLuint texture, GLint level) {
    resolve();
    r_glFramebufferTexture2D(target, attachment, textarget, texture, level);
    if (g_mode < 1 || attachment != GL_COLOR_ATTACHMENT0) return;
    GLint fbo = 0;
    glGetIntegerv(target == GL_READ_FRAMEBUFFER ? GL_READ_FRAMEBUFFER_BINDING : GL_DRAW_FRAMEBUFFER_BINDING, &fbo);
    if (!fbo) return;
    pthread_mutex_lock(&g_lock);
    int slot = -1;
    for (int j = 0; j < N; j++) if (g_fbo[j].fbo == (GLuint)fbo) { slot = j; break; }
    TexRec *tr = NULL;
    if (texture) for (int j = 0; j < N; j++) if (g_tex[j].tex == texture) { tr = &g_tex[j]; break; }
    if (!tr) {
        if (slot >= 0) { if (g_pending == slot) g_pending = -1; g_fbo[slot].fbo = 0; }
    } else {
        if (slot < 0) for (int j = 0; j < N; j++) if (!g_fbo[j].fbo) { slot = j; break; }
        if (slot >= 0) {
            g_fbo[slot] = (FboRec){(GLuint)fbo, texture, tr->w, tr->h, is_display_size(tr->w, tr->h)};
            if (g_fbo[slot].target) g_pending = slot;
            if (g_mode == 2 && g_logbudget > 0) {
                g_logbudget--;
                LOGI("fbo %d <- tex %u %dx%d fmt=%d usage=0x%llx", fbo, texture, tr->w, tr->h,
                     tr->fmt, (unsigned long long)tr->usage);
            }
        }
    }
    pthread_mutex_unlock(&g_lock);
}

EXPORT void glBindFramebuffer(GLenum target, GLuint fbo) {
    resolve();
    r_glBindFramebuffer(target, fbo);
    if (g_mode < 1 || target == GL_READ_FRAMEBUFFER || !fbo) return;
    for (int j = 0; j < N; j++)
        if (g_fbo[j].fbo == fbo) { if (g_fbo[j].target) g_pending = j; break; }
}

EXPORT void glDeleteTextures(GLsizei n, const GLuint *t) {
    resolve();
    if (g_mode >= 1 && t) {
        pthread_mutex_lock(&g_lock);
        for (GLsizei k = 0; k < n; k++)
            for (int j = 0; j < N; j++) if (t[k] && g_tex[j].tex == t[k]) g_tex[j].tex = 0;
        pthread_mutex_unlock(&g_lock);
    }
    r_glDeleteTextures(n, t);
}

EXPORT void glDeleteFramebuffers(GLsizei n, const GLuint *f) {
    resolve();
    if (g_mode >= 1 && f) {
        pthread_mutex_lock(&g_lock);
        for (GLsizei k = 0; k < n; k++)
            for (int j = 0; j < N; j++)
                if (f[k] && g_fbo[j].fbo == f[k]) { if (g_pending == j) g_pending = -1; g_fbo[j].fbo = 0; }
        pthread_mutex_unlock(&g_lock);
    }
    r_glDeleteFramebuffers(n, f);
}

EXPORT EGLSyncKHR eglCreateSyncKHR(EGLDisplay dpy, EGLenum type, const EGLint *attrs) {
    resolve();
    if (type == EGL_SYNC_NATIVE_FENCE_ANDROID && (++g_frames & 63) == 0) {
        int old = g_mode;
        read_props();
        if (g_mode != old) { g_logbudget = 400; LOGI("mode %d -> %d", old, g_mode); }
    }
    if (type == EGL_SYNC_NATIVE_FENCE_ANDROID) { static int started; if (!started) { started = 1; ddsod_start(); } }
    if (g_mode >= 2 && type == EGL_SYNC_NATIVE_FENCE_ANDROID) {
        int p = g_pending;
        g_pending = -1;
        if (p >= 0 && g_fbo[p].fbo && g_fbo[p].target) {
            if (g_mode == 2 && (g_logbudget > 0 || (g_frames % 300) == 0)) {
                if (g_logbudget > 0) g_logbudget--;
                LOGI("frame %u: target fbo %u %dx%d draws=%u flushes=%u tid=%d", g_frames, g_fbo[p].fbo, g_fbo[p].w, g_fbo[p].h, g_draws, g_flushes, gettid());
            }
            {   // once a second, say how many display frames went out (diagnostics)
                static unsigned n[2]; static time_t last;
                struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
                n[g_fbo[p].h == 1200 ? 0 : 1]++;
                if (ts.tv_sec != last) {
                    if (prop_int("persist.ddsod.stats", 0)) {
                        unsigned sent, failed; ddsod_repaint_stats(&sent, &failed);
                        LOGI("stats: top=%u bottom=%u frames, repaint sent=%u failed=%u, still=%d/%d, changed=%u qmiss=%u, glerr=0x%x",
                             n[0], n[1], sent, failed, g_disp[0].still, g_disp[1].still, g_qany, g_qmiss, glGetError());
                        g_qany = g_qmiss = 0;
                    }
                    last = ts.tv_sec; n[0] = n[1] = 0;
                }
            }
            if (g_mode >= 3) overdrive(&g_fbo[p]);
        } else if (g_mode == 2 && g_logbudget > 0) {
            g_logbudget--;
            GLint fb = 0; int w = 0, h = 0;
            glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &fb);
            for (int j = 0; j < N; j++) if (fb && g_fbo[j].fbo == (GLuint)fb) { w = g_fbo[j].w; h = g_fbo[j].h; }
            LOGI("frame %u: fence, no target (bound fbo %d %dx%d) draws=%u flushes=%u tid=%d", g_frames, fb, w, h, g_draws, g_flushes, gettid());
        }
    }
    if (type == EGL_SYNC_NATIVE_FENCE_ANDROID) { g_draws = 0; g_flushes = 0; }
    return r_eglCreateSyncKHR(dpy, type, attrs);
}

// Skia resolves some GL entry points by name; hand back the wrappers for those too.
EXPORT __eglMustCastToProperFunctionPointerType eglGetProcAddress(const char *name) {
    resolve();
    if (name && g_mode >= 1) {
#define W(fn) if (!strcmp(name, #fn)) return (__eglMustCastToProperFunctionPointerType)fn
        W(eglCreateImageKHR); W(eglDestroyImageKHR); W(eglCreateSyncKHR);
        W(glEGLImageTargetTexture2DOES); W(glFramebufferTexture2D); W(glBindFramebuffer);
        W(glDeleteTextures); W(glDeleteFramebuffers);
        W(glDrawArrays); W(glDrawElements); W(glDrawRangeElements); W(glDrawArraysInstanced);
        W(glDrawElementsInstanced); W(glFlush);
#undef W
    }
    return r_eglGetProcAddress(name);
}
