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
public final class BarsAway {  // (Tianmen builds it in too, for its own window)
    private static final String TAG = "iDroid";

    private static final String SOME_ARGS = "com.android.internal.os.SomeArgs";

    private BarsAway() {}

    /** From now on `decor`'s window shows no system bar that it did not ask for, while `away` says so. */
    public static boolean install(View decor, BooleanSupplier away) {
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
            // Android 17 packs the types into the message's object, and its arg1 is 0.
            Field packed = packedTypes();
            Handler handler = (Handler) queue.get(root);
            if (handler == null) return false;
            // Some vendor windows already have a callback. Keep it for every message we pass.
            Handler.Callback previous = (Handler.Callback) before.get(handler);
            Handler.Callback ours = new Handler.Callback() {
                private boolean told;

                @Override public boolean handleMessage(Message m) {
                    boolean show = m.what == what;
                    int types = show ? types(m, packed) : 0;
                    if (!drops(show, types) || !away.getAsBoolean()) {
                        if (show) Log.i(TAG, "system bars: shown, types " + types + (away.getAsBoolean() ? "" : ", iOS is not in front"));
                        return previous != null && previous.handleMessage(m);
                    }
                    if (!told) Log.i(TAG, "system bars: a swipe over the edge asked for them, and they stay away");
                    told = true;
                    return true;
                }
            };
            if (!put(before, handler, ours)) {
                Log.w(TAG, "system bars: this Android's window takes no callback, a swipe over the edge shows them");
                return false;
            }
            Log.i(TAG, "system bars: kept away from iOS's screen (message " + what + (packed == null ? ")" : ", packed)"));
            return true;
        } catch (Throwable e) {  // another Android's: as it was
            Log.w(TAG, "system bars: cannot be kept away", e);
            return false;
        }
    }

    /**
     * Sets a handler's callback. On Android 17 the library finds fields through a second copy of their
     * class: they read well, but their type is the copy's, and set() refuses every value as not of it.
     * Then it is written at the field's place, after a handler of our own has shown that to be right.
     */
    private static boolean put(Field field, Handler handler, Handler.Callback value) throws Exception {
        try {
            field.set(handler, value);
        } catch (IllegalArgumentException | IllegalAccessException refused) {
            Class<?> type = Class.forName("sun.misc.Unsafe");
            Field the = type.getDeclaredField("theUnsafe");
            the.setAccessible(true);
            Object unsafe = the.get(null);
            long at = (Long) type.getMethod("objectFieldOffset", Field.class).invoke(unsafe, field);
            Handler.Callback known = m -> false;
            Handler probe = new Handler(handler.getLooper(), known);
            if (type.getMethod("getObject", Object.class, long.class).invoke(unsafe, probe, at) != known) return false;
            type.getMethod("putObject", Object.class, long.class, Object.class).invoke(unsafe, handler, at, value);
        }
        return field.get(handler) == value;
    }

    private static Field packedTypes() {
        try {
            return named(HiddenApiBypass.getInstanceFields(Class.forName(SOME_ARGS)), "arg1");
        } catch (Throwable e) {
            return null;
        }
    }

    /** The insets types a "show" message is about; 0 if it does not say. */
    private static int types(Message m, Field packed) {
        if (m.arg1 != 0 || packed == null || m.obj == null || !m.obj.getClass().getName().equals(SOME_ARGS)) return m.arg1;
        try {
            Object types = packed.get(m.obj);
            return types instanceof Integer ? (Integer) types : 0;
        } catch (IllegalAccessException e) {
            return 0;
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
