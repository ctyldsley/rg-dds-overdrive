# Colour

The DDS looks very vivid out of the box, and strong reds and yellows lose their detail. That turns out to be a software setting, and it can be changed.

## What Anbernic does

Android has a colour mode called Boosted. Standard Android boosts saturation by 10% in that mode. On the DDS it's been changed to 50%, and it's what the device ships with. The value is hard-coded in the firmware, and there's nothing in between it and no boost at all.

There's no menu for it either. **Settings > Display > Colors & contrast** has a heading called "saturation" with Default and Manual under it, but it doesn't touch saturation. Manual unlocks the colour wheel and the Standard, Warm and Cool options below it, and those only change the tint.

## What it does to a colour

I put known colours on screen, read back what the compositor sent to the display, and applied the exact colour matrix Android reported at each strength. This is what the panel is asked to show:

| Colour in the game | Anbernic (150%) | Balanced (125%) | Mild (110%) | Natural (100%) |
|---|---|---|---|---|
| Skin tone 224, 172, 140 | 234, 171, 126 | 225, 172, 135 | 220, 173, 140 | 216, 174, 144 |
| Muted red 192, 64, 64 | 219, 62, 56 | 199, 68, 63 | 186, 71, 66 | 178, 73, 69 |
| Muted green 64, 192, 64 | 73, 202, 43 | 88, 195, 63 | 97, 192, 75 | 103, 189, 83 |
| Muted blue 64, 64, 192 | 60, 60, 241 | 62, 62, 213 | 63, 63, 196 | 64, 64, 185 |
| Strong red 230, 40, 40 | **255**, 45, 32 | 241, 53, 42 | 223, 58, 48 | 211, 61, 52 |
| Yellow 255, 200, 60 | **255**, 202, 32 | **255**, 202, 60 | 250, 202, 78 | 246, 202, 89 |
| Grey 128, 128, 128 | 128, 128, 128 | 128, 128, 128 | 128, 128, 128 | 128, 128, 128 |

Bold means it hit the limit and got cut off. When several shades of red all come out as 255 the detail between them has gone, which is the blown-out look.

### What the percentage means

It's how far each colour sits from a grey of the same brightness. At 100% it's left where it is, at 125% it's pushed a quarter further away from grey, and at 150% it's pushed half as far again. 0% would be black and white.

```
grey   = 0.213 x red + 0.715 x green + 0.072 x blue
output = grey + strength x (colour - grey)      (for red, green and blue in turn)
```

Take the skin tone. It reaches this step as 216, 174, 144, which has a grey of about 181. Red is 35 above that, so 125% makes it 181 + 1.25 x 35, about 225. At 150% it's 234.

That also explains the clipping. The further a colour already is from grey, the bigger the push, so the strongest colours hit the limit first.

### Which one to pick

Start with Balanced or Mild. Which is closer depends on something I can't measure.

The firmware tells Android that the panel is a wide-gamut Display P3 screen, so Android tones ordinary colours down to suit before any boost is added. If the panel really is that wide, Natural is the accurate setting. If it's an ordinary panel, Natural comes out a bit dull and needs some of the boost back.

I don't think it's that wide. The firmware's own definition of this panel doesn't give any colour measurements, and the same firmware also calls it an HDR screen when the display hardware reports no HDR support. That looks like a default nobody changed.

So I worked out how far each setting would be from the colours a game asked for, for four kinds of panel. It's an average over 120 colours, and a difference of about 2 is just noticeable:

| If the panel is really | Natural | Mild | Balanced | Anbernic | Best strength |
|---|---|---|---|---|---|
| Display P3, as the firmware says | 0.0 | 1.4 | 3.3 | 5.7 | 100% |
| Halfway between the two | 1.1 | 0.7 | 2.2 | 4.4 | 107% |
| An ordinary sRGB panel | 2.3 | 1.4 | 1.6 | 3.3 | 116% |
| Narrower than sRGB | 4.6 | 4.0 | 3.4 | 3.5 | 135% |

Of those two, Mild comes out closer unless the panel is a narrow one, and then it's Balanced. On an ordinary panel there's almost nothing between them, so go with whichever you prefer the look of. Mild is also the same 10% that standard Android uses for its Boosted mode.

You can check by eye. Put the same photo on the DDS and on a phone set to its natural or standard colour mode, at about the same brightness, and see which strength matches best.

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

## How it fits with the Settings menu

The tile and the settings under **Settings > Display** do different jobs, so you can use both. I checked by reading the colour matrix back with Balanced on, alongside Cool, Night Light and both of Android's colour modes.

| Setting | What it does | With the Colour tile |
|---|---|---|
| Colors & contrast > "saturation" > Default | No tint | Nothing to combine |
| Colors & contrast > "saturation" > Manual | Unlocks the wheel and the Standard, Warm and Cool options | The tint goes on top of the strength you picked |
| Night Light | Takes out blue and some green in the evening | Goes on top as well |
| Android's own colour mode (not in the menu) | 150% or 100% saturation | The tile wins, unless it's on Anbernic |

Colour and Overdrive are separate too. Colour carries on working with Overdrive switched off, and both are remembered after a restart.

## If white looks yellow or blue

That's white balance, and the tile doesn't touch it. The built-in tint does: **Settings > Display > Colors & contrast**, choose **Manual**, then **Cool** or **Warm**. Cool takes about 10% off red and 5% off green. Warm takes about 10% off blue and 5% off green. The colour wheel gives you finer control.

## What I don't know

These are the numbers sent to the panel, not what comes out of it. I don't have a colorimeter, so I can't say how close the DDS gets to true colour at any setting, or whether the panel is really as wide as the firmware claims. If you've got one and can measure it, please open an issue. Then this could become a proper calibration instead of an undone boost.

[`test-pattern/colour.html`](../test-pattern/colour.html) shows rows of colours stepping up from grey. Count how many separate blocks you can see at the bright end of each row, then change the strength and count again.
