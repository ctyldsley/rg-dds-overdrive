#!/system/bin/sh
# Runs when the module is removed. Clears the module's settings.
for p in mode rise fall split stats repaint saturation; do
  resetprop -p --delete persist.ddsod.$p 2>/dev/null
done
