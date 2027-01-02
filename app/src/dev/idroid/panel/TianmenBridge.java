// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.hardware.display.DisplayManager;
import android.os.*;
import android.view.*;

// Keep the guest in its original sandbox. Only the signed client can request
// an interactive view. Android routes input through the host's window token.
public final class TianmenBridge extends Service {
    private static final String CLIENT = "dev.tianmen.duo.lab";
    private static final String CERT = "f1497c79e951da95222672936eb060df5de6c76cbfc8d844eb2e5647c21f61d4";
    // Told with the view. 1: takes 7, a new size in place, and 10, Android's back; tells 8, whether to stay upright, and 9, no new size.
    private static final int PROTOCOL = 1;
    private final Handler main = new Handler(Looper.getMainLooper(), this::receive);
    private final Messenger endpoint = new Messenger(main);
    private volatile Messenger owner;
    private IBinder.DeathRecipient death;
    private SurfaceControlViewHost host;
    private PanelView panel;
    private PanelLink link;
    private AudioLink audio;
    private HomeReady ready;
    private MotionLink motion;
    private DuoOrientationLock lock;
    private BackToIos back;
    private int orientation = -1;
    private int uid = -1;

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
        if(m.replyTo==null) return true;
        if(m.what==3 && m.sendingUid==uid && m.replyTo.equals(owner)) stopSession(false);
        if(m.what==7 && m.sendingUid==uid && m.replyTo.equals(owner)) {
            boolean done=false;
            try {
                if(host!=null && fits(m.arg1,m.arg2)) { resize(m.arg1,m.arg2); done=true; }
            } catch(RuntimeException e) { android.util.Log.w("TianmenBridge","no new size in place",e); }
            try { if(!done) m.replyTo.send(Message.obtain(null,9)); } catch(RemoteException ignored) {}
            return true;
        }
        if(m.what==10 && m.sendingUid==uid && m.replyTo.equals(owner)) {
            if(back!=null) back(m.arg1,m.arg2,m.getData());
            return true;
        }
        if(m.what!=6 || !trusted(m.sendingUid)) return true;
        try {
            IBinder token=m.getData().getBinder("window");
            if(token==null || !fits(m.arg1,m.arg2) || Device.current(this)!=Device.DUO ||
                    getSharedPreferences("panel",MODE_PRIVATE).getBoolean(LockScreen.LOCK_PREF,false)) {
                m.replyTo.send(Message.obtain(null,5));
                return true;
            }
            if(owner!=null) stopSession(true);
            Messenger session=m.replyTo;
            owner=session;
            uid=m.sendingUid;
            death=()->main.post(()->{ if(owner==session) stopSession(false); });
            session.getBinder().linkToDeath(death,0);
            int width=m.arg1, height=m.arg2;
            // Let the normal Activity release its link when switching clients.
            main.postDelayed(()->attach(session,token,width,height),400);
        } catch(RemoteException | RuntimeException e) { failure(e); }
        return true;
    }
    private static boolean fits(int width, int height) {
        return width>=320 && height>=320 && width<=4096 && height<=4096 && (long)width*height<=5000000;
    }
    // A turn or a fold: what MainActivity does in onConfigurationChanged.
    private void resize(int width, int height) {
        host.relayout(width,height);
        if(link!=null) link.refreshDisplayRotation();
        if(motion!=null) motion.refreshDisplay(panel.getContext());
        syncOrientation();
        panel.syncRotation();
    }
    // Android's back belongs to the window that has it, and comes as it happens: arg1 is the step, arg2
    // the edge, the finger is in the view's own coordinates (none: a key).
    private void back(int step, int edge, android.os.Bundle at) {
        float x=at.getFloat("x",Float.NaN), y=at.getFloat("y",Float.NaN), progress=at.getFloat("progress",0);
        if(step==0) back.start(edge,x,y,progress);
        else if(step==1) back.move(x,y,progress);
        else if(step==2) back.cancel();
        else if(step==3 && !back.invoke() && panel.showsIos()) panel.home();
    }
    // iOS's lock holds its outer picture upright; the inner panel's window is always free.
    private void syncOrientation() {
        if(owner==null || panel==null || lock==null) return;
        Display display=getSystemService(DisplayManager.class).getDisplay(Display.DEFAULT_DISPLAY);
        Display.Mode mode=display==null?null:display.getMode();
        boolean outer=mode!=null && Math.min(mode.getPhysicalWidth(),mode.getPhysicalHeight())<1500;
        int next=outer && lock.locked()?1:0;
        if(next==orientation) return;
        orientation=next;
        panel.setPortraitLocked(next==1);
        try { owner.send(Message.obtain(null,8,next,0)); } catch(RemoteException ignored) {}
    }
    private void attach(Messenger session,IBinder token,int width,int height) {
        if(owner!=session) return;
        try {
            MainActivity old=MainActivity.shown();
            if(old!=null && old.onScreen()) { stopSession(true); return; }
            Display display=getSystemService(DisplayManager.class).getDisplay(Display.DEFAULT_DISPLAY);
            Context window=createWindowContext(display,WindowManager.LayoutParams.TYPE_APPLICATION,null);
            Context themed=new ContextThemeWrapper(window,R.style.Panel);
            host=new SurfaceControlViewHost(themed,display,token);
            panel=new PanelView(themed);
            link=new PanelLink(panel,themed,new Gamepad(main));
            panel.setLink(link);
            back=new BackToIos(panel,Device.DUO,true,()->MainActivity.rightEdgeForwardsToIos(this));
            ready=new HomeReady(themed,panel,new GuestShare(themed,Device.DUO.home(themed),
                    ()->main.post(()->{ if(owner==session) stopSession(true); })),
                    ()->main.post(()->{ if(owner==session && lock!=null) lock.onHomeReady(); }));
            panel.setOnTouchListener((v,e)->{
                if (e.getActionMasked()==MotionEvent.ACTION_DOWN) {
                    android.util.Log.i("TianmenBridge","first touch");
                    v.setOnTouchListener(null);
                }
                return false;
            });
            host.setView(panel,width,height);
            SurfaceControlViewHost.SurfacePackage pkg=host.getSurfacePackage();
            if(pkg==null) { stopSession(true); return; }
            try { session.send(Message.obtain(null,4,PROTOCOL,0,pkg)); }
            finally { pkg.release(); }
            SessionLog.waiting();
            new Thread(()->boot(session),"TianmenBoot").start();
        } catch(RemoteException | RuntimeException e) { failure(e); }
    }
    private void boot(Messenger session) {
        Context app=getApplicationContext();
        try {
            synchronized(Kernel.class) {
                if(owner!=session) return;
                if(Kernel.needsSetup(app) || Kernel.displayFailure()!=null ||
                        Kernel.boot(app)!=Kernel.State.RUNNING) {
                    main.post(()->{if(owner==session) stopSession(true);});
                    return;
                }
                BackgroundService.start(app);
            }
            main.post(()->{
                if(owner!=session) return;
                try {
                    panel.clearFailure(false);
                    panel.observe(link,Kernel.stats,false);
                    link.start(PanelLink.socketPath(app));
                    ready.start();
                    audio=BackgroundService.takeAudio();
                    if(audio==null) audio=new AudioLink();
                    audio.start(app,AudioLink.socketPath(app));
                    motion=MotionLink.start(panel.getContext());
                    lock=new DuoOrientationLock(TianmenBridge.this,()->{ if(owner==session) syncOrientation(); });
                    lock.start();
                    syncOrientation();
                    android.util.Log.i("TianmenBridge","panel connected");
                } catch(RuntimeException e) { failure(e); }
            });
        } catch(RuntimeException e) { main.post(()->{if(owner==session) failure(e);}); }
    }
    private void failure(Exception e) {
        android.util.Log.w("TianmenBridge",e.getClass().getSimpleName()+(e.getStackTrace().length==0?"":" "+e.getStackTrace()[0]));
        stopSession(true);
    }
    private void stopSession(boolean failed) {
        if (failed && owner!=null) {
            try { owner.send(Message.obtain(null,5)); } catch(RemoteException ignored) {}
        }
        if (owner!=null && death!=null) {
            try { owner.getBinder().unlinkToDeath(death,0); } catch(RuntimeException ignored) {}
        }
        owner=null;
        death=null;
        uid=-1;
        if(lock!=null) lock.stop();
        if(ready!=null) ready.stop();
        if(motion!=null) motion.release();
        if(audio!=null && !BackgroundService.keepAudio(audio)) audio.stop();
        if(host!=null) host.release();
        if(link!=null) link.stop();
        back=null; lock=null; orientation=-1;
        ready=null; motion=null; audio=null; host=null; panel=null; link=null;
    }
    @Override public boolean onUnbind(Intent i) { stopSession(false); return false; }
    @Override public void onDestroy() { stopSession(false); super.onDestroy(); }
}
