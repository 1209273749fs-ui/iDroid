// SPDX-License-Identifier: GPL-3.0-or-later
package dev.tianmen.duo.lab;

import android.app.Activity;
import android.content.*;
import android.graphics.Color;
import android.os.*;
import android.view.*;
import android.widget.*;

// The client owns the physical window and input. Android embeds a remote view
// using this window token and routes touches directly. Never open the iOS volume from this UID.
public final class Desk extends Activity implements SurfaceHolder.Callback {
    private static final String HOST="dev.idroid.panel";
    private final Handler ui=new Handler(Looper.getMainLooper());
    private SurfaceView screen;
    private TextView state;
    private static final int RETRIES=3;
    private static final int SETTLE_MS=150;      // a turn or a fold passes through other sizes
    private static final int STEADY_MS=10000;    // shown for this long, a later loss counts anew
    private final Runnable reconnect=this::connect;
    private final Runnable steady=()->retries=0;
    private boolean resumed, failed;
    private int retries;
    private Session session;

    @Override protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        // Only the DUMP-protected test alias permits a coarse home-grid check.
        if (!getPackageName().concat(".DeskTrial").equals(getComponentName().getClassName()))
            getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
        if(Build.VERSION.SDK_INT>=30) getWindow().setDecorFitsSystemWindows(false);
        WindowManager.LayoutParams attrs=getWindow().getAttributes();
        attrs.layoutInDisplayCutoutMode=WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        // iOS's own rotation is the one animation.
        attrs.rotationAnimation=WindowManager.LayoutParams.ROTATION_ANIMATION_JUMPCUT;
        getWindow().setAttributes(attrs);
        FrameLayout root=new FrameLayout(this);
        screen=new SurfaceView(this);
        // InputDispatcher must hit the embedded input channel before the
        // activity window. A normal SurfaceView hole only changes drawing.
        screen.setZOrderOnTop(true);
        screen.getHolder().setFormat(android.graphics.PixelFormat.TRANSLUCENT);
        root.addView(screen);
        state=new TextView(this);
        state.setTextColor(Color.WHITE);
        state.setTextSize(17);
        state.setGravity(Gravity.CENTER);
        state.setBackgroundColor(0xff101825);
        state.setText("天门正在连接 iOS…");
        root.addView(state);
        screen.getHolder().addCallback(this);
        setContentView(root);
        hideBars();
        View decor=getWindow().getDecorView();
        decor.setOnApplyWindowInsetsListener((v,insets)->{
            // Shown by someone else, as by a dialog or the notification shade: away again.
            if(Build.VERSION.SDK_INT>=30 && insets.isVisible(WindowInsets.Type.statusBars())) {
                v.removeCallbacks(bars);
                v.postDelayed(bars,50);
            }
            return v.onApplyWindowInsets(insets);
        });
        // Not by the focus: a finger on the picture gives that to the embedded view.
        decor.post(()->dev.idroid.panel.BarsAway.install(decor,()->session!=null && session.active
                && resumed && !isInMultiWindowMode() && !isFinishing()));
    }

    private final Runnable bars=this::hideBars;
    // The default behaviour and not the transient one: SystemUI draws that one's bars over iOS for
    // seconds. What a swipe over the edge asks of this window instead, BarsAway drops.
    private void hideBars() {
        if(Build.VERSION.SDK_INT<30 || isFinishing()) return;
        WindowInsetsController c=getWindow().getInsetsController();
        if(c==null) return;
        c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_DEFAULT);
        c.hide(WindowInsets.Type.systemBars());
    }
    @Override public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if(focused) hideBars();
    }

    private final class Session implements ServiceConnection {
        int width,height;
        final Surface surface;
        final Messenger reply=new Messenger(new Handler(Looper.getMainLooper(),this::answer));
        boolean bound,active,resizes;
        final Runnable timeout=()->{ if(session==this && !active) lost("等待连接超时"); };
        Messenger remote;
        Session(Surface s,int w,int h) { surface=s; width=w; height=h; }
        boolean answer(Message message) {
            if(session!=this) {
                if (message.obj instanceof SurfaceControlViewHost.SurfacePackage)
                    ((SurfaceControlViewHost.SurfacePackage)message.obj).release();
                return true;
            }
            if(message.what==4 && message.obj instanceof SurfaceControlViewHost.SurfacePackage) {
                screen.setChildSurfacePackage((SurfaceControlViewHost.SurfacePackage)message.obj);
                ui.removeCallbacks(timeout);
                active=true;
                resizes=message.arg1>=1;
                if(resizes) takeBack(this);
                state.setVisibility(View.GONE);
                ui.removeCallbacks(steady);
                ui.postDelayed(steady,STEADY_MS);
                android.util.Log.i("TianmenDesk","connected "+width+"x"+height);
            } else if(message.what==5) fail("显示会话未能启动");
            else if(message.what==9) {  // no new size in place: the whole way, as with an older host
                disconnect();
                connect();
            } else if(message.what==8) setRequestedOrientation(message.arg1==1
                    ? android.content.pm.ActivityInfo.SCREEN_ORIENTATION_PORTRAIT
                    : android.content.pm.ActivityInfo.SCREEN_ORIENTATION_USER);
            return true;
        }
        void send(Message message) {
            message.replyTo=reply;
            try { remote.send(message); }
            catch(RemoteException e) { if(session==this) lost("连接已断开"); }
        }
        @Override public void onServiceConnected(ComponentName name, IBinder binder) {
            if(session!=this || !surface.isValid()) return;
            remote=new Messenger(binder);
            IBinder token=screen.getHostToken();
            if (token==null) { fail("窗口尚未就绪"); return; }
            Message start=Message.obtain(null,6,width,height);
            start.getData().putBinder("window",token);
            send(start);
        }
        @Override public void onServiceDisconnected(ComponentName name) {
            if(session==this) lost("服务已退出");
        }
        @Override public void onBindingDied(ComponentName name) {
            if(session==this) lost("连接已失效");
        }
        @Override public void onNullBinding(ComponentName name) {
            if(session==this) fail("服务不可用");
        }
    }
    private void connect() {
        if(!resumed || failed || isFinishing()) return;
        SurfaceHolder holder=screen.getHolder();
        int w=holder.getSurfaceFrame().width(), h=holder.getSurfaceFrame().height();
        Surface surface=holder.getSurface();
        if(!surface.isValid() || w<320 || h<320) return;
        if(session!=null && session.width==w && session.height==h) return;
        if(session!=null && session.active && session.resizes) {
            session.width=w;
            session.height=h;
            session.send(Message.obtain(null,7,w,h));
            return;
        }
        disconnect();
        if(Build.VERSION.SDK_INT<34 || !Field.trusted(this)) {
            fail("需要已验证的配套 iDroid"); return;
        }
        Session next=new Session(surface,w,h);
        session=next;
        state.setVisibility(View.VISIBLE);
        try {
            // IMPORTANT puts the host in the group of what is in front while this window is:
            // the boost module tells by it that iOS is shown, and otherwise slows iOS down.
            next.bound=bindService(new Intent().setClassName(HOST,HOST+".TianmenBridge"),
                    next,BIND_AUTO_CREATE | BIND_IMPORTANT);
            if(next.bound) ui.postDelayed(next.timeout,16000);
            else fail("未找到配套服务");
        } catch(SecurityException e) { fail("签名或服务权限不匹配"); }
    }
    private void disconnect() {
        Session old=session;
        session=null;
        if(old==null) return;
        leaveBack();
        ui.removeCallbacks(old.timeout);
        ui.removeCallbacks(steady);
        if(old.remote!=null) old.send(Message.obtain(null,3));
        if(old.bound) unbindService(old);
    }
    // Android's back is iOS's while iOS shows. With an older host it leaves this page, as it did.
    private android.window.OnBackInvokedCallback taken;
    @android.annotation.TargetApi(34)
    private void takeBack(Session to) {
        if(Build.VERSION.SDK_INT<34) return;
        leaveBack();
        taken=new android.window.OnBackAnimationCallback() {
            private void tell(int step, android.window.BackEvent e) {
                Message m=Message.obtain(null,10,step,e==null?0:e.getSwipeEdge());
                // HyperOS tells its own gesture as a key, at 0, 0: then there is no finger to tell of.
                if(e!=null && (e.getTouchX()!=0 || e.getTouchY()!=0)) {
                    int[] at=new int[2];
                    screen.getLocationInWindow(at);
                    m.getData().putFloat("x",e.getTouchX()-at[0]);
                    m.getData().putFloat("y",e.getTouchY()-at[1]);
                }
                if(e!=null) m.getData().putFloat("progress",e.getProgress());
                if(session==to) to.send(m);
            }
            @Override public void onBackStarted(android.window.BackEvent e) { tell(0,e); }
            @Override public void onBackProgressed(android.window.BackEvent e) { tell(1,e); }
            @Override public void onBackCancelled() { tell(2,null); }
            @Override public void onBackInvoked() { tell(3,null); }
        };
        getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
                android.window.OnBackInvokedDispatcher.PRIORITY_DEFAULT,taken);
    }
    private void leaveBack() {
        if(taken==null) return;
        getOnBackInvokedDispatcher().unregisterOnBackInvokedCallback(taken);
        taken=null;
    }
    // The host's process ended or went silent. iOS runs on without it, so ask again, a few times.
    private void lost(String reason) {
        if(retries>=RETRIES) { fail(reason); return; }
        int wait=500<<retries++;
        android.util.Log.w("TianmenDesk",reason+", retry "+retries);
        disconnect();
        state.setText("天门正在重新连接 iOS…");
        state.setVisibility(View.VISIBLE);
        ui.removeCallbacks(reconnect);
        ui.postDelayed(reconnect,wait);
    }
    private void fail(String reason) {
        failed=true;
        disconnect();
        screen.setVisibility(View.GONE);
        state.setText(reason+"\n请返回天门重试");
        state.setVisibility(View.VISIBLE);
        android.util.Log.w("TianmenDesk",reason);
    }
    @Override protected void onResume() { super.onResume(); resumed=true; connect(); }
    @Override protected void onPause() { resumed=false; ui.removeCallbacks(reconnect); super.onPause(); }
    @Override protected void onStop() { disconnect(); super.onStop(); }
    @Override protected void onDestroy() { disconnect(); ui.removeCallbacksAndMessages(null); super.onDestroy(); }
    @Override public void surfaceCreated(SurfaceHolder h) { connect(); }
    @Override public void surfaceChanged(SurfaceHolder h,int fmt,int w,int height) {
        if(session==null && retries>0 && ui.hasCallbacks(reconnect)) return;  // about to ask again
        ui.removeCallbacks(reconnect);
        ui.postDelayed(reconnect,SETTLE_MS);
    }
    @Override public void surfaceDestroyed(SurfaceHolder h) { disconnect(); }
}
