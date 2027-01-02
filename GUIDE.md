# Step-by-step guide

For anyone who's never rooted anything or used `adb`. You need the DDS, a Windows PC and a USB cable, and a small setup tool does most of it for you. Allow about 15 minutes the first time. When I ran it on a freshly unrooted DDS, the tool's part took about 4.

- [First time setup](#first-time-setup)
- [When a firmware update comes out](#when-a-firmware-update-comes-out)
- [Using the tiles](#using-the-tiles)
- [Removing it all](#removing-it-all)
- [If something goes wrong](#if-something-goes-wrong)

On a Mac or Linux, or you'd rather type the commands yourself? Use the [manual guide](docs/rooting.md) instead.

## Before you start

**What rooting means.** Android normally stops apps from touching the system. Rooting lifts that, and this needs it because it changes how the whole screen is drawn. It's done by changing one small part of the DDS's software called `init_boot`, and you can put the original back.

**What it doesn't do.** It doesn't wipe the device. Your games, saves and apps stay where they are.

**The risks.** Some banking and streaming apps refuse to run on a rooted device, and any change like this is at your own risk. If you've got saves you can't replace, copy them off first.

**Which firmware works.** To see yours, go to **Settings > About phone** on the DDS and scroll to the bottom, to **Build number**.

| Firmware | Works with the setup tool |
|---|---|
| V1.6.27 | Yes. I've tested every step on it. |
| V1.5.25 | Yes. I've used the same rooted image and tested putting the stock one back, but I'd moved to V1.6.27 before the tool's rooting step was finished. |
| Anything else | Not yet. The tool stops before it changes anything. |

## First time setup

### 1. Turn on USB debugging on the DDS

This lets the PC talk to the DDS.

1. Open **Settings > About phone** and scroll to the bottom.
2. Tap **Build number** seven times, until it says you're a developer.
3. Go back and open **System > Developer options**.
4. Scroll down to **USB debugging** and switch it on.

### 2. Download the setup tool on your PC

1. Go to the [latest release](https://github.com/ctyldsley/rg-dds-overdrive/releases/latest) and download the file that starts with **RG-DDS-Setup**.
2. Find it in your Downloads folder, right-click it, choose **Extract All**, then **Extract**. Don't run it from inside the zip.

### 3. Run it

1. Plug the DDS into the PC. Use a cable that carries data - some cheap ones only charge.
2. Open the folder you extracted and double-click **RG-DDS-Setup** (Windows lists it as a Batch File). If Windows warns you about it, that's because it came from the internet and isn't signed. Choose **Run**, or **More info** and then **Run anyway**.
3. If your PC doesn't have Google's `adb` and `fastboot` tools, it offers to download them. Type `y` and press Enter.
4. The DDS shows **Allow USB debugging?** Tick **Always allow from this computer** and tap **Allow**. If a "Use USB for" box shows up as well, tap **Cancel** on that one.

You'll see a short summary of your DDS and a menu. Type `1` and press Enter.

### 4. Let it work

It downloads two files, checks them, builds the rooted image and asks before it changes anything. Type `y` when you're ready.

The DDS restarts into a plain menu screen called fastbootd for a few seconds, then starts up as normal. Leave the cable in.

### 5. Tick Shell in Magisk

Magisk is the app that looks after root. The tool opens it on the DDS and waits for you to do this part.

1. If a "Use USB for" box is in the way, tap **Cancel**. If Magisk asks to send notifications, tap **Allow**.
2. If it says **Requires additional setup**, tap **OK**. The DDS restarts and the tool opens Magisk again for you.
3. Tap **Superuser** at the bottom, then the **+** button.

   ![The Superuser tab and the plus button in Magisk](docs/img/magisk-superuser.png)

4. Tick the box next to **Shell**. That's what lets the PC finish the job.

   ![The box to tick next to Shell](docs/img/magisk-shell.png)

The tool notices by itself and carries on. It installs the display module and the two tiles, then restarts the DDS one last time. When it says **All done**, you can unplug.

## When a firmware update comes out

A rooted DDS can't install Anbernic's updates. The update checks that `init_boot` is untouched, finds that it isn't, and stops with **"Upgrade failed. Please try again or contact support."** I tried it, and it doesn't do any harm - it just throws the download away.

So put the original back first, update, then root again:

1. **Check the new version is in the table [at the top of this page](#before-you-start).** If it isn't there yet you can still update, but you'll be without root and the display fixes until it is.
2. **Run the setup tool and choose `2`.** It puts Anbernic's own `init_boot` back, which removes root for now. Your settings and the module stay on the DDS, asleep.
3. **Update on the DDS as normal.** Keep it plugged in. V1.6.27 took about 15 minutes on mine, and it sat between 47% and 60% for a good part of that. It isn't stuck - leave it alone until it asks to restart, then tap **OK**.
4. **Run the setup tool again and choose `1`.** It roots the new firmware, and everything wakes up with the settings you had. There's nothing to tick in Magisk this time.

I did exactly this to go from V1.5.25 to V1.6.27. The module was already running again before I'd reinstalled anything.

Already updated and lost root? That's fine, just do step 4.

**Never put an old firmware's rooted image on a new firmware.** The tool won't let you, but it's worth knowing if you go looking for files elsewhere.

## Using the tiles

Swipe down twice from the top of the screen for Quick Settings.

![The Colour and Overdrive tiles](docs/img/tiles.png)

**Overdrive** steps through four settings each time you tap it:

- *Strong* is the default and removes the most ghosting.
- *Medium* is gentler. Try this first if you see pale outlines around moving characters.
- *Light* is gentler again, and leaves a bit more ghosting behind.
- *Off* turns it off completely.

**Colour** steps through four strengths each time you tap it:

- *Anbernic* is how the DDS ships, with colours pushed 50% past normal.
- *Balanced* takes half of that push away. Try this one first if the screen looks too much.
- *Mild* leaves a small boost, the same 10% that standard Android uses. Try it if Balanced is still too strong.
- *Natural* has no boost at all, and can look a bit flat.

Colour starts on *Anbernic*, so nothing changes until you tap it. You can still use Night Light and the Warm and Cool options in Settings at the same time. There's more on what each one does in [docs/colour.md](docs/colour.md).

If a tile says "Allow in Magisk", open Magisk, tap **Superuser** and switch on **DDS Display**.

## Removing it all

- **Just the display changes:** open Magisk, tap **Modules**, remove **RG DDS Overdrive** and restart.
- **Root as well:** do that first, then run the setup tool and choose `2`. You can uninstall the Magisk and DDS Display apps afterwards like any others.

## If something goes wrong

The tool writes everything it does to `setup-log.txt` in its own folder. If you open an [issue](https://github.com/ctyldsley/rg-dds-overdrive/issues), attach that. It includes your DDS's serial number, so take that out first if you'd rather not share it.

**The tool can't find the DDS.** Try another cable first, then another USB port. Check USB debugging is still on. If the "Allow USB debugging?" box never shows up, unplug the DDS, unlock it and plug it back in.

**Windows can't see the DDS in fastboot.** Nothing has been changed at this point. The DDS will be sitting on the fastbootd screen. Use the volume buttons to pick **Reboot system now** and press power. Then open Windows Update > Advanced options > Optional updates and install anything that mentions Android or Google, or install [Google's USB driver](https://developer.android.com/studio/run/win-usb), and try again. My laptop didn't need this.

**"Firmware ... is not in the supported list yet".** Nothing was changed. Each firmware needs its own file, so open an issue with your version number.

**The picture looks wrong.** Tap the Overdrive tile off, or set Colour back to Anbernic. If you can't reach the tiles, run the setup tool and choose `2`. Without root neither of them loads.

**The DDS doesn't start after rooting.** This hasn't happened to me with either image the tool uses. Hold power until it switches off and try once more. If it still won't start, the way back is Qualcomm's emergency mode, which works even when Android doesn't. It isn't a beginner's job, so open an issue first if you're unsure. bestoko has a [guide to it](https://github.com/bestoko/RG-DDS-Root/blob/main/EDL/README.en.md), and [Taproot](https://github.com/jesussaves-dev/Taproot) has a recovery tool for Linux.
