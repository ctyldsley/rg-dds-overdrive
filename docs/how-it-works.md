# How it works

## The problem

Both DDS panels use an NV3051F controller in DSI video mode at 60 Hz. The liquid crystal is slow - a pixel asked to go from one grey to another takes 30-40 ms to get there, which is two or three refreshes. Anything moving leaves stepped ghost copies behind it.

Overdrive is the standard fix. For one frame you ask the pixel for more than you want, so it moves faster, then give it the real value on the next frame. Monitors and TVs do this in the panel controller. The NV3051F has no frame memory and no overdrive of its own, so it has to happen earlier, in software.

## Where the correction goes

It has to sit somewhere that sees every finished frame for both screens, for every app, and it can't hold a frame back. That rules out per-emulator shaders (not system-wide) and a screen-capture overlay app (adds a frame of lag).

The place that fits is SurfaceFlinger, Android's compositor. Every frame for every display passes through it.

On this device SurfaceFlinger's renderer is built into the main binary with its symbols stripped, so there's nothing convenient to hook by name. It does reach the GPU through the ordinary `libEGL` and `libGLESv2` libraries though, and those calls can be intercepted with a preloaded library.

## Getting a library into SurfaceFlinger

Magisk can't override the service definition for SurfaceFlinger, because Android's init reads those files before Magisk mounts its modules. Replacing the binary does work, as the module's files are in place before the service starts.

So the module puts a tiny launcher at `/system/bin/surfaceflinger`. It sets `LD_PRELOAD=/system/lib64/libddsod.so` and starts a copy of the real compositor (`/system/bin/surfaceflinger_ddsod_real`). Going through a second program is what stops the preload being stripped, which is what happens when the system starts a service directly across a security boundary.

The launcher keeps the label `surfaceflinger_exec`, so the process ends up in the normal `surfaceflinger` SELinux domain. One extra policy rule lets it execute the copy.

## Finding the frame

The library wraps a handful of EGL and GL calls and keeps three small tables:

1. `eglCreateImageKHR` - records every graphics buffer turned into an image, with its size.
2. `glEGLImageTargetTexture2DOES` - records which texture each image is attached to.
3. `glFramebufferTexture2D` and `glBindFramebuffer` - record which framebuffer draws into that texture.

A framebuffer backed by a 720x1200 or 720x960 buffer is a display's final render target. Each display rotates through three of them.

The end of a frame is marked by `eglCreateSyncKHR` creating a native fence, which is the compositor telling the display hardware when drawing will be done. The first fence after draw calls is the one that counts. Later fences in the same frame have no draws before them.

## The pass

Just before that fence is created, with the frame fully drawn, the library:

1. Saves the GL state the renderer thinks it owns.
2. Copies the frame into a texture of its own.
3. Draws over the frame in place with a small shader:

   ```
   target   = table[previous][current]      (per colour channel)
   strength = current > previous ? rise : fall
   output   = clamp(current + strength x (target - current))
   ```

   Pixels that haven't changed are skipped. The table is a 32x32 texture measured on the panel - see [findings.md](findings.md#calibrating-the-table).
4. Keeps the uncorrected copy as "previous" for next time.
5. Restores the GL state.

The corrected frame then goes to the display in the refresh it was always going to. No frame is held, so no latency is added.

"Previous" is always the frame as the app meant it, not the corrected version. Feeding corrected frames back in would compound the overshoot.

That has a cost. The shader assumes every pixel reached its last target, and after a single frame some haven't. When a thin dark outline crosses a light background, the pixel is still on its way down when it's told to come back up, so the full correction overshoots and leaves a pale outline. The Light and Medium steps on the tile reduce that by scaling the correction down. The proper fix would be to track where each pixel really got to, which isn't built yet.

## Not leaving an overshoot on screen

If something moves and then stops, the last frame drawn is a corrected one, with pixels pushed past their targets. Android doesn't draw another frame until something changes, so that overshoot would just sit there.

The fix is to ask for one more frame whenever a correction was applied. That next frame has no difference from the previous one, so it goes out uncorrected and the pixels settle on their real values.

To know whether a correction was applied without reading pixels back (which would be slow), the shader pass is wrapped in a GPU occlusion query. It reports whether any pixel was actually written. The answer arrives a frame later, which is fine - the library keeps requesting frames until one is confirmed to be identical to its predecessor, then stops. A still screen draws nothing.

One thing that cost me time here: the cheaper "conservative" version of that query always answers yes on this GPU, so the extra frames never stopped. The exact version works.

The request itself is a call to SurfaceFlinger's own debug interface (transaction 1006, a forced repaint), made from a helper thread inside the same process.

## Forcing GPU composition

Normally SurfaceFlinger hands most layers straight to the display hardware as overlays and never draws them itself, which means the library never sees them. So while overdrive is on, the helper thread also tells SurfaceFlinger to compose everything on the GPU (debug transaction 1008). When overdrive is switched off it turns that back off, and the display returns to its normal overlay path.

The boot script also sets `debug.sf.disable_client_composition_cache=1`, so a corrected frame is never stored and shown again.

The helper thread checks `persist.ddsod.mode` twice a second, which is how the Quick Settings tile works without a reboot even when nothing on screen is moving.

## Colour strength

The Colour tile is a much simpler thing. SurfaceFlinger already has a saturation control (debug transaction 1022), and the firmware uses it at boot to apply its 50% boost. The helper thread sends the same request with the user's number, and sends it again if the firmware changes the value.

SurfaceFlinger turns that into a colour matrix and hands it to the display hardware. The frame the library sees is the same at every strength - I read it back to check - so the matrix is applied after overdrive and the two don't get in each other's way. The numbers are in [colour.md](colour.md).

## Safety

- If the compositor crashes three times in the first couple of minutes after boot, the watchdog sets the mode to 0, so the hook isn't loaded on the next start.
- If the compositor isn't running at all for about 40 seconds, the watchdog disables the whole module and reboots.
- The installer refuses to run on anything that isn't an RG DDS, and tells you if your firmware isn't one it's been tested with.
- A wrong-sized or missing table file is ignored and the built-in table is used.
- The library only touches buffers that are exactly 720x1200 or 720x960, and only on the first graphics context it sees.

## What a better version looks like

A preload hook is the right tool for a module, but it isn't how you'd build this into a ROM. With the SurfaceFlinger source you'd add the pass as a final step in the renderer, keep the previous frame per display, and schedule the follow-up frame directly. No launcher, no intercepted calls, no debug transactions.

The table could be better too. It was measured with greys on one panel, at one temperature, and it's shared by both screens. A table per panel, and possibly per colour channel, is where a ROM could go further.
