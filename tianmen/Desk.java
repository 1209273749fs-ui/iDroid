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
    private boolean resumed, failed;
    private Session session;

    @Override protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        // Only the DUMP-protected test alias permits a coarse home-grid check.
        if (!getPackageName().concat(".DeskTrial").equals(getComponentName().getClassName()))
            getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
        getWindow().setFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN,
                WindowManager.LayoutParams.FLAG_FULLSCREEN);
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
        WindowManager.LayoutParams attrs=getWindow().getAttributes();
        attrs.layoutInDisplayCutoutMode=WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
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
    }

    private final class Session implements ServiceConnection {
        final int width,height;
        final Surface surface;
        final Messenger reply=new Messenger(new Handler(Looper.getMainLooper(),this::answer));
        boolean bound,active;
        final Runnable timeout=()->{ if(session==this && !active) fail("等待连接超时"); };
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
                state.setVisibility(View.GONE);
                android.util.Log.i("TianmenDesk","connected "+width+"x"+height);
            } else if(message.what==5) fail("显示会话未能启动");
            return true;
        }
        void send(Message message) {
            message.replyTo=reply;
            try { remote.send(message); }
            catch(RemoteException e) { if(session==this) fail("连接已断开"); }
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
            if(session==this) fail("服务已退出");
        }
        @Override public void onBindingDied(ComponentName name) {
            if(session==this) fail("请重新进入");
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
        ui.removeCallbacks(old.timeout);
        if(old.remote!=null) old.send(Message.obtain(null,3));
        if(old.bound) unbindService(old);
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
    @Override protected void onPause() { resumed=false; super.onPause(); }
    @Override protected void onStop() { disconnect(); super.onStop(); }
    @Override protected void onDestroy() { disconnect(); super.onDestroy(); }
    @Override public void surfaceCreated(SurfaceHolder h) { connect(); }
    @Override public void surfaceChanged(SurfaceHolder h,int fmt,int w,int height) { connect(); }
    @Override public void surfaceDestroyed(SurfaceHolder h) { disconnect(); }
}
