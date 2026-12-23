# Findings

Everything I measured or ruled out along the way, so nobody has to repeat it. All of it comes from one RG DDS. The panel measurements were made on firmware V1.5.25 and the performance figures were repeated on V1.6.27. This page is about ghosting. What I found out about the colours is in [colour.md](colour.md).

## The hardware

| | Top screen | Bottom screen |
|---|---|---|
| Resolution | 720x1200 | 720x960 |
| Controller | NV3051F | NV3051F |
| Interface | DSI video mode, 2 lanes | DSI video mode, 2 lanes |
| Refresh | 60 Hz, fixed | 60 Hz, fixed |
| Connector | DSI-1 | DSI-2 |

- Android 16, Qualcomm SoC (board name `pineapple`), Adreno GPU, kernel 6.1.
- SurfaceFlinger renders with Skia's GL backend.
- The bootloader was unlocked from the factory and the device uses A/B slots.
- The two panels have near-identical initialisation sequences.
- The battery reports a design capacity of 6,116 mAh.

## Stock response times

Measured on the top screen from slow-motion phone footage of [the test pattern](../test-pattern/index.html), to 90% of the new level:

| Transition | Time |
|---|---|
| Black to white | 17 ms |
| White to black | 23 ms |
| Grey to grey | 30-41 ms |

Grey transitions took 40-50 ms to reach 95%. At 60 Hz a frame lasts 16.7 ms, so a grey pixel is still on its way two refreshes later. That matches what you see by eye, which is three or four fading copies behind anything that moves.

## Dead end: drive voltage

The NV3051F sets its positive and negative drive voltages with two registers in the panel's start-up sequence, which lives in the device tree overlay (`dtbo`):

| Register | Meaning | Stock value | Voltage |
|---|---|---|---|
| `37h` | VGMP | `9C` | 4.605 V |
| `38h` | VGMN | `A7` | -4.588 V |

The chip allows up to about 5.85 V. A higher drive voltage usually means faster liquid crystal, so this looked like a free win that needed no root at all, only a `fastboot flash dtbo_b`.

I tested two settings on the top panel:

| Test | `37h` | `38h` | Roughly | Result |
|---|---|---|---|---|
| 1 | `BC` | `C7` | +/-5.0 V | No measurable change |
| 2 | `EC` | `F7` | +/-5.6 V | Same as stock, within noise |

Neither changed the response time. Early on I thought the second one had helped, but that turned out to be a mistake in my own measurement, and a proper stock baseline showed the same numbers. The device is back on its stock `dtbo`.

[`tools/patch_dtbo.py`](../tools/patch_dtbo.py) is the script that made those images, and [`tools/fdt.py`](../tools/fdt.py) prints what's in a `dtbo`. They're here for anyone who wants to look at the panel setup. I wouldn't spend more time on voltage.

## Not tried: refresh rate

Both panels run at a fixed 60 Hz. The bottom panel's timings have a lot of spare vertical blanking (around 180 lines), which might leave room to raise its refresh rate by editing the timings in the device tree. I haven't tried it. A higher refresh rate wouldn't fix slow pixels anyway, it would just show the ghosting in finer steps.

## Proof that overdrive works on this panel

Before rooting anything I checked the idea with a web page. [`test-pattern/od.html`](../test-pattern/od.html) flips three bands between grey 64 and grey 160. The first band is plain. The other two show a more extreme value for the single frame after each flip, which is overdrive done by hand in JavaScript.

| Going brighter (64 > 160) | Time to 90% |
|---|---|
| Plain | about 47 ms, and still not fully settled after 83 ms |
| One frame at 208 first | about 12 ms, no real overshoot |
| One frame at 255 first | Too much - overshoots and is slow to recover |

| Going darker (160 > 64) | Time to 90% |
|---|---|
| Plain | about 44 ms |
| One frame at 24 first | about 34 ms |
| One frame at 0 first | Settles inside the first frame |

So the panel responds well to overdrive, and it wants different treatment in each direction - moderate when brightening, aggressive when darkening. That's why the module has separate rise and fall gains.

## Results with the module

### v0.1: two fixed gains

The first version used `output = current + gain x (current - previous)` with one gain for brightening (0.5) and one for darkening (0.7). Half the screen corrected and half not, filmed in one shot:

| Transition | Uncorrected | Corrected |
|---|---|---|
| 64 > 160 | 33 ms | 7 ms |
| 128 > 192 | 26 ms | about 6 ms, with about 11% overshoot |
| 160 > 64 | 38 ms | 15 ms |
| 192 > 128 | about 40 ms | 16 ms |
| Black <> white | unchanged | unchanged |

The darkening transitions showed no undershoot. The 11% overshoot is what a single gain gets you: right for a big step, too much for a small one.

### v0.2: measured table

The same comparison with the table described below, at the default strengths (rise 100, fall 115):

| Transition | Uncorrected | Corrected |
|---|---|---|
| 64 > 160 | 24 ms | 8 ms |
| 128 > 192 | 30 ms | 12 ms |
| 160 > 64 | 35 ms | 13 ms |
| 192 > 128 | 40 ms | 13 ms |
| Black > white | 13 ms | 12 ms |
| White > black | 26 ms | 28 ms |

The 64 > 160 step overshot by about 3%. Nothing else overshot or undershot by more than the uncorrected half did, which is the noise of the measurement.

The 128 > 192 step is slower than v0.1 on paper. v0.1 got there in 6 ms by racing past the target, and the table is built to arrive on target at the end of one frame instead.

These come from two clips, one for the brightening steps and one for the darkening steps. The uncorrected figures differ by a few milliseconds from the v0.1 clip and from the stock table further up, which is the camera and its exposure, not the panel.

## Calibrating the table

[`test-pattern/cal.html`](../test-pattern/cal.html) is a 9x9 grid. Each row rests at one grey level (0, 32, 64 ... 255) and, every fifth frame, each cell shows its column's level for a single frame. That's 72 start and drive pairs in one shot. The nine cells on the diagonal never change, so they give the camera's reading for each steady level.

The measurement that matters is how far a pixel gets in one frame. From a start level `s`, driven at `d` for one refresh, it reaches some level `R(s, d)`. For my top panel:

| Start | d=0 | 32 | 64 | 96 | 128 | 160 | 192 | 224 | 255 |
|---|---|---|---|---|---|---|---|---|---|
| 0 | 0 | 13 | 34 | 48 | 62 | 78 | 103 | 145 | 214 |
| 64 | 21 | 43 | 64 | 81 | 102 | 120 | 146 | 188 | 245 |
| 128 | 45 | 69 | 92 | 113 | 128 | 152 | 173 | 203 | 251 |
| 192 | 76 | 95 | 117 | 133 | 156 | 173 | 192 | 216 | 254 |
| 255 | 116 | 134 | 159 | 174 | 191 | 202 | 217 | 233 | 255 |

Read the first row as: a black pixel driven at full white for one frame only gets to about level 214. That's the black to white limit in one number.

The overdrive table is `R` turned around. For a pixel going from `s` to `e`, drive whatever `d` gives `R(s, d) = e`:

| From | to 0 | 32 | 64 | 96 | 128 | 160 | 192 | 224 | 255 |
|---|---|---|---|---|---|---|---|---|---|
| 0 | 0 | 61 | 132 | 183 | 211 | 231 | 245 | 255 | 255 |
| 64 | 0 | 16 | 64 | 119 | 170 | 203 | 226 | 244 | 255 |
| 128 | 0 | 0 | 25 | 70 | 128 | 173 | 213 | 238 | 255 |
| 192 | 0 | 0 | 0 | 33 | 86 | 135 | 192 | 230 | 255 |
| 255 | 0 | 0 | 0 | 0 | 22 | 66 | 132 | 206 | 255 |

The full 9x9 version is in [`tools/lut9-top-panel.json`](../tools/lut9-top-panel.json). It agrees with the hand test above, which found that 64 > 160 wanted a frame at about 208 (the table says 203).

To do it yourself:

1. Turn overdrive off (`persist.ddsod.mode 1`). This matters - otherwise you're measuring the corrected panel.
2. Serve `test-pattern/`, open `cal.html` in Chrome on the DDS and tap it to go full screen.
3. Film it in slow motion with the grid filling the frame.
4. Crop to the screen and write raw greyscale frames:

   ```
   ffmpeg -i clip.mp4 -vf "crop=W:H:X:Y,format=gray" -f rawvideo cal.raw
   ```
5. Run `python3 tools/calibrate.py cal.raw --size WxH --corners "..." --dump` to print a few cell traces, and pick a frame range where the cells are resting and one that contains a flash.
6. Run it again with `--rest` and `--pulse` to write the table, then `python3 tools/make_lut.py table.json src/lut.h ddsod_lut.bin`.
7. Rebuild, or copy `ddsod_lut.bin` to `/data/adb/modules/ddsod/system/etc/` and reboot.

Things I learned doing it:

- My phone's slow-motion clips are mostly real-time footage with only about 140 ms of true high-speed capture in the middle. The pattern repeats every 83 ms so that any such window contains a complete flash.
- The screen is scanned from one side to the other, so cells on one side flash up to a frame earlier than cells on the other. The script takes each cell's own peak.
- Cells haven't fully settled between flashes, mostly the dark ones. The script measures where each cell really started from instead of assuming the nominal level.
- Brightness isn't even across the picture when you film at an angle. The script corrects for it with a simple model, and changing that model's main assumption moved table entries by about 2 levels on average and 13 at most.
- The table as measured was a little gentle on falls to dark greys (27 ms for 160 > 64). Raising the fall strength to 115% fixed that without causing undershoot, and that's now the default. Dark levels are where a phone camera is least trustworthy, so I'd expect that to be the weak spot in anyone's calibration.

## Performance and power

**Frame timing.** Android's own frame statistics over 10 seconds of the test pattern with overdrive on: 602 frames, 0 missed, 0 janky, 1.2 ms average render time in the compositor (v0.2. The same test on v0.1 gave 604 frames, 0 missed, 2.2 ms).

**GPU.** Read from the Adreno driver's busy counter while Chrome showed the pattern full screen at 60 fps:

| | GPU busy |
|---|---|
| Overdrive off | 3.0-3.3% |
| Overdrive on | 8.2-9.1% (v0.1), 8.7-8.8% (v0.2) |
| Static home screen, either way | 0% |

The GPU reported a clock of 736 MHz throughout, out of a maximum of 950 MHz.

**On V1.6.27.** The same pattern with v0.3.0 after the firmware update, 10 seconds each way:

| | Overdrive off | Overdrive on |
|---|---|---|
| Frames drawn | 605 | 605 |
| Frames missed | 0 | 0 |
| GPU busy | 2.0% | 8.0% |
| Average render time in the compositor | 1.0 ms | 1.6 ms |

**Power.** I couldn't unplug the device while testing, so I measured whole-device power as USB input power minus the power going into the battery, switching overdrive on and off every 15 to 25 seconds on the same content. The differences between each off and on pair were:

| Pair | Extra power with overdrive on |
|---|---|
| 1 | 295 mW |
| 2 | 83 mW |
| 3 | 129 mW |
| 4 | 71 mW |
| 5 | -7 mW |

Readings wandered between about 1.8 W and 2.9 W over the run, more than the difference being measured, so this is a noisy number. About 0.1 W is my best estimate. For scale, the device drew about 9 W with six CPU threads pinned.

A full battery rundown with it on and off would settle it properly. I haven't done one.

## How I measured response time

1. Serve [`test-pattern/`](../test-pattern/) from a computer, forward the port with `adb reverse`, and open it in Chrome on the DDS. Tap the page to go full screen.
2. Film it with a phone in its fastest slow-motion mode, held still, with the bands filling the frame.
3. Use `ffmpeg` to crop a thin strip that runs across all the bands, scale it down, and write it out as raw greyscale frames.
4. Run [`tools/curve.py`](../tools/curve.py) over that. It averages each band in every frame and writes the brightness curves out as JSON. The band positions are set at the top of the script and need adjusting to your crop.

The steady white band in the pattern is a reference. If its brightness wanders, the camera's exposure is drifting and the clip isn't usable.

The script undoes the camera's gamma with a plain 2.2 curve, which is an approximation. That's fine for comparing two halves of the same shot and not good enough for absolute figures.

## For ROM developers

If you maintain a ROM for this device and want to build overdrive in properly:

- The correction needs the final composed frame for each display and the previous one. The end of the renderer's draw for a display's output buffer is the place.
- Everything has to be composed on the GPU while it's active. Layers sent to hardware overlays bypass it.
- After any corrected frame, schedule one more, or the overshoot stays on screen when motion stops.
- Don't feed corrected frames back in as "previous".
- Use a table indexed by start and end level, not a single gain. The one measured here is in `tools/lut9-top-panel.json`.
- The cost at these resolutions is small - see the numbers above.

[how-it-works.md](how-it-works.md) covers how the module does each of these from outside the compositor.
