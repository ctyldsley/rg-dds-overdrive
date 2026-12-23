package io.github.ctyldsley.ddsod;

import java.io.BufferedReader;
import java.io.InputStreamReader;

/** Runs a command and returns its first line of output. */
final class Root {
    static String run(String... cmd) {
        try {
            Process p = Runtime.getRuntime().exec(cmd);
            BufferedReader r = new BufferedReader(new InputStreamReader(p.getInputStream()));
            String line = r.readLine();
            p.waitFor();
            return line == null ? "" : line.trim();
        } catch (Exception e) {
            return "";
        }
    }

    /** Sets a property as root. False if root was refused or the value did not stick. */
    static boolean set(String name, String value) {
        run("su", "-c", "setprop " + name + " " + value);
        return value.equals(run("getprop", name));
    }

    private Root() {}
}
