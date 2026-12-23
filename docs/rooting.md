# Rooting by hand

The [step-by-step guide](../GUIDE.md) does all of this for you on Windows. This page is the same job typed out yourself, for Mac and Linux, or if you want to see what the tool does before trusting it.

Rooting is at your own risk. It can upset banking apps and anything else that checks for a modified device.

## What you need

- The DDS with USB debugging on ([how to](../GUIDE.md#1-turn-on-usb-debugging-on-the-dds)) and a USB data cable.
- `adb` and `fastboot`, from Google's [Android platform tools](https://developer.android.com/tools/releases/platform-tools). Unzip them, open a terminal in that folder, and on Mac and Linux put `./` in front of each command.
- Magisk **v31.1** from its [official releases page](https://github.com/topjohnwu/Magisk/releases/tag/v31.1). Don't download Magisk from anywhere else.
- The stock `init_boot` image for **your exact firmware**. See step 2.

## 1. Check your firmware and slot

```
adb shell getprop ro.build.display.id
adb shell getprop ro.boot.slot_suffix
```

The first line is your firmware, like `V1.6.27`. The second is `_a` or `_b`. Android keeps two copies of its system and swaps between them when it updates, and this tells you which one is running. My DDS was on `_b` with V1.5.25, and the V1.6.27 update moved it to `_a`.

## 2. Get the stock init_boot image

Anbernic's files aren't in this repo and won't be. There are two ways to get the right one, and both end with the same check.

**Download it.** [bestoko/RG-DDS-Root](https://github.com/bestoko/RG-DDS-Root) keeps stock images for each firmware:

| Firmware | File | SHA-256 |
|---|---|---|
| V1.5.25 (slot `_b`) | [init_boot_b.img](https://github.com/bestoko/RG-DDS-Root/blob/main/backup/V1.5.25/init_boot_b.img) | `bf57edd21590098ac92566250ad2fbdf496bc2d16c27c1d5bc52de01d251478e` |
| V1.6.27 | [init_boot_a.img](https://github.com/bestoko/RG-DDS-Root/blob/main/backup/V1.6.27/init_boot_a.img) | `e95868d288e327311b578eaf3e4551c15a9231de86866d6e58333f78621f94cd` |

**Or take it from Anbernic's own update.** The DDS downloads its updates as a zip from a public address, and [`tools/ota_init_boot.py`](../tools/ota_init_boot.py) can rebuild `init_boot` from one. That's how a new firmware can be supported without waiting for somebody else to post the file:

```
python tools/ota_init_boot.py update.zip --old init_boot-V1.5.25.img --out init_boot-V1.6.27.img
```

It needs the previous version's image because the updates only contain what changed, and Python's `brotli` package (`pip install brotli`). bestoko keeps the update zips as well.

**Check it before you use it.** You don't have to take the checksums in that table on trust from whoever uploaded the files. They're written inside Anbernic's V1.6.27 update, which lists what `init_boot` has to look like before and after. If yours is different, don't flash it.

- Windows: `certutil -hashfile init_boot.img SHA256`
- Mac: `shasum -a 256 init_boot.img`
- Linux: `sha256sum init_boot.img`

Keep the untouched image somewhere safe. It's your way back, and you'll need it before the next firmware update.

## 3. Patch it with Magisk

1. Install the app and copy the image over:
   ```
   adb install Magisk-v31.1.apk
   adb push init_boot.img /sdcard/Download/
   ```
2. On the DDS open Magisk, tap **Install** next to Magisk, scroll to the bottom and tap **Patch firmware / image**.
3. Leave it on **Select from storage**, tap OK, and pick the file from Downloads.
4. It finishes with the name of the new file, like `magisk_patched-31100_VaOrk.img`. Copy it back using the name it gave you:
   ```
   adb pull /sdcard/Download/magisk_patched-31100_VaOrk.img
   ```

The letters at the end of the name are random but the contents aren't. With Magisk 31.1 you should get exactly these, so check again:

| Firmware | SHA-256 after patching with Magisk 31.1 |
|---|---|
| V1.5.25 | `755b54a420ee52ecb84fb78c824143a971b17b610f28c43ed90b535c5f9b16b3` |
| V1.6.27 | `3f0439ffb1fdc2752a5d5e2c9f377fb97fcfddb29045aef6fbbf8b12dcf08f92` |

## 4. Flash it

```
adb reboot fastboot
fastboot getvar current-slot
fastboot flash init_boot_a magisk_patched-31100_VaOrk.img
fastboot reboot
```

Use `init_boot_b` if your slot is `_b`. The second command should agree with what you saw in step 1 - if it doesn't, stop there and run `fastboot reboot`.

It has to be `adb reboot fastboot`, not `adb reboot bootloader`. They sound the same, but bestoko found the bootloader one can't write this partition on the DDS.

The bootloader on my unit was unlocked out of the box, so there was no unlock step and no data wipe. If fastboot says the device is locked, yours isn't like mine. Unlocking normally wipes a device, so back up first.

## 5. Switch on root

Magisk 31.1 doesn't pop up to ask for permission any more. You switch each thing on yourself:

1. Open Magisk on the DDS. If it asks to do additional setup, let it, and let it restart.
2. Tap **Superuser** at the bottom, then the **+** button, and tick **Shell** ([screenshots](../GUIDE.md#5-tick-shell-in-magisk)).
3. Check it with `adb shell su -c id`. You're rooted if it prints `uid=0(root)`.

## 6. Install the display module

Download the setup zip from the [latest release](https://github.com/ctyldsley/rg-dds-overdrive/releases/latest). The module and the tile app are both inside it. Then:

```
adb push rg-dds-overdrive-v0.3.0.zip /data/local/tmp/
adb shell su -c "magisk --install-module /data/local/tmp/rg-dds-overdrive-v0.3.0.zip"
adb install ddsod-tile.apk
adb shell cmd statusbar add-tile io.github.ctyldsley.ddsod/.ColourTile
adb shell cmd statusbar add-tile io.github.ctyldsley.ddsod/.OdTile
adb reboot
```

Last, open Magisk, tap **Superuser** then **+**, and tick **DDS Display** so the tiles can do their job.

## Taking a firmware update

Updates refuse to install over a patched `init_boot`, with "Upgrade failed. Please try again or contact support." So put the stock image back first:

```
adb reboot fastboot
fastboot flash init_boot_a init_boot.img
fastboot reboot
```

Use the image for the firmware you're **on now**, and the slot you're on now. Then update on the DDS as normal, and do steps 1 to 5 again with the new firmware's image. The slot will probably have changed. The module, its settings and your Superuser choices are all kept, so there's no step 6.

If you know your way around Magisk you can keep root through the update: put the stock image back with `dd` while still rooted, install the update, and use Magisk's **Install to inactive slot (After OTA)** before restarting. bestoko's [guide](https://github.com/bestoko/RG-DDS-Root/blob/main/README.en.md) covers the same approach with KernelSU. I haven't done it that way.

## Going back to stock

Remove the display module in Magisk, restart, then flash the stock image as above.

## What doesn't count as root

The DDS ships with two things that look like root and aren't enough:

- `/system/bin/anbernicsu root <command>` gives you user ID 0, but it stays inside the shell's SELinux sandbox. It can't read partitions or touch display settings.
- The root scripts screen in the RG Settings app has the same problem. It runs as ID 0 in a confined domain, one line at a time.

Neither can load a module into the compositor.

## Other tools

- [Taproot](https://github.com/jesussaves-dev/Taproot) roots the DDS from Linux through Qualcomm's emergency mode, with proper backups and a recovery tool. Its author reports that a patched V1.5.25 image wouldn't start on their unit. Mine has run fine on one, so I don't know what the difference was.
- [bestoko/RG-DDS-Root](https://github.com/bestoko/RG-DDS-Root) has stock images, full partition backups and a KernelSU route.
