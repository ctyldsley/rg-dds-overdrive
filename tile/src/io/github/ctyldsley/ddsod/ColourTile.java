package io.github.ctyldsley.ddsod;

import android.service.quicksettings.Tile;
import android.service.quicksettings.TileService;

/** Quick Settings tile that steps through the colour strength presets. Needs root. */
public class ColourTile extends TileService {
    private static final String SAT = "persist.ddsod.saturation";
    // 0 leaves the firmware's own setting alone (1.5x saturation on the DDS as it ships).
    private static final int[] VALUE = {0, 125, 110, 100};
    private static final String[] NAME = {"Anbernic", "Balanced", "Mild", "Natural"};

    private static int current() {
        String v = Root.run("getprop", SAT);
        if (v.isEmpty()) return 0;
        for (int i = 0; i < VALUE.length; i++) if (v.equals("" + VALUE[i])) return i;
        return -1; // set by hand to something else
    }

    private void show(int i, String note) {
        Tile t = getQsTile();
        if (t == null) return;
        t.setState(i == 0 ? Tile.STATE_INACTIVE : Tile.STATE_ACTIVE);
        t.setLabel("Colour");
        t.setSubtitle(note != null ? note : i < 0 ? Root.run("getprop", SAT) + "%" : NAME[i]);
        t.updateTile();
    }

    @Override public void onStartListening() { show(current(), null); }

    @Override public void onClick() {
        final int next = (current() + 1) % VALUE.length;
        show(next, null);
        new Thread(() -> {
            boolean ok = Root.set(SAT, "" + VALUE[next]);
            getMainExecutor().execute(() -> show(current(), ok ? null : "Allow in Magisk"));
        }).start();
    }
}
