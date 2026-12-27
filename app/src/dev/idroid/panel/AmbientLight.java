// SPDX-License-Identifier: GPL-3.0-or-later

package dev.idroid.panel;

import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.os.Handler;
import android.os.SystemClock;
import android.util.Log;

/**
 * This phone's ambient light as the iPhone's colour light sensor (kernel/hostlink.h kAmbientLight):
 * the light's CIE XYZ, Y in lux, on while iOS wants its samples. Android's light sensor gives the
 * lux; the colour temperature comes from the phone's own colour sensor where it has one Android
 * names (Xiaomi's front one), and is daylight's otherwise, which True Tone leaves as it is.
 */
final class AmbientLight implements SensorEventListener {
    private static final String TAG = "iDroidLight";
    private static final int FASTEST_US = 50_000;
    private static final float DAYLIGHT_K = 6504;
    // Colour sensors by their vendor's type names, the first the phone has. Xiaomi's stream
    // reports every 100 ms; its on-change twin can stay silent for minutes while the light moves.
    private static final String[] CCT_TYPES = {"xiaomi.sensor.front_cct_strm", "xiaomi.sensor.front_cct"};

    // The colour sensor's latest values as they came, for the logs.
    private static volatile String colourSample = "no colour sample yet";
    private static volatile int colourSamples;

    interface Sink {
        void sensor(long nanos, int sensor, float x, float y, float z);
    }

    private final SensorManager manager;
    private final Sink sink;
    private final Handler handler;
    private final Sensor lux, cct;
    private final boolean xiaomi18Fold;
    private int micros;  // what it is on at; 0: off (guarded by this)
    private float lastLux = -1, lastKelvin = DAYLIGHT_K;  // guarded by this

    AmbientLight(SensorManager manager, PanelLink link, Handler handler) {
        this(manager, link::sensor, handler);
    }

    AmbientLight(SensorManager manager, Sink sink, Handler handler) {
        this.manager = manager;
        this.sink = sink;
        this.handler = handler;
        lux = manager.getDefaultSensor(Sensor.TYPE_LIGHT);
        Sensor colour = null;
        for (String type : CCT_TYPES) {
            for (Sensor s : manager.getSensorList(Sensor.TYPE_ALL)) {
                if (type.equals(s.getStringType()) && !s.isWakeUpSensor()) {
                    colour = s;
                    break;
                }
            }
            if (colour != null) break;
        }
        // Another name for one, by a phone newer than these: its first value is checked as it comes.
        if (colour == null) {
            for (Sensor s : manager.getSensorList(Sensor.TYPE_ALL)) {
                String type = String.valueOf(s.getStringType()).toLowerCase(java.util.Locale.ROOT);
                if (type.contains("cct") && !type.contains("rear") && !type.contains("back") && !s.isWakeUpSensor()) {
                    colour = s;
                    break;
                }
            }
        }
        cct = colour;
        xiaomi18Fold = colour != null && colour.getName().startsWith("TCS3760");
        Log.i(TAG, "light " + (lux != null ? lux.getName() : "none") + ", colour "
                + (cct != null ? cct.getName() + " (" + cct.getStringType() + ")" : "none"));
    }

    /** The phone's light and colour sensors, for the logs. */
    static String describe(SensorManager manager) {
        StringBuilder out = new StringBuilder();
        for (Sensor s : manager.getSensorList(Sensor.TYPE_ALL)) {
            String words = (s.getStringType() + " " + s.getName()).toLowerCase(java.util.Locale.ROOT);
            if (s.getType() != Sensor.TYPE_LIGHT && !words.contains("cct") && !words.contains("color")
                    && !words.contains("rgb") && !words.contains("light") && !words.contains("als")) continue;
            out.append(s.getName()).append(" (").append(s.getStringType()).append(", type ").append(s.getType())
                    .append(", mode ").append(s.getReportingMode()).append(", max ").append(s.getMaximumRange())
                    .append(s.isWakeUpSensor() ? ", wakes" : "").append(")\n");
        }
        if (out.length() == 0) out.append("none\n");
        return out.append("colour samples ").append(colourSamples).append(", latest ").append(colourSample)
                .append('\n').toString();
    }

    /** iOS wants a sample every `us` microseconds; 0: none. */
    synchronized void rate(int us) {
        if (lux == null || micros == us) return;
        if (micros != 0) manager.unregisterListener(this);
        if (us == 0) {
            resetState();
            return;
        }
        micros = us;
        int at = Math.max(us, FASTEST_US);
        manager.registerListener(this, lux, at, handler);
        if (cct != null) manager.registerListener(this, cct, at, handler);
    }

    synchronized void off() {
        manager.unregisterListener(this);
        resetState();
    }

    private void resetState() {
        micros = 0;
        lastLux = -1;
        lastKelvin = DAYLIGHT_K;
    }

    @Override
    public void onSensorChanged(SensorEvent e) {
        if (e == null || e.values == null || e.values.length == 0) return;
        boolean colour = cct != null && e.sensor == cct;
        // The Xiaomi 18 Fold's colour sensor (TCS3760) gives the light in lux before the kelvin.
        int at = colour && xiaomi18Fold && e.values.length > 1 ? 1 : 0;
        if (colour && ++colourSamples % 20 == 1) colourSample = java.util.Arrays.toString(e.values);
        float[] xyz = updateSample(colour, e.values[at]);
        if (xyz == null) return;
        long nanos = e.timestamp - (SystemClock.elapsedRealtimeNanos() - System.nanoTime());
        sink.sensor(nanos, MotionSensors.AMBIENT_LIGHT, xyz[0], xyz[1], xyz[2]);
    }

    synchronized float[] updateSample(boolean isCct, float value) {
        if (micros == 0) return null;
        if (isCct) {
            // Xiaomi's front sensor: the temperature in kelvin first (then its raw channels).
            if (value >= 1000 && value <= 25000) lastKelvin = value;
            if (lastLux < 0) return null;
        } else {
            if (!Float.isFinite(value)) return null;
            lastLux = Math.max(0, value);
        }
        float[] xy = chromaticity(lastKelvin);
        float y = lastLux;
        return new float[] {xy[0] / xy[1] * y, y, (1 - xy[0] - xy[1]) / xy[1] * y};
    }

    @Override
    public void onAccuracyChanged(Sensor sensor, int accuracy) {
    }

    /**
     * CIE 1931 xy of light at `kelvin`: a black body's below 4000 K (Kim et al.'s cubic fit),
     * daylight's above (CIE's daylight locus), where daylight and white LEDs lie. The black
     * body's line there is on the magenta side of them, and True Tone took green out of the
     * screen to make up for it.
     */
    static float[] chromaticity(float kelvin) {
        double t = Math.max(1667, Math.min(25000, kelvin));
        double t2 = t * t, t3 = t2 * t;
        double x, y;
        if (t < 4000) {
            x = -0.2661239e9 / t3 - 0.2343589e6 / t2 + 0.8776956e3 / t + 0.179910;
            double x2 = x * x, x3 = x2 * x;
            y = t <= 2222 ? -1.1063814 * x3 - 1.34811020 * x2 + 2.18555832 * x - 0.20219683
                    : -0.9549476 * x3 - 1.37418593 * x2 + 2.09137015 * x - 0.16748867;
        } else {
            x = t <= 7000 ? -4.6070e9 / t3 + 2.9678e6 / t2 + 0.09911e3 / t + 0.244063
                    : -2.0064e9 / t3 + 1.9018e6 / t2 + 0.24748e3 / t + 0.237040;
            y = -3.000 * x * x + 2.870 * x - 0.275;
        }
        return new float[] {(float) x, (float) y};
    }
}
