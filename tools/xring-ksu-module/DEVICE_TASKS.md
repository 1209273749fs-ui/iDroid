<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# 手机端任务单（交给能直接操作手机的 AI）

版本：v81（`a2f95065`）。目的：找出谁压低了处理器上限，并量出放开后滑动是否更顺。

## 规矩

- 只做这里写的事。任务 1、2 不改系统设置；**任务 3、4 会改设置，动手前先得到用户同意**，做完必须还原并回读确认。
- 不锁频、不写 `uclamp.min`、不停温控、不 `drop_caches`、不卸载 iDroid、不清它的数据、不重启手机。
- 不要加开机自动打开 iDroid 的脚本：重启后先进小米桌面是用户要的设计，不是缺陷。
- 不登录苹果账号，不读取与任务无关的私人文件。

## 任务 1：谁在写上限（只读）

1. iDroid 在前台时，用 root 跑同目录的 `probe_caps.sh`，得到 `idroid-caps.txt`。
2. 收集原文：`/data/adb/service.d/` 里编号 84、85、91、92、93 的脚本，以及 `/data/local/tmp/xring_powermod/orig.freqs`。
3. 每秒读一次 policy0、4、8 的 `scaling_max_freq`，连读 130 秒，记下变化的时刻和数值。

要回答：policy4 的 2544000、policy0 的 2745000 左右，是脚本写的、`orig.freqs` 存下来又写回的，还是小米系统写的。

## 任务 2：v81 基线（只读，加模拟滑动）

1. 手机完全展开，不充电，不用散热背夹，关掉 iOS 的原彩。打开 iDroid，进桌面后等 2 分钟。
2. 截图确认停在第 3 屏。从左到右：1 小组件、2 和 3 应用、4 资源库。
3. 用 `input swipe` 在第 3、4 屏之间来回滑 90 秒。每次约 200 ms，间隔约 500 ms，走屏幕中部，避开左右边缘。每 10 秒截图一次，确认没有滑错页。
4. 滑动期间每 2 秒记录：`battery/current_now`、`voltage_now`、电池温度，以及三个 policy 的 `scaling_cur_freq` 和 `scaling_max_freq`。
5. 滑完立刻复制 `/data/data/dev.idroid.panel/files/duo/` 下的 `ikernel.log`、`ikernel.previous.log`、`gpu-host.log`。

`input swipe` 不经过 `/dev/input`，所以不会触发 `dshboost`。这正好排除它的影响，但功耗会低于真人滑动，报告里请注明。

## 任务 3：放开上限的对照（要用户同意）

前提：`getprop init.svc.mi_thermald` 是 `running`。不是就先征得用户同意，用 `setprop ctl.start mi_thermald` 恢复；恢复不了就跳过本任务。

1. 记下三个 policy 的 `scaling_max_freq`。
2. 各写成自己的 `cpuinfo_max_freq`，不动 `scaling_min_freq`。1、10、70 秒后回读：被改回去的，记下时刻和数值。
3. 若能保持，重复任务 2 的滑动 90 秒；还原后再滑 90 秒。顺序是“原样、放开、原样”，每段之间休息 2 分钟。若 `91` 脚本每分钟改回，只补写上限，不要停掉脚本。
4. 电池到 42°C 立即停止并还原。
5. 结束后写回第 1 步的值并回读。

## 任务 4：默认桌面（要用户同意）

用 iDroid 自己的开关（设置 → 导航与操作 → 把 iOS 设为手机桌面），在系统页面选 iDroid。逐项记录成功或失败：

1. iOS 桌面上出现“返回安卓”图标，点它回到小米桌面。
2. 之后在小米里按主页键，仍留在小米；再打开 iDroid，切到别的应用，2 秒后按主页键，回到 iOS。
3. 在 iOS 画面上做小米的回桌面手势，回到小米桌面。
4. 最近任务、全面屏手势、合上再展开、锁屏再解锁是否正常。
5. v81 里不要从最近任务划掉 iDroid，那会重启 iOS，下一版已修。

做完问用户要不要保留；不保留就关掉开关，确认默认桌面回到 `com.miui.home`。

## 交回

打成一个 zip：`idroid-caps.txt`、任务 1 的脚本原文和上限变化记录、每段滑动的三份日志与 2 秒采样表（注明起止时间）、任务 4 的结果。写清楚哪些没做、为什么。
