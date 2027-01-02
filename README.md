<h1 align="center">RG DDS display fixes</h1>

<p align="center"><b>Less ghosting, calmer colours - on both screens, in every app.</b></p>

<p align="center">
<a href="GUIDE.md"><img src="docs/pictures/install.svg" alt="Install it" height="44"></a>&nbsp;
<a href="https://ko-fi.com/ctyldsley"><img src="docs/pictures/coffee.svg" alt="Buy me a coffee on Ko-fi" height="44"></a>
<!-- SPONSOR, show once GitHub has approved it: &nbsp;<a href="https://github.com/sponsors/ctyldsley"><img src="docs/pictures/sponsor.svg" alt="Sponsor on GitHub" height="44"></a> -->
</p>

<p align="center">
<a href="GUIDE.md">Step-by-step guide</a> ·
<a href="https://github.com/ctyldsley/rg-dds-overdrive/releases/latest">Download</a> ·
<a href="#what-overdrive-does">Overdrive</a> ·
<a href="#what-the-colour-tile-does">Colour</a> ·
<a href="#install">Install</a> ·
<a href="#firmware-updates">Firmware updates</a> ·
<a href="#if-something-goes-wrong">If something goes wrong</a>
</p>

Two things let the Anbernic RG DDS's screens down. Anything that moves leaves a trail of ghost copies behind it, and the colours are pushed so hard that bright reds and yellows lose their detail.

This fixes the first one and gives you control over the second, everywhere on the device. It's a Magisk module that works inside Android's own compositor, so it covers every app and emulator with no per-game shaders to set up, and it doesn't add a frame of input lag.

**It's free.** You bring the DDS.

## Why you'd want it

<table>
<tr>
<td width="50%" align="center"><b>24-40 ms → 8-13 ms</b><br>Grey-to-grey transitions on my unit, so they finish inside a single 60 Hz frame instead of smearing across two or three</td>
<td width="50%" align="center"><b>150% → your choice</b><br>The firmware boosts colours by 50%. A tile steps it down to Balanced, Mild or Natural</td>
</tr>
<tr>
<td align="center"><b>No added lag</b><br>The frame is corrected in place and goes out in the same refresh it always would have</td>
<td align="center"><b>Every app</b><br>It works in Android's compositor, so emulators, menus and video all get it with nothing to set up per game</td>
</tr>
</table>

**New to this? Start with the [step-by-step guide](GUIDE.md).** It assumes no experience with rooting or `adb`, and a setup tool for Windows does most of the work. It also covers [what to do when a firmware update comes out](GUIDE.md#when-a-firmware-update-comes-out).

It needs root. It's been tested on one device, on firmware V1.5.25 and V1.6.27. Treat it as early work - the measurements are good, but I'd like more people to try it and report back.

> [!WARNING]
> **You do this at your own risk.** Rooting and replacing part of the system software can wipe your device, end its warranty or, if it goes badly wrong, stop it working altogether. Copy off anything you'd miss first, and read the [small print](#the-small-print).

## What overdrive does

| Transition | Stock | With overdrive |
|---|---|---|
| Dark grey to mid grey (64 > 160) | 24 ms | 8 ms |
| Mid grey to light grey (128 > 192) | 30 ms | 12 ms |
| Mid grey to dark grey (160 > 64) | 35 ms | 13 ms |
| Light grey to mid grey (192 > 128) | 40 ms | 13 ms |
| Black to white | 13 ms | no change |
| White to black | 26 ms | no change |

These are for the Strong setting, which is the default. Times are to 90% of the new level. I filmed a test pattern with a phone in slow motion, with half the screen corrected and the other half left alone in the same shot, then tracked the brightness of each band frame by frame. A phone camera isn't lab equipment and the figures move by a few milliseconds from clip to clip, so read these as a fair before and after, not as certified figures. Both columns come from the same split-screen clips, which is why the black and white rows differ a little from the stock measurements in [docs/findings.md](docs/findings.md).

The correction comes from a table measured on the panel itself - for every pair of start and end levels, the value that lands the pixel on target after exactly one frame. The dark grey to mid grey step overshot by about 3% on film. Nothing else overshot or undershot by more than the uncorrected half of the screen did.

One limit worth knowing about: **black to white and white to black don't improve.** Overdrive works by briefly pushing a pixel past its target, and you can't push past full black or full white. Anything starting from or heading to the extremes gets less help than the mid greys do.

Both screens get the same table. I measured it on the top screen and haven't filmed the bottom one yet, so the bottom panel's numbers are an assumption for now.

## What the colour tile does

Android's Boosted colour mode normally adds 10% saturation. Anbernic changed it to 50%, and there's nothing in the Display settings to turn it down (the option labelled "saturation" only changes the tint). The **Colour** tile steps through four strengths:

| | Strength | A skin tone of 224, 172, 140 becomes |
|---|---|---|
| Anbernic (as shipped) | 150% | 234, 171, 126 |
| Balanced | 125% | 225, 172, 135 |
| Mild | 110% | 220, 173, 140 |
| Natural | 100% | 216, 174, 144 |

The percentage is how far colours are pushed away from grey, so 100% leaves them alone. It costs nothing to run, because the display hardware does the work. Colours stay as Anbernic set them until you tap the tile.

It works alongside Night Light and the tint options in **Settings > Display > Colors & contrast**, and with Overdrive on or off.

This undoes a boost, it isn't a calibration. I've got no way of measuring what the panel really shows. [docs/colour.md](docs/colour.md) has the full table, how to choose between Balanced and Mild, and a one-line fix for people who don't want to root.

## What overdrive costs

Rough estimates, measured on one device. The GPU and frame figures are from v0.2, and v0.3.0 on V1.6.27 came out about the same (2% and 8% GPU, no frames missed). The power figures are from v0.1 and I haven't repeated them - the GPU load hasn't changed, so I'd expect the power not to have either. Good enough to tell you whether to worry, which I don't think you need to.

| | Overdrive off | Overdrive on |
|---|---|---|
| GPU busy, static screen | 0% | 0% |
| GPU busy, full-screen 60 fps motion | about 3% | 8-9% |
| Power draw during that motion | baseline | about 0.1 W more |
| Added frames of input lag | - | none |

- **GPU.** The correction is two full-screen passes per frame at 720x1200, plus the compositor drawing on the GPU instead of using hardware overlays. On a pattern that changes the whole screen every frame, that took the GPU from about 3% busy to 8-9%. When nothing on screen is changing no frames are drawn at all, so a static screen costs nothing.
- **Battery.** Five back-to-back comparisons put the extra draw between nothing and 0.3 W, mostly around 0.1 W. The whole device was pulling 2-3 W during that test, and about 9 W with the CPU pinned. So I'd estimate somewhere between 1% and 5% of battery life depending on what you're running - roughly 15 to 30 minutes off a full charge of light use, and a couple of minutes off a heavy session. That assumes the 6,116 mAh the battery reports and a typical cell voltage, so it's a ballpark.
- **Input lag.** None added, by design. The frame is corrected in place before it leaves the compositor and goes out in the same refresh it always would have. Over a 10 second run of the test pattern, 602 frames were drawn with none missed and none late, and the compositor averaged 1.2 ms of work per frame. I haven't measured end-to-end latency with a proper tester.

What I haven't tested yet is a heavy emulator (PS2, Switch) that's already using most of the GPU. The cost should stay small at this resolution, but that's a prediction. The tile below makes it easy to compare for yourself.

## Install

You need an RG DDS on firmware **V1.5.25** or **V1.6.27**, and a computer.

**On Windows, follow the [step-by-step guide](GUIDE.md).** Download **RG-DDS-Setup** from [Releases](https://github.com/ctyldsley/rg-dds-overdrive/releases/latest), extract it, plug the DDS in and double-click it. It roots the device, installs the module and adds the tiles. It only ever flashes one partition, and it refuses any image that doesn't match the checksum listed for your firmware.

**On Mac or Linux, or by hand,** follow [docs/rooting.md](docs/rooting.md).

**Already rooted with Magisk?** The module and the tile app are inside the setup zip:

1. In Magisk go to **Modules > Install from storage**, pick `rg-dds-overdrive-v0.4.0.zip` and restart.
2. Install `ddsod-tile.apk`, then edit your Quick Settings and add **Overdrive** and **Colour**.
3. In Magisk tap **Superuser**, then **+**, and tick **DDS Display**. Magisk doesn't ask by itself any more, so the tiles can't do anything until you've done this.

Other firmware isn't blocked by the module itself. The installer tells you if yours hasn't been tested.

This replaces the launcher for Android's compositor (SurfaceFlinger), which is about as central as system software gets. It has a watchdog that backs itself out if the compositor won't start, and I've tested that it works, but you're modifying your device at your own risk.

Nothing of Anbernic's is in the download. The setup tool fetches the stock image it needs from [bestoko/RG-DDS-Root](https://github.com/bestoko/RG-DDS-Root), and checks it against the checksum in Anbernic's own update. The module copies your own firmware's compositor on the device, and refreshes that copy at boot if the firmware changes.

## Using it

The **Overdrive** tile steps through Off, Light, Medium and Strong. Strong is the default. On and off take effect within half a second, a change of strength takes about a second while the screen is moving, and neither needs a reboot. Off means the display goes back to its normal path, so there's no GPU or battery cost while it's off. The **Colour** tile steps through the four strengths above.

Everything is controlled by system properties, if you'd rather use a terminal (`su -c setprop <name> <value>`):

| Property | What it does | Default |
|---|---|---|
| `persist.ddsod.mode` | `0` hook not loaded (applies at next boot), `1` loaded but off, `2` logging only, `3` overdrive on | `3` |
| `persist.ddsod.rise` | Strength of the correction for pixels getting brighter, as a percentage of the measured table | `100` |
| `persist.ddsod.fall` | The same for pixels getting darker | `115` |
| `persist.ddsod.saturation` | Colour strength as a percentage, 50 to 200. `0` leaves it to the firmware | `0` |
| `persist.ddsod.split` | `1` corrects only half of each screen, for side-by-side comparisons | `0` |
| `persist.ddsod.stats` | `1` logs frame statistics once a second (`logcat -s ddsod`) | `0` |

## Tuning

If you see pale or bright outlines around moving characters, tap the **Overdrive** tile down to Medium or Light. Strong gives the least ghosting when a pixel changes and then stays put, but it can overshoot on thin outlines that pass over a pixel for a single frame. The panel hasn't finished darkening when the next correction arrives, so the push back up is too big.

| Tile | `rise` | `fall` | A black outline crossing light grey (192) for one frame: the next frame lands at |
|---|---|---|---|
| Off | - | - | 151, a dark trail |
| Light | 40 | 60 | 178, a fainter trail |
| Medium | 70 | 90 | 201, close to right |
| Strong | 100 | 115 | 229, a pale outline |

The last column is calculated from my panel measurements. I've only filmed Strong so far.

You can also set the two strengths yourself: `100` is the table as measured, `0` is no correction. The tile shows *Custom* if they don't match one of its steps.

If you see bright fringes on moving edges, lower `persist.ddsod.rise`. If you still see dark trails, raise `persist.ddsod.fall`. Changes are picked up within about a second while the screen is moving.

The fall setting defaults to 115 because the table as measured turned out slightly gentle on falls to dark greys. At 100 the mid grey to dark grey step took 27 ms, and at 115 it takes 13 ms with no undershoot.

There's a test pattern in [test-pattern/](test-pattern/) that flips bands between grey levels and scrolls a block across the screen. Turn on `persist.ddsod.split` and you get corrected and uncorrected halves next to each other, which is how I filmed the comparison above.

### Calibrating your own unit

Panels vary, so the table from my unit may not be the best one for yours. Measuring your own takes one slow-motion clip:

1. Switch overdrive off and open [`test-pattern/cal.html`](test-pattern/cal.html) full screen. It's a 9x9 grid where every cell flashes from one grey level to another for a single frame.
2. Film it in your phone's fastest slow-motion mode, grid filling the frame, phone held still.
3. Run [`tools/calibrate.py`](tools/calibrate.py) on the clip to get a table, then [`tools/make_lut.py`](tools/make_lut.py) to turn it into `src/lut.h` or a binary file.

The binary file can go straight into the installed module as `/data/adb/modules/ddsod/system/etc/ddsod_lut.bin` and is picked up at the next reboot, so you can try a table without rebuilding anything (reinstalling the module removes it). The steps are written up in [docs/findings.md](docs/findings.md#calibrating-the-table).

If you do calibrate a unit, please share the table. Two or three from different devices would show how much panels really vary.

## Firmware updates

**Put the stock image back before you update, or the update fails.** Anbernic's updates check that `init_boot` is untouched, and rooting changes it. The [guide](GUIDE.md#when-a-firmware-update-comes-out) has the steps, and the setup tool does the fiddly part.

I've been through it once, from a rooted V1.5.25 to V1.6.27:

- With root still in place the update stopped with "Upgrade failed". Nothing was harmed.
- With the stock `init_boot` back it installed normally, and removed root as expected.
- After rooting again, the module was already running with its old settings. I didn't have to reinstall it. It had copied the new firmware's compositor by itself.

A bigger jump, like a new Android version, could still break the hook in ways the watchdog can't see, such as a picture that boots but looks wrong. If that happens, switch it off with the tile and please open an issue. If the screen is too broken to reach the tile, `adb shell su -c "setprop persist.ddsod.mode 0"` and a reboot stops the hook loading, and putting the stock `init_boot` back removes root and the module with it.

**Root again with the new firmware's own `init_boot`.** Never flash the patched image from the old firmware onto the new one.

## If something goes wrong

- **Turn it off:** tap the tile, or `su -c setprop persist.ddsod.mode 1`.
- **Stop the hook loading at all:** `su -c setprop persist.ddsod.mode 0` and reboot.
- **Compositor won't start:** the module's watchdog handles this by itself. If the compositor crashes three times it switches the hook off, and if the compositor isn't running at all it disables the whole module and reboots. I tested the second case by deliberately breaking the install - the device was back up on the stock compositor in about 90 seconds.
- **Remove it:** delete the module in the Magisk app and reboot. From a computer, `adb shell su -c "touch /data/adb/modules/ddsod/remove"` and reboot does the same.
- **Unroot:** run the setup tool and choose `2`, or flash the stock `init_boot` back [by hand](docs/rooting.md#going-back-to-stock).

## How it works

Short version: SurfaceFlinger draws each finished frame with OpenGL. The module preloads a small library into it that watches for the moment a display's frame is complete, compares it with the previous frame, and rewrites it in place with each changing pixel pushed a little past its target. The panel's slow response then lands on the right value sooner.

If a corrected frame is the last one before the screen goes still, the library asks for one more frame so the overshoot never stays on screen.

Colour is simpler. Android already has a saturation control that the firmware sets to 150% at boot. The module sends it your number instead, and sends it again if the firmware changes it back.

The longer version, including the parts that were awkward, is in [docs/how-it-works.md](docs/how-it-works.md).

## What didn't work

Before any of this I tried the hardware route - raising the panel's drive voltage through the device tree. I tested two higher settings and measured both. Neither made any difference to response time, so that's a dead end, and the device is back on its stock values. The details and the script are in [docs/findings.md](docs/findings.md) so nobody has to repeat it.

Both panels are fixed at 60 Hz, and the panel controller has no overdrive feature of its own to switch on.

## Not tested yet

- Heavy emulators (PS2, Switch) sharing the GPU with the correction.
- The bottom screen on camera, and whether it wants its own table.
- Overdrive on colours. The table was measured with greys and is applied to red, green and blue separately.
- The panel's real colours. Nobody has put a colorimeter on one yet, as far as I know.
- The setup tool on any PC but mine.
- Battery life measured over a full discharge, not estimated.
- DRM-protected video. The module forces the compositor to draw everything on the GPU, and protected video may not like that. If a streaming app shows a black picture, switch the tile off.
- Firmware other than V1.5.25 and V1.6.27, and custom ROMs such as GammaOS.
- More than one device.

If you try any of these, please open an issue with what you found - working or not.

## Building it yourself

You need the Android NDK (I used r27c) and Python 3 for the module, plus a JDK and the Android SDK build tools for the tile.

```
NDK=/path/to/android-ndk-r27c ./build.sh
ANDROID_HOME=/path/to/Android/Sdk ./tile/build.sh
./tools/package.sh
```

The last one makes the setup zip. They all write to `out/`. They run in Git Bash on Windows and should run as they are on Linux and macOS, though Windows is the only one I've built on.

| Path | What's in it |
|---|---|
| `src/` | The hook library (`ddsod.c`, `repaint.c`) and the launcher that loads it (`wrapper.c`) |
| `module/` | Magisk module scripts: installer, boot script, watchdog |
| `tile/` | The Quick Settings tiles |
| `setup/` | The Windows setup tool, and the list of firmware it supports |
| `test-pattern/` | Test patterns for filming, tuning and calibrating |
| `tools/` | Scripts for calibrating the overdrive table, measuring response from video, getting `init_boot` out of an update, and reading and patching the device tree |
| `docs/` | Rooting by hand, colour, how it works, and everything I measured |

## Contributing

Measurements and tables from other units are the most useful thing right now.

I'd also like to see this end up somewhere better than a Magisk module. Built into a custom ROM's compositor it wouldn't need the preload trick at all, so if you work on GammaOS or anything similar for this device, [docs/findings.md](docs/findings.md) has what you'd need to know and I'm happy to help.

## Saying thanks

If it's made your DDS nicer to look at, even one coffee helps. Telling me [what works and what doesn't](https://github.com/ctyldsley/rg-dds-overdrive/issues) helps just as much - measurements from other units especially.

<a href="https://ko-fi.com/ctyldsley"><img src="docs/pictures/coffee.svg" alt="Buy me a coffee on Ko-fi" height="44"></a>
<!-- SPONSOR, show once GitHub has approved it: &nbsp;<a href="https://github.com/sponsors/ctyldsley"><img src="docs/pictures/sponsor.svg" alt="Sponsor on GitHub" height="44"></a> -->

## The small print

- **At your own risk.** This comes as it is, with no warranty of any kind. Rooting and modifying system software can wipe your device, end its warranty or, if it goes badly wrong, stop it working altogether. Copy off anything you'd miss first.
- **Not official.** This is a fan-made project. It isn't made, approved or supported by Anbernic. Please don't ask them for help with it.
- **Free of charge.** You never have to pay for this. If someone's charging you for it, you can get it here for nothing. Coffees are a thank you, and they don't buy extra features or support.

## Licence

Copyright (c) 2026 ctyldsley. GPL v3 - see [LICENSE](LICENSE). Releases up to v0.3.1 were published under the MIT licence. Not affiliated with Anbernic.
