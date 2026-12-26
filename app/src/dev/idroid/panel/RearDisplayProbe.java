// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import android.os.Handler;
import android.os.Looper;
import java.lang.reflect.Method;
import java.lang.reflect.Proxy;
import java.util.function.Consumer;

/** Optional OEM Window Extensions API. Observe availability only, never start a session. */
final class RearDisplayProbe {
    private static final String API = "androidx.window.extensions.";

    static void check(Consumer<String> log) {
        try {
            Object extensions = Class.forName(API + "WindowExtensionsProvider")
                    .getMethod("getWindowExtensions").invoke(null);
            Class<?> ext = Class.forName(API + "WindowExtensions");
            log.accept("windowExtensions=" + ext.getMethod("getVendorApiLevel").invoke(extensions));
            Object area = ext.getMethod("getWindowAreaComponent").invoke(extensions);
            if (area == null) {
                log.accept("rearPresentation=noComponent");
                return;
            }
            Class<?> component = Class.forName(API + "area.WindowAreaComponent");
            Class<?> callback = Class.forName(API + "core.util.function.Consumer");
            Method add = component.getMethod("addRearDisplayPresentationStatusListener", callback);
            Method remove = component.getMethod("removeRearDisplayPresentationStatusListener", callback);
            Method status = Class.forName(API + "area.ExtensionWindowAreaStatus")
                    .getMethod("getWindowAreaStatus");
            Object listener = Proxy.newProxyInstance(callback.getClassLoader(), new Class<?>[]{callback},
                    (self, method, args) -> {
                        switch (method.getName()) {
                            case "hashCode": return System.identityHashCode(self);
                            case "equals": return self == args[0];
                            case "toString": return "RearDisplayProbe";
                            case "accept":
                                try {
                                    log.accept("rearPresentationStatus=" + status.invoke(args[0]));
                                } catch (ReflectiveOperationException | RuntimeException | LinkageError e) {
                                    log.accept("rearPresentation=unreadable");
                                }
                        }
                        return null;
                    });
            new Handler(Looper.getMainLooper()).postDelayed(() -> {
                try {
                    remove.invoke(area, listener);
                } catch (ReflectiveOperationException | RuntimeException | LinkageError e) {
                    log.accept("rearPresentation=removeFailed");
                }
            }, 2500);
            add.invoke(area, listener);
            log.accept("rearPresentation=listenerAdded");
        } catch (ReflectiveOperationException | RuntimeException | LinkageError e) {
            log.accept("rearPresentation=" + e.getClass().getSimpleName());
        }
    }
}
