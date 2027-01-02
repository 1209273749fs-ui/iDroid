// SPDX-License-Identifier: GPL-3.0-or-later
package dev.tianmen.duo.lab;

import java.io.File;
import java.io.IOException;

public class RunGuest {
    public static void main(String[] args) throws Exception {
        File parent = new File(args[0]);
        if (parent.list().length != 0) throw new AssertionError("expected empty test directory");
        for (int i = 2; i < args.length; ++i) {
            boolean ok;
            try {
                int[] frame = GuestTrial.run(parent, new File(args[1]), new File(args[i]));
                ok = frame != null && frame.length == 4096 && frame[0] == 0xff000000 && frame[4095] == 0xfff8e0f0;
            } catch (IOException ex) {
                ok = false;
            }
            if (ok != (i == 2) || parent.list().length != 0)
                throw new AssertionError("trial or cleanup failed " + i);
        }
        System.out.println("Guest trial and cleanup passed: " + (args.length - 2));
    }
}
