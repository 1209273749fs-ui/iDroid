// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import android.os.Handler;
import android.os.Looper;
import java.lang.reflect.Method;
import java.lang.reflect.Proxy;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.function.Consumer;

/** Optional OEM Window Extensions API. Observe availability only, never start a session. */
final class RearDisplayProbe {
    private static final String API = "androidx.window.extensions.";
    private static final AtomicBoolean active = new AtomicBoolean(false);

    static void check(Consumer<String> log) {
        if (!active.compareAndSet(false, true)) return;
        try {
            Object extensions = Class.forName(API + "WindowExtensionsProvider")
                    .getMethod("getWindowExtensions").invoke(null);
            Class<?> ext = Class.forName(API + "WindowExtensions");
            log.accept("windowExtensions=" + ext.getMethod("getVendorApiLevel").invoke(extensions));
            Object area = ext.getMethod("getWindowAreaComponent").invoke(extensions);
            if (area == null) {
                log.accept("rearPresentation=noComponent");
                active.set(false);
                return;
            }
            Class<?> component = Class.forName(API + "area.WindowAreaComponent");
            Class<?> callback = Class.forName(API + "core.util.function.Consumer");
            Method addPres = component.getMethod("addRearDisplayPresentationStatusListener", callback);
            Method removePres = component.getMethod("removeRearDisplayPresentationStatusListener", callback);
            Method statusMethod = Class.forName(API + "area.ExtensionWindowAreaStatus")
                    .getMethod("getWindowAreaStatus");
            AtomicBoolean gotPres = new AtomicBoolean(false);
            Object presListener = makeListener(callback, "RearPresentationProbe", arg -> {
                gotPres.set(true);
                try {
                    log.accept("rearPresentationStatus=" + statusMethod.invoke(arg));
                } catch (ReflectiveOperationException | RuntimeException | LinkageError e) {
                    log.accept("rearPresentation=unreadable");
                }
            });

            Method addRear = null, removeRear = null;
            AtomicBoolean gotRear = new AtomicBoolean(false);
            Object rearListener = null;
            try {
                addRear = component.getMethod("addRearDisplayStatusListener", callback);
                removeRear = component.getMethod("removeRearDisplayStatusListener", callback);
                rearListener = makeListener(callback, "RearDisplayProbe", arg -> {
                    gotRear.set(true);
                    log.accept("rearDisplayStatus=" + arg);
                });
            } catch (ReflectiveOperationException | RuntimeException | LinkageError ignored) {}

            final Method finalRemoveRear = removeRear;
            final Object finalRearListener = rearListener;
            new Handler(Looper.getMainLooper()).postDelayed(() -> {
                try {
                    if (!gotPres.get()) log.accept("rearPresentation=timeout");
                    removePres.invoke(area, presListener);
                } catch (ReflectiveOperationException | RuntimeException | LinkageError e) {
                    log.accept("rearPresentation=removeFailed");
                }
                if (finalRemoveRear != null && finalRearListener != null) {
                    try {
                        if (!gotRear.get()) log.accept("rearDisplay=timeout");
                        finalRemoveRear.invoke(area, finalRearListener);
                    } catch (ReflectiveOperationException | RuntimeException | LinkageError e) {
                        log.accept("rearDisplay=removeFailed");
                    }
                }
                active.set(false);
            }, 2500);

            addPres.invoke(area, presListener);
            if (addRear != null && rearListener != null) addRear.invoke(area, rearListener);
            log.accept("rearPresentation=listenerAdded");
        } catch (ReflectiveOperationException | RuntimeException | LinkageError e) {
            log.accept("rearPresentation=" + e.getClass().getSimpleName());
            active.set(false);
        }
    }

    private static Object makeListener(Class<?> callback, String name, Consumer<Object> onAccept) {
        return Proxy.newProxyInstance(callback.getClassLoader(), new Class<?>[]{callback},
                (self, method, args) -> {
                    switch (method.getName()) {
                        case "hashCode": return System.identityHashCode(self);
                        case "equals": return self == args[0];
                        case "toString": return name;
                        case "accept":
                            if (args != null && args.length > 0) onAccept.accept(args[0]);
                    }
                    return null;
                });
    }
}
