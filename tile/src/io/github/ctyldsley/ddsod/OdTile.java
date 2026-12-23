package io.github.ctyldsley.ddsod;

import android.service.quicksettings.Tile;
import android.service.quicksettings.TileService;

/** Quick Settings tile that switches the overdrive hook on (mode 3) and off (mode 1). Needs root. */
public class OdTile extends TileService {
    private static final String MODE = "persist.ddsod.mode";

    private static boolean isOn() { return "3".equals(Root.run("getprop", MODE)); }

    private void show(boolean on, String note) {
        Tile t = getQsTile();
        if (t == null) return;
        t.setState(on ? Tile.STATE_ACTIVE : Tile.STATE_INACTIVE);
        t.setLabel("Overdrive");
        t.setSubtitle(note != null ? note : on ? "On" : "Off");
        t.updateTile();
    }

    @Override public void onStartListening() { show(isOn(), null); }

    @Override public void onClick() {
        final boolean on = !isOn();
        show(on, null);
        new Thread(() -> {
            boolean ok = Root.set(MODE, on ? "3" : "1");
            getMainExecutor().execute(() -> show(isOn(), ok ? null : "Allow in Magisk"));
        }).start();
    }
}
