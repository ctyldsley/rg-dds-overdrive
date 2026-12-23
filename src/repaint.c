// Asks SurfaceFlinger for one more frame so an overshoot never stays on screen once
// motion stops. Runs on its own thread: the request is a binder call into the
// compositor's own debug interface, which must not be made from the render thread.
#define _GNU_SOURCE
#include <android/log.h>
#include <dlfcn.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/system_properties.h>
#include <time.h>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "ddsod", __VA_ARGS__)

typedef struct AIBinder AIBinder;
typedef struct AIBinder_Class AIBinder_Class;
typedef struct AParcel AParcel;

static AIBinder *(*p_checkService)(const char *);
static AIBinder_Class *(*p_classDefine)(const char *, void *(*)(void *), void (*)(void *),
                                        int32_t (*)(AIBinder *, uint32_t, const AParcel *, AParcel *));
static bool (*p_associate)(AIBinder *, const AIBinder_Class *);
static int32_t (*p_prepare)(AIBinder *, AParcel **);
static int32_t (*p_transact)(AIBinder *, uint32_t, AParcel **, AParcel **, uint32_t);
static int32_t (*p_writeInt32)(AParcel *, int32_t);
static int32_t (*p_writeFloat)(AParcel *, float);
static void (*p_parcelDelete)(AParcel *);

static void *cls_create(void *a) { return a; }
static void cls_destroy(void *a) { (void)a; }
static int32_t cls_transact(AIBinder *b, uint32_t c, const AParcel *i, AParcel *o) {
    (void)b; (void)c; (void)i; (void)o;
    return -74; // STATUS_UNKNOWN_TRANSACTION
}

static AIBinder *g_sf;
static sem_t g_sem;
static atomic_uint g_requests, g_sent, g_failed;
static atomic_int g_started;

static int connect_sf(void) {
    if (g_sf) return 1;
    void *h = dlopen("libbinder_ndk.so", RTLD_NOW);
    if (!h) { LOGI("repaint: no libbinder_ndk"); return 0; }
    p_checkService = dlsym(h, "AServiceManager_checkService");
    p_classDefine = dlsym(h, "AIBinder_Class_define");
    p_associate = dlsym(h, "AIBinder_associateClass");
    p_prepare = dlsym(h, "AIBinder_prepareTransaction");
    p_transact = dlsym(h, "AIBinder_transact");
    p_writeInt32 = dlsym(h, "AParcel_writeInt32");
    p_writeFloat = dlsym(h, "AParcel_writeFloat");
    p_parcelDelete = dlsym(h, "AParcel_delete");
    if (!p_checkService || !p_classDefine || !p_associate || !p_prepare || !p_transact || !p_parcelDelete) {
        LOGI("repaint: binder symbols missing");
        return 0;
    }
    AIBinder *b = p_checkService("SurfaceFlinger");
    if (!b) return 0;
    static AIBinder_Class *cls;
    if (!cls) cls = p_classDefine("android.ui.ISurfaceComposer", cls_create, cls_destroy, cls_transact);
    if (!cls || !p_associate(b, cls)) { LOGI("repaint: associate failed"); return 0; }
    g_sf = b;
    LOGI("repaint: connected to SurfaceFlinger");
    return 1;
}

static int32_t sf_send(uint32_t code, const int32_t *i, const float *f) {
    AParcel *in = NULL, *out = NULL;
    int32_t st = p_prepare(g_sf, &in);
    if (st != 0) return st;
    if (i) p_writeInt32(in, *i);
    if (f) p_writeFloat(in, *f);
    st = p_transact(g_sf, code, &in, &out, 0);
    if (out) p_parcelDelete(out);
    if (in) p_parcelDelete(in);
    return st;
}

static int32_t sf_call(uint32_t code, int has_arg, int32_t arg) { return sf_send(code, has_arg ? &arg : NULL, NULL); }

static int prop_int(const char *name, int def) {
    char v[PROP_VALUE_MAX] = "";
    if (__system_property_get(name, v) <= 0) return def;
    return atoi(v);
}

static atomic_int g_is_forced;

// Colour strength. Android's compositor has its own saturation control, and the DDS ships
// with it at 1.5. persist.ddsod.saturation (percent) replaces that value; unset or 0 leaves
// the firmware's own choice alone. The framework writes persist.sys.sf.color_saturation
// every time it applies its value (at boot, or when the colour mode changes), so a change
// of that property's serial means ours has just been overwritten and has to go in again.
#define FW_SAT "persist.sys.sf.color_saturation"
static void take_serial(void *out, const char *name, const char *value, uint32_t serial) {
    (void)name; (void)value;
    *(uint32_t *)out = serial;
}
static void colour_tick(void) {
    static int applied, again;
    static uint32_t seen;
    static const prop_info *pi;
    int want = prop_int("persist.ddsod.saturation", 0);
    if (want != 0) want = want < 50 ? 50 : want > 200 ? 200 : want;
    if (!pi) pi = __system_property_find(FW_SAT);
    uint32_t serial = 0;
    if (pi) __system_property_read_callback(pi, take_serial, &serial);
    int changed = want != applied || (want && serial != seen);
    if (!changed && !again) return;
    if (!connect_sf() || !p_writeFloat) return;
    float v = want / 100.0f;
    if (!want) { // hand control back to the firmware
        char fw[PROP_VALUE_MAX] = "";
        v = __system_property_get(FW_SAT, fw) > 0 ? (float)atof(fw) : 1.0f;
    }
    int32_t st = sf_send(1022, NULL, &v);
    if (changed) LOGI("colour: saturation %.2f (%s) -> status %d", v, want ? "module" : "firmware", st);
    // The framework writes the property just before it sends its own value, so send ours
    // once more on the next pass in case this one landed in between.
    again = changed;
    applied = want; seen = serial;
}

static void *worker(void *arg) {
    (void)arg;
    pthread_setname_np(pthread_self(), "ddsod-repaint");
    for (;;) {
        // Wake on a request, or twice a second to notice the on/off switch even when
        // no frames are flowing through the hook.
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_nsec += 500000000L;
        if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
        sem_timedwait(&g_sem, &ts);
        while (sem_trywait(&g_sem) == 0) {} // coalesce
        colour_tick();
        int want = prop_int("persist.ddsod.mode", 1) >= 3;
        int switched = want != atomic_load(&g_is_forced);
        if (!switched && atomic_load(&g_requests) == 0) continue;
        if (!connect_sf()) { continue; }
        if (switched) {
            // Everything must be composed on the GPU for the hook to see it.
            int32_t st = sf_call(1008, 1, want);
            LOGI("repaint: force GPU composition=%d -> status %d", want, st);
            atomic_store(&g_is_forced, want);
            atomic_fetch_add(&g_requests, 1); // redraw so the change shows at once
        }
        if (atomic_exchange(&g_requests, 0) == 0) continue;
        int32_t st = sf_call((uint32_t)prop_int("persist.ddsod.repaint", 1006), 0, 0);
        atomic_fetch_add(&g_sent, 1);
        if (st != 0) { if (atomic_fetch_add(&g_failed, 1) < 3) LOGI("repaint: request failed, status %d", st); }
    }
    return NULL;
}

static void start(void) {
    if (!atomic_exchange(&g_started, 1)) {
        sem_init(&g_sem, 0, 0);
        pthread_t t;
        pthread_create(&t, NULL, worker, NULL);
        pthread_detach(t);
    }
}

// Starts the helper thread; it follows persist.ddsod.mode by itself from then on.
void ddsod_start(void) { start(); }

void ddsod_request_frame(void) {
    start();
    atomic_fetch_add(&g_requests, 1);
    sem_post(&g_sem);
}

void ddsod_repaint_stats(unsigned *sent, unsigned *failed) {
    *sent = atomic_exchange(&g_sent, 0);
    *failed = atomic_exchange(&g_failed, 0);
}
