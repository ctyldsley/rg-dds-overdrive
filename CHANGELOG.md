# Changelog

## v0.4.0

- The Overdrive tile now has three strengths, **Light**, **Medium** and **Strong**, as well as Off. If you see pale outlines around moving characters ([#1](https://github.com/ctyldsley/rg-dds-overdrive/issues/1)), step it down.
- Strong is the same as before and is still the default, so nothing changes until you tap the tile.
- The overdrive library itself hasn't changed. If you already have v0.3.0 or v0.3.1, you only need to install the new `ddsod-tile.apk`.

## v0.3.1

- The Colour tile has a fourth step, **Mild** (110%), between Balanced and Natural. It's the same boost standard Android uses.
- [docs/colour.md](docs/colour.md) now explains what the percentages mean, how the tile works with the Settings menu and how to choose a strength. The old version was too sure that Balanced was the accurate one.
- Overdrive hasn't changed.

## v0.3.0

- Tested on firmware V1.6.27, including the update itself from a rooted V1.5.25. The module and its settings carried over.
- New: a setup tool for Windows that roots the DDS, installs everything and gets you ready for firmware updates, with a [step-by-step guide](GUIDE.md) for people who've never used `adb`.
- New: **Colour** tile and `persist.ddsod.saturation`. The firmware boosts colours by 50% and this lets you turn it down. It leaves colours alone until you use it. See [docs/colour.md](docs/colour.md).
- New: `tools/ota_init_boot.py` rebuilds the stock `init_boot` from an official update, so a new firmware can be supported without waiting for somebody to share the file.
- Fixed the instructions for giving the tile root. Magisk 31.1 doesn't ask any more, you add the app under Superuser. The tile now says so if it's been refused.
- The tile app is now called DDS Display.

## v0.2.3

- A fresh install now switches overdrive on whatever the firmware version, with a note in the installer if it isn't the tested one. Before, it was left off on anything but V1.5.25.

## v0.2.2

- Overdrive now keeps its setting across a firmware change. v0.2.1 switched it off once, which meant it was certain not to run on new firmware that might be fine. A change of firmware is still noted in the log.

## v0.2.1

- If the firmware version changes (an update, then rooting again), overdrive is switched off once at the next boot and stays loaded. Turn it back on with the tile when you're happy the new firmware behaves.
- New: `test-pattern/motion.html`, a moving-object pattern for filming on/off comparisons.
- README: what to expect from firmware updates.

## v0.2.0

- Overdrive now uses a table measured on the panel (previous level x new level) instead of two fixed gains. The overshoot on small brightening steps has gone.
- `persist.ddsod.rise` and `persist.ddsod.fall` are now strengths as a percentage of the table. Defaults are 100 and 115. If you set these on v0.1, clear them or set them again.
- A replacement table can be loaded from `system/etc/ddsod_lut.bin` in the module without rebuilding.
- New: `test-pattern/cal.html`, `tools/calibrate.py` and `tools/make_lut.py` for calibrating your own unit.

## v0.1.0

- First release: system-wide overdrive inside SurfaceFlinger, Quick Settings tile, watchdog.
