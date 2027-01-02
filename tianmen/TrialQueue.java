// SPDX-License-Identifier: GPL-3.0-or-later
package dev.tianmen.duo.lab;

import java.util.concurrent.Executors;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Future;

// Cancellation merely requests interruption. The next generation stays queued
// until the old runnable actually returns, including process and lock cleanup.
final class TrialQueue {
    private final ExecutorService serial = Executors.newSingleThreadExecutor(
            r -> new Thread(r, "TianmenCheck"));
    private volatile boolean running;
    private Future<?> active;
    private Object owner;

    synchronized boolean submit(Object token, Runnable work) {
        boolean busy = running || (active != null && !active.isDone());
        if (active != null) active.cancel(true);
        owner = token;
        active = serial.submit(() -> {
            running = true;
            try { if (current(token)) work.run(); }
            finally { running = false; }
        });
        return busy;
    }

    synchronized void cancel(Object token) {
        if (owner == token) {
            owner = null;
            active.cancel(true);
        }
    }

    synchronized boolean current(Object token) { return owner == token; }
    void shutdown() { serial.shutdown(); }
}
