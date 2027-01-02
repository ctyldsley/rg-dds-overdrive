package io.github.ctyldsley.ddsod;

import android.service.quicksettings.Tile;
import android.service.quicksettings.TileService;

/** Quick Settings tile that steps through the overdrive strengths, then off. Needs root. */
public class OdTile extends TileService {
    private static final String MODE = "persist.ddsod.mode";
    private static final String RISE = "persist.ddsod.rise";
    private static final String FALL = "persist.ddsod.fall";
    // Percent of the measured table for brightening and darkening pixels. Strong is the
    // hook's own default, so it is also what you get when neither property is set.
    private static final String[] NAME = {"Off", "Light", "Medium", "Strong"};
    private static final int[] R = {0, 40, 70, 100};
    private static final int[] F = {0, 60, 90, 115};

    private static int prop(String name, int def) {
        try { return Integer.parseInt(Root.run("getprop", name)); } catch (NumberFormatException e) { return def; }
    }

    /** Index into NAME, or -1 if the strengths were set by hand to something else. */
    private static int current() {
        if (prop(MODE, 1) != 3) return 0;
        int r = prop(RISE, 100), f = prop(FALL, 115);
        for (int i = 1; i < NAME.length; i++) if (r == R[i] && f == F[i]) return i;
        return -1;
    }

    private void show(int i, String note) {
        Tile t = getQsTile();
        if (t == null) return;
        t.setState(i == 0 ? Tile.STATE_INACTIVE : Tile.STATE_ACTIVE);
        t.setLabel("Overdrive");
        t.setSubtitle(note != null ? note : i < 0 ? "Custom" : NAME[i]);
        t.updateTile();
    }

    @Override public void onStartListening() { show(current(), null); }

    @Override public void onClick() {
        // From a custom strength, go to Off first rather than overwriting it.
        final int now = current(), next = now < 0 ? 0 : (now + 1) % NAME.length;
        show(next, null);
        new Thread(() -> {
            boolean ok = next == 0 ? Root.set(MODE, "1")
                : Root.set(RISE, "" + R[next]) && Root.set(FALL, "" + F[next]) && Root.set(MODE, "3");
            getMainExecutor().execute(() -> show(current(), ok ? null : "Allow in Magisk"));
        }).start();
    }
}
