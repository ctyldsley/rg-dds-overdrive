# RG DDS Overdrive - Magisk module installer.
# Sourced by Magisk's module installer; $MODPATH is where the module is being unpacked.

TESTED_FW="V1.5.25 V1.6.27"

[ "$(getprop ro.product.model)" = "RG DDS" ] || abort "! This module is only for the Anbernic RG DDS"
[ "$ARCH" = "arm64" ] || abort "! Unsupported architecture: $ARCH"

# The module replaces /system/bin/surfaceflinger with a small launcher, so it needs its
# own copy of this firmware's compositor to start. Nothing from Anbernic ships in the zip.
SF=/system/bin/surfaceflinger
[ -f /system/bin/surfaceflinger_ddsod_real ] && SF=/system/bin/surfaceflinger_ddsod_real
REAL=$MODPATH/system/bin/surfaceflinger_ddsod_real
SIZE=$(stat -c %s "$SF" 2>/dev/null)
[ -n "$SIZE" ] && [ "$SIZE" -gt 1000000 ] || abort "! Could not find the stock compositor at $SF"
ui_print "- Copying this firmware's compositor ($SIZE bytes)"
cp -f "$SF" "$REAL" || abort "! Copy failed"
cmp -s "$SF" "$REAL" || abort "! Copy does not match the original"

set_perm_recursive "$MODPATH" 0 0 0755 0644
set_perm "$MODPATH/system/bin/surfaceflinger" 0 2000 0755 u:object_r:surfaceflinger_exec:s0
set_perm "$REAL" 0 2000 0755 u:object_r:system_file:s0
set_perm "$MODPATH/system/lib64/libddsod.so" 0 0 0644 u:object_r:system_lib_file:s0
set_perm "$MODPATH/post-fs-data.sh" 0 0 0755
set_perm "$MODPATH/service.sh" 0 0 0755
set_perm "$MODPATH/uninstall.sh" 0 0 0755

FW=$(getprop ro.build.display.id)
echo "$FW" > "$MODPATH/firmware"   # post-fs-data.sh logs it if this changes
if [ -z "$(getprop persist.ddsod.mode)" ]; then
  setprop persist.ddsod.mode 3
  ui_print "- Overdrive will be ON after the reboot"
  case " $TESTED_FW " in *" $FW "*) ;; *)
    ui_print "- Note: firmware $FW has not been tested (tested: $TESTED_FW)."
    ui_print "  If the picture looks wrong, use the off switch below." ;;
  esac
else
  ui_print "- Keeping your existing setting (mode $(getprop persist.ddsod.mode))"
fi
ui_print "- Colours are left as they are until you pick a strength with the Colour tile"
ui_print "- Off switch at any time: su -c setprop persist.ddsod.mode 1"
ui_print "- Reboot to finish"
