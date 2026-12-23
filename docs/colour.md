# Colour

The DDS looks very vivid out of the box, and strong reds and yellows lose their detail. That turns out to be a software setting, and it can be changed.

## What Anbernic does

Android has a colour mode called Boosted. Standard Android boosts saturation by 10% in that mode. On the DDS it's been changed to 50%, and it's what the device ships with. The value is hard-coded in the firmware, and there's nothing in between it and no boost at all.

There's no menu for it either. **Settings > Display > Colors & contrast** has a heading called "saturation" with Default and Manual under it, but it doesn't touch saturation. Manual unlocks the colour wheel and the Standard, Warm and Cool options below it, and those only change the tint.

## What it does to a colour

I put known colours on screen, read back what the compositor sent to the display, and applied the exact colour matrix Android reported at each strength. This is what the panel is asked to show:

| Colour in the game | Anbernic (150%) | Balanced (125%) | Natural (100%) |
|---|---|---|---|
| Skin tone 224, 172, 140 | 234, 171, 126 | 225, 172, 135 | 216, 174, 144 |
| Muted red 192, 64, 64 | 219, 62, 56 | 199, 68, 63 | 178, 73, 69 |
| Muted green 64, 192, 64 | 73, 202, 43 | 88, 195, 63 | 103, 189, 83 |
| Muted blue 64, 64, 192 | 60, 60, 241 | 62, 62, 213 | 64, 64, 185 |
| Strong red 230, 40, 40 | **255**, 45, 32 | 241, 53, 42 | 211, 61, 52 |
| Yellow 255, 200, 60 | **255**, 202, 32 | **255**, 202, 60 | 246, 202, 89 |
| Grey 128, 128, 128 | 128, 128, 128 | 128, 128, 128 | 128, 128, 128 |

Bold means it hit the limit and got cut off. When several shades of red all come out as 255 the detail between them has gone, which is the blown-out look.

**Natural isn't the accurate one.** The firmware describes the panel as a wide-gamut Display P3 screen, so Android tones ordinary colours down before the boost is added. With no boost they end up softer than the game asked for. At 125% the two roughly cancel out, which is why Balanced is the one to try first.

Greys don't move at any strength, so this doesn't change brightness or white balance.

## Changing it with the module

Tap the **Colour** tile, or set any strength from 50 to 200:

```
adb shell su -c "setprop persist.ddsod.saturation 125"
```

`0` hands control back to the firmware, and that's the default. The module doesn't change anyone's colours until they ask it to.

It uses the same control inside Android that the firmware uses, with a number Anbernic didn't offer. The display hardware does the work after the frame has been drawn, so it adds no GPU load and no delay. The module also puts your value back if Android resets it, which it does whenever the colour mode changes.

## Changing it without root

You can switch the boost off completely with one command, and it survives a restart:

```
adb shell settings put system display_color_mode 0
```

That's the same as Natural. Use `1` to go back. Balanced needs the module, because the firmware has nothing in between.

## If white looks yellow or blue

That's white balance, and this doesn't touch it. The built-in options do, and they work alongside the Colour tile: **Settings > Display > Colors & contrast**, choose **Manual**, then **Cool** or **Warm**. Cool takes about 10% off red and 5% off green. Warm takes about 10% off blue and 5% off green. The colour wheel gives you finer control.

## What I don't know

These are the numbers sent to the panel, not what comes out of it. I don't have a colorimeter, so I can't say how close the DDS gets to true colour at any setting, or whether the panel is really as wide as the firmware claims. If you've got one and can measure it, please open an issue. Then this could become a proper calibration instead of an undone boost.

[`test-pattern/colour.html`](../test-pattern/colour.html) shows rows of colours stepping up from grey. Count how many separate blocks you can see at the bright end of each row, then change the strength and count again.
