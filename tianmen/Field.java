// SPDX-License-Identifier: GPL-3.0-or-later
package dev.tianmen.duo.lab;

import android.app.*;
import android.content.*;
import android.content.pm.PackageManager;
import android.graphics.*;
import android.graphics.drawable.*;
import android.os.*;
import android.view.*;
import android.widget.*;
import java.io.*;
import java.util.Locale;

public abstract class Field extends Activity {
    private static final String PANEL = "dev.idroid.panel";
    private static final String CERT = "de6b9aa2c43eb875d3d9a16031bdaa9a5dca43e3316d36a1e87bb9a1bca6c8e2";
    private static final String SAMPLE = "dev.tianmen.duo.lab.SAMPLE";
    private static final int WHITE = 0xfff0f6fe, SUB = 0xffadc0d3, MINT = 0xff80e4d1;
    private final Handler ui = new Handler(Looper.getMainLooper());
    private TextView metrics, state, recent, feedback;
    private Button launch, stop;
    private long seen;
    private File stopped;
    private boolean listening;
    private final BroadcastReceiver sampler = new BroadcastReceiver() {
        @Override public void onReceive(Context c, Intent i) {
            if (!SAMPLE.equals(i.getAction())) return;
            int frames = i.getIntExtra("frames",-1), drops = i.getIntExtra("drops",-1);
            int ms = i.getIntExtra("maxms",-1), secs = i.getIntExtra("secs",-1);
            if (frames < 0 || drops < 0 || ms < 0 || secs < 1 || secs > 3600) return;
            seen = SystemClock.elapsedRealtime();
            recent.setText("近 " + secs + " 秒  ·  " + frames + " 帧  /  丢 " + drops
                    + " 帧  /  最长 " + (ms == 0 ? "—" : ms + " ms"));
            update();
        }
    };
    private int dp(int n) { return Math.round(n * getResources().getDisplayMetrics().density); }
    private String version() {
        try { return getPackageManager().getPackageInfo(getPackageName(),0).versionName.toUpperCase(Locale.ROOT); }
        catch (PackageManager.NameNotFoundException e) { return ""; }
    }
    private TextView label(LinearLayout host, String text, int size, int color, int gap) {
        TextView t = new TextView(this);
        t.setText(text);
        t.setTextSize(size);
        t.setTextColor(color);
        t.setPadding(0,dp(gap),0,0);
        t.setLineSpacing(0,1.1f);
        host.addView(t);
        return t;
    }
    private Button action(LinearLayout host, String text, boolean primary, View.OnClickListener fn) {
        Button b = new Button(this);
        b.setAllCaps(false);
        b.setText(text);
        b.setTextSize(primary ? 18 : 15);
        b.setTextColor(primary ? 0xff092226 : WHITE);
        b.setPadding(dp(8),dp(9),dp(8),dp(9));
        GradientDrawable bg = new GradientDrawable();
        bg.setCornerRadius(dp(16));
        bg.setColor(primary ? MINT : 0xff192d40);
        b.setBackground(new RippleDrawable(android.content.res.ColorStateList.valueOf(0x33ffffff),bg,null));
        b.setOnClickListener(fn);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1,-2);
        lp.topMargin = dp(primary ? 22 : 10);
        b.setMinHeight(dp(primary ? 58 : 48));
        host.addView(b,lp);
        return b;
    }
    /** The engine's screen where it is in this app (scripts/build_tianmen_full.py), or null. */
    private static final Class<?> OWN = own();
    private static Class<?> own() {
        try { return Class.forName(PANEL+".MainActivity"); }
        catch (ClassNotFoundException e) { return null; }
    }
    private boolean trusted() { return trusted(this); }
    static boolean trusted(Context context) {
        byte[] digest = new byte[32];
        for (int k=0;k<32;k++) digest[k] = (byte)Integer.parseInt(CERT.substring(k*2,k*2+2),16);
        return context.getPackageManager().hasSigningCertificate(PANEL,digest,PackageManager.CERT_INPUT_SHA256);
    }
    private void enter() {
        if (!trusted()) { feedback.setText("未找到签名匹配的 iDroid，已停止。"); return; }
        try {
            Intent i = Intent.makeMainActivity(new ComponentName(PANEL,PANEL+".MainActivity"));
            i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_RESET_TASK_IF_NEEDED);
            startActivity(i);
        } catch (ActivityNotFoundException | SecurityException e) {
            feedback.setText("系统未允许切换，请从桌面打开 iDroid。");
        }
    }
    private void mark(String kind) {
        File log = new File(getNoBackupFilesDir(),"marks.csv");
        if (log.length() >= 65536) { feedback.setText("本地标记已满"); return; }
        long now = System.currentTimeMillis();
        try (FileOutputStream f = new FileOutputStream(log,true)) {
            String row = now/1000 + "," + SystemClock.elapsedRealtime() + "," + kind + "\n";
            f.write(row.getBytes(java.nio.charset.StandardCharsets.US_ASCII));
            String msg = android.text.format.DateFormat.format("HH:mm:ss",now) + "  已标记"
                    + ("lag".equals(kind) ? "卡顿" : "显示异常");
            getPreferences(0).edit().putString("last",msg).apply();
            feedback.setText(msg);
        } catch (IOException e) { feedback.setText("写入失败，请检查剩余空间"); }
    }
    @Override public void onCreate(Bundle saved) {
        super.onCreate(saved);
        stopped = new File(getNoBackupFilesDir(),"stop-field");
        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);
        scroll.setBackground(new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM,
                new int[]{0xff102536,0xff070e18}));
        scroll.setOnApplyWindowInsetsListener((v,in) -> {
            v.setPadding(in.getSystemWindowInsetLeft(),in.getSystemWindowInsetTop(),
                    in.getSystemWindowInsetRight(),in.getSystemWindowInsetBottom());
            return in;
        });
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        int x = Math.max(dp(22),(getResources().getDisplayMetrics().widthPixels-dp(460))/2);
        box.setPadding(x,dp(24),x,dp(24));
        scroll.addView(box);
        label(box,"T I A N M E N     /     "+version(),12,MINT,0);
        label(box,"天门",35,WHITE,6).setTypeface(Typeface.DEFAULT_BOLD);
        label(box,OWN!=null ? "独立运行   ·   自带引擎和数据" : "真实 iOS 会话   ·   沿用 iDroid 的系统和数据",14,SUB,4);
        launch = action(box,"天门进入 iOS",true,v -> startActivity(new Intent(this,OWN!=null ? OWN : Desk.class)));
        if (OWN==null) action(box,"打开原版 iDroid",false,v -> enter());
        metrics = label(box,"",18,WHITE,22);
        state = label(box,"",14,MINT,12);
        recent = label(box,"",13,SUB,6);
        label(box,"记录刚才的问题",17,WHITE,22);
        LinearLayout row = new LinearLayout(this);
        box.addView(row);
        Button lag = action(row,"卡顿",false,v -> mark("lag"));
        Button display = action(row,"显示异常",false,v -> mark("display"));
        for (Button b : new Button[]{lag,display}) {
            LinearLayout.LayoutParams lp = (LinearLayout.LayoutParams)b.getLayoutParams();
            lp.width = 0; lp.weight = 1;
            if (b == lag) lp.rightMargin = dp(10);
        }
        feedback = label(box,getPreferences(0).getString("last","仅在本机记录时间和类型"),13,SUB,8);
        stop = action(box,"结束本轮采集",false,v -> new AlertDialog.Builder(this)
                .setMessage("停止本轮外出采集？约 10 秒生效，已有记录保留。")
                .setNegativeButton("取消",null).setPositiveButton("停止",(d,w) -> {
                    try { stopped.createNewFile(); update(); }
                    catch (IOException e) { feedback.setText("停止请求未写入"); }
                }).show());
        action(box,"独立内核与四层显示",false,v -> startActivity(new Intent(this,Lab.class)));
        if (Panel.available)
            action(box,"Vulkan 四层显示实验",false,v ->
                    startActivity(new Intent(this,Lab.class).putExtra("vk",true)));
        if (Panel.available)
            action(box,"全屏四层实验 · 轻点重播，返回退出",false,v ->
                    startActivity(new Intent(this,Lab.class).putExtra("full",true)));
        setContentView(scroll);
    }
    private void update() {
        ui.removeCallbacks(tick);
        ActivityManager.MemoryInfo mem = new ActivityManager.MemoryInfo();
        getSystemService(ActivityManager.class).getMemoryInfo(mem);
        Intent b = registerReceiver(null,new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
        int t = b == null ? -999 : b.getIntExtra(BatteryManager.EXTRA_TEMPERATURE,-999);
        String temp = t == -999 ? "—" : String.format(Locale.ROOT,"%.1f°C",t/10.0);
        metrics.setText(String.format(Locale.ROOT,"电池 %s    可用内存 %.1f GiB",temp,mem.availMem/1073741824.0));
        boolean live = seen != 0 && SystemClock.elapsedRealtime()-seen < 27000;
        boolean off = stopped.exists();
        state.setText(off ? "已请求结束采集" : live ? "本机采集中" : "等待采样信号，未确认正在采集");
        recent.setVisibility(live && !off ? View.VISIBLE : View.GONE);
        stop.setVisibility(off ? View.GONE : View.VISIBLE);
        if (listening) ui.postDelayed(tick,4000);
    }
    private final Runnable tick = this::update;
    @Override protected void onStart() {
        super.onStart();
        IntentFilter f = new IntentFilter(SAMPLE);
        if (Build.VERSION.SDK_INT >= 33)
            registerReceiver(sampler,f,"android.permission.DUMP",null,Context.RECEIVER_EXPORTED);
        else registerReceiver(sampler,f,"android.permission.DUMP",null);
        listening = true;
        launch.setText(OWN!=null || trusted() ? "天门进入 iOS" : "检查 iDroid 安装");
        update();
    }
    @Override protected void onStop() {
        listening = false;
        ui.removeCallbacks(tick);
        unregisterReceiver(sampler);
        super.onStop();
    }
}
