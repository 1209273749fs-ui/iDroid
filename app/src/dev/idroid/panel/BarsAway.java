// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import android.os.Handler;
import android.os.Message;
import android.util.Log;
import android.view.View;
import android.view.WindowInsets;

import org.lsposed.hiddenapibypass.HiddenApiBypass;

import java.lang.reflect.Executable;
import java.lang.reflect.Field;
import java.util.List;
import java.util.function.BooleanSupplier;

/**
 * Keeps Android's system bars away from a window whose screen is iOS's.
 *
 * A finger that comes in over the top or the bottom edge makes Android ask the window to show both
 * bars (DisplayPolicy.requestTransientBars). Under BEHAVIOR_DEFAULT the window does, with an
 * animation on its InsetsAnimation thread and a layout of its views, and MainActivity hides them
 * again: each Control Center or Home swipe that starts at the edge showed a dark band over the top
 * and a white bar at the bottom for three frames, and cost the app 60 ms of work just as iOS drew
 * its heaviest frames. The other behaviour asks nothing of the window, and then SystemUI draws its
 * own bars over the picture for seconds. So the window's own message that says "show" is dropped
 * where it comes in: nothing was shown, so nothing is to be hidden. A keyboard's is let through.
 *
 * The message and the handler are Android's own (ViewRootImpl), found by name; where they are not
 * as expected, all stays as it was.
 */
final class BarsAway {
    private static final String TAG = "iDroid";

    private BarsAway() {}

    /** From now on `decor`'s window shows no system bar that it did not ask for, while `away` says so. */
    static boolean install(View decor, BooleanSupplier away) {
        try {
            Object root = null;
            for (Executable m : HiddenApiBypass.getDeclaredMethods(View.class))
                if (m.getName().equals("getViewRootImpl") && m.getParameterCount() == 0) {
                    m.setAccessible(true);
                    root = ((java.lang.reflect.Method) m).invoke(decor);
                }
            if (root == null) return false;
            Field show = named(HiddenApiBypass.getStaticFields(root.getClass()), "MSG_SHOW_INSETS");
            Field queue = named(HiddenApiBypass.getInstanceFields(root.getClass()), "mHandler");
            Field before = named(HiddenApiBypass.getInstanceFields(Handler.class), "mCallback");
            if (show == null || queue == null || before == null) {
                Log.w(TAG, "system bars: this Android's window is another kind, a swipe over the edge shows them");
                return false;
            }
            int what = show.getInt(null);
            Handler handler = (Handler) queue.get(root);
            if (handler == null) return false;
            // Some vendor windows already have a callback. Keep it for every message we pass.
            Handler.Callback previous = (Handler.Callback) before.get(handler);
            before.set(handler, new Handler.Callback() {
                private boolean told;

                @Override public boolean handleMessage(Message m) {
                    if (!drops(m.what == what, m.arg1) || !away.getAsBoolean())
                        return previous != null && previous.handleMessage(m);
                    if (!told) Log.i(TAG, "system bars: a swipe over the edge asked for them, and they stay away");
                    told = true;
                    return true;
                }
            });
            Log.i(TAG, "system bars: kept away from iOS's screen");
            return true;
        } catch (Throwable e) {  // another Android's: as it was
            Log.w(TAG, "system bars: cannot be kept away", e);
            return false;
        }
    }

    /** Whether a message asks for system bars alone. */
    static boolean drops(boolean show, int types) {
        int bars = WindowInsets.Type.systemBars();
        return show && types != 0 && (types & ~bars) == 0;
    }

    private static Field named(List<Field> fields, String name) {
        for (Field f : fields)
            if (f.getName().equals(name)) {
                f.setAccessible(true);
                return f;
            }
        return null;
    }
}
