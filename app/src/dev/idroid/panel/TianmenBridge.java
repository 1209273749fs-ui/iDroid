// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import android.app.ActivityOptions;
import android.app.Service;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.hardware.display.DisplayManager;
import android.hardware.display.VirtualDisplay;
import android.os.*;
import android.view.MotionEvent;
import android.view.Surface;

// A private output for the signed Tianmen client. No filesystem or kernel endpoint
// leaves the original uid. The client cannot choose a target app or display id.
public final class TianmenBridge extends Service {
    private static final String CLIENT = "dev.tianmen.duo.lab";
    private static final String CERT = "f1497c79e951da95222672936eb060df5de6c76cbfc8d844eb2e5647c21f61d4";
    private final Handler main = new Handler(Looper.getMainLooper(), this::receive);
    private final Messenger endpoint = new Messenger(main);
    private Messenger owner;
    private IBinder.DeathRecipient death;
    private VirtualDisplay display;
    private int uid = -1;
    private final Runnable timeout = () -> stopSession(true);

    public static final class Screen extends MainActivity {
        @Override protected void onResume() {
            super.onResume();
            TianmenBridge b = live;
            if (b == null || !b.owns(this)) {
                finish();
                return;
            }
            b.main.removeCallbacks(b.timeout);
            b.notifyClient(4);
        }
    }
    private static TianmenBridge live;
    private boolean owns(MainActivity a) {
        return a instanceof Screen && display != null && display.getDisplay() != null
                && a.getWindowManager().getDefaultDisplay().getDisplayId() == display.getDisplay().getDisplayId();
    }
    private boolean trusted(int id) {
        if (Build.VERSION.SDK_INT < 34) return false;
        PackageManager pm = getPackageManager();
        byte[] digest = new byte[32];
        for (int k=0; k<32; ++k) digest[k]=(byte)Integer.parseInt(CERT.substring(k*2,k*2+2),16);
        try {
            return id == pm.getPackageUid(CLIENT,0)
                    && pm.hasSigningCertificate(CLIENT,digest,PackageManager.CERT_INPUT_SHA256);
        } catch (PackageManager.NameNotFoundException e) { return false; }
    }
    @Override public IBinder onBind(Intent intent) { return endpoint.getBinder(); }

    private boolean receive(Message m) {
        if (m.replyTo == null) return true;
        try {
            if (m.what == 1) {
                if (!trusted(m.sendingUid) || !(m.obj instanceof Surface)) return true;
                Surface s = (Surface)m.obj;
                try {
                    if (owner != null || !s.isValid() || m.arg1<320 || m.arg2<320
                            || m.arg1>4096 || m.arg2>4096 || (long)m.arg1*m.arg2>5000000) return true;
                    owner = m.replyTo;
                    uid = m.sendingUid;
                    Messenger session = owner;
                    death = () -> main.post(() -> { if (owner == session) stopSession(false); });
                    owner.getBinder().linkToDeath(death,0);
                    int flags = DisplayManager.VIRTUAL_DISPLAY_FLAG_OWN_CONTENT_ONLY;
                    display = getSystemService(DisplayManager.class).createVirtualDisplay(
                            "Tianmen-iOS",m.arg1,m.arg2,getResources().getDisplayMetrics().densityDpi,s,flags);
                    if (display == null) { stopSession(true); return true; }
                    live = this;
                    ActivityOptions options = ActivityOptions.makeBasic()
                            .setLaunchDisplayId(display.getDisplay().getDisplayId());
                    main.postDelayed(timeout,12000);
                    startActivity(new Intent(this,Screen.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK
                            | Intent.FLAG_ACTIVITY_MULTIPLE_TASK | Intent.FLAG_ACTIVITY_EXCLUDE_FROM_RECENTS),
                            options.toBundle());
                } finally { s.release(); }
            } else if (uid == m.sendingUid && m.replyTo.equals(owner)) {
                if (m.what == 3) stopSession(false);
                if (m.what == 2 && m.obj instanceof MotionEvent) {
                    MotionEvent e = (MotionEvent)m.obj;
                    try {
                        MainActivity a = MainActivity.shown();
                        if (owns(a) && a.onScreen() && !a.isFinishing() && !a.isDestroyed())
                            a.dispatchTouchEvent(e);
                    } finally { e.recycle(); }
                }
            }
        } catch (RemoteException | RuntimeException e) {
            android.util.Log.w("TianmenBridge",e.getClass().getSimpleName());
            stopSession(true);
        }
        return true;
    }
    private void notifyClient(int what) {
        try { if(owner!=null) owner.send(Message.obtain(null,what)); }
        catch(RemoteException ignored) {}
    }
    private void stopSession(boolean failed) {
        main.removeCallbacks(timeout);
        if (failed) notifyClient(5);
        if (owner != null && death != null) {
            try { owner.getBinder().unlinkToDeath(death,0); } catch (RuntimeException ignored) {}
        }
        owner=null;
        death=null;
        uid=-1;
        if(live==this) live=null;
        MainActivity active=MainActivity.shown();
        if (owns(active) && !active.isFinishing()) active.finishAndRemoveTask();
        VirtualDisplay old=display;
        display=null;
        if(old!=null) old.release();
    }
    @Override public boolean onUnbind(Intent i) { stopSession(false); return false; }
    @Override public void onDestroy() { stopSession(false); super.onDestroy(); }
}
