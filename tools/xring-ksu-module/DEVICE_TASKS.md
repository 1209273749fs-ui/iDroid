<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# 手机端任务单（交给能直接操作手机的 AI）

上一份任务的结果已收到，处理器上限已查清，**不用再测放开上限**。这一份分两部分，互不依赖。

## 规矩

- 只做这里写的事。会改设置的步骤，动手前先得到用户同意。
- 不锁频、不写 `uclamp.min`、不停温控、不 `drop_caches`、不卸载 iDroid、不清它的数据、不重启手机。
- 不要加开机自动打开 iDroid 的脚本。不登录苹果账号，不读取与任务无关的私人文件。

## A. 录下桌面在算什么（装 v83 后做，只读）

1. 手机完全展开，不充电，不用散热背夹，原彩关闭。打开 iDroid，进桌面后等 2 分钟，停在第 3 屏。
2. 先开始自动滑动：`input swipe` 在第 3、4 屏之间来回，每次 200 ms，走屏幕中部，连续 60 秒。
3. 滑动开始后立刻用 root 运行同目录的 `probe_v68_wait.py`（用 Termux 的 python3，`su -mm -c`，并设 `LD_LIBRARY_PATH=/data/data/com.termux/files/usr/lib`）。它先等 8 秒，再用系统自带的 `simpleperf` 录 12 秒，不改设置。
4. 确认录制的 12 秒内一直在滑。交回“下载”里的 `idroid-wait.xz`，以及同一次运行的 `ikernel.log` 和 `gpu-host.log`。

## B. 默认桌面复测（v83，要用户同意）

v82 起改了做法：退回小米时停用 `HomeActivity`，进入 iOS 时再启用，并通过 Shizuku 要回默认桌面。每一步都记录 `cmd role get-role-holders android.app.role.HOME` 和最上层界面。

1. 打开“把 iOS 设为手机桌面”，在系统页面选 iDroid，回到 iOS。
2. 点“返回安卓”图标：应停在小米桌面，默认桌面变回 `com.miui.home`，没有循环。
3. 在小米里按主页键 3 次：应一直留在小米。
4. 打开 iDroid，等 5 秒：默认桌面应自动变回 `dev.idroid.panel`。没有的话，记下 logcat 里 `Android's Home key:` 和 `privileged command failed` 两类行，再手动运行 `cmd role add-role-holder --user 0 android.app.role.HOME dev.idroid.panel`，记下输出和结果。
5. 切到安卓设置，等 3 秒按主页键：应回到 iOS。
6. 在 iOS 上按安卓主页键：应停在小米桌面，没有循环。
7. 重复第 4 到 6 步 5 次，确认 iOS 没有重启（`ikernel` 的进程号不变）。
8. 从最近任务划掉 iDroid（此时默认桌面是 iDroid）：iOS 不应重启。

做完问用户要不要保留。不保留就关掉开关，确认默认桌面是 `com.miui.home`。

## C. 合并上游后的复查（v83，只读）

1. 覆盖安装 v83，不卸载。第一次打开会重新准备显卡程序，等进桌面后再等 3 分钟。
2. 看相机、声音、网络、定位、剪贴板互传各能不能用，黑屏、花屏、偏色都截图。
3. 打开原彩等 10 秒，看颜色变不变；开着原彩滑 30 秒，同时运行同目录的 `probe_v68_frames.py`；再关掉。
4. 合上再展开一次，看两块屏是否正常切换。

## D. 状态复查（只读）

报告 `getprop init.svc.mi_thermald`，以及三个 policy 的 `scaling_min_freq`、`scaling_max_freq`，注明 iDroid 是否在前台。上次结束时 policy0、policy4 的最低频率比任务前高，看是否已经恢复。

## E. 恢复小米温控（最后做，必须用户明确同意）

备份 powermod 的 `service.sh`，去掉停止 `mi_thermald` 的那一行，启动 `mi_thermald` 并确认在运行。此后每次测试都注明温控状态和电池温度。

## 交回

打成一个 zip，写清楚哪些没做、为什么。
