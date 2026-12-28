<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# 手机端任务单（交给能直接操作手机的 AI）

v87 改的是翻页停稳前那一下卡顿。v86 还没有测过，所以这次一并测。

## 规矩

- 只做这里写的事。会改设置的步骤，动手前先得到用户同意。
- 不锁频、不写 `uclamp.min`、不改温控的现状（不要启动也不要停止 `mi_thermald`）、不 `drop_caches`、不卸载 iDroid、不清它的数据、不重启手机。
- 不登录苹果账号，不读取与任务无关的私人文件。

## A. 先换掉 iOS Focus 模块的脚本（先问用户）

v1.0 每秒跑一次 `dumpsys activity activities` 和 `dumpsys statusbar`，滑动时会和 iDroid 抢系统服务，也会污染测试。随本单附上的 `idroid-focus.sh`（v1.1）功能不变，改为等安卓的切换事件，平时不轮询。

1. 备份原脚本，覆盖到 `/data/adb/modules/idroid_ios_focus/idroid-focus.sh`，权限保持 755。先发 TERM 停旧守护，再用 84 的 heal 拉起。`module.prop` 的版本改成 v1.1。
2. 在 iOS、小米桌面、iDroid 设置页之间各切换 3 次，看 2 秒内能否切好。查 `focus.log`：不应反复出现 `logcat ended with`。
3. 若切换要等很久（说明 HyperOS 没有这几个事件名），用 `logcat -b events -d | grep wm_ | tail` 看实际名字，写进结果，然后换回 v1.0。

## B. 流畅度（最重要）

1. 覆盖安装 v87（用户已装好就跳过，核对版本）。进桌面后等 3 分钟，手机完全展开，不充电，原彩关闭。
2. 第 1、2 屏之间来回 60 秒：每次 `input swipe` 200 ms，**滑完停 1 秒**，让回弹走完。
3. 停 10 秒。最后一个桌面页与资源库之间用同样节奏滑 60 秒；开始后立刻用 root 运行同目录的 `probe_v68_wait.py`（Termux 的 python3，`su -mm -c`，设 `LD_LIBRARY_PATH=/data/data/com.termux/files/usr/lib`）。它等 8 秒后录 12 秒，不改设置。
4. 请用户自己用手指在第 1 屏到资源库之间随便滑 30 秒，记下起止时间。脚本滑动代替不了手感。
5. 每段每 10 秒记一次功耗和电池温度。交回 `idroid-wait.xz`、时间表、`ikernel.log`、`gpu-host.log`。
6. 从 `ikernel.log` 摘出含 `a thread that watches for work does it` 与 `late frames by touch` 的行，写进结果。

## C. 有没有改坏（截图）

1. 从第 1 屏滑到资源库再滑回，重复 10 次，看小组件和图标有没有空白、变黑、重影；每次停下后页面要正好对齐，不能歪。
2. 在“照片”里左右翻几张图、在天气里左右翻城市（同一套翻页代码），看能否停正。没有内容就跳过。
3. 资源库里打开一个分类再返回，用搜索框搜一个应用再取消，看图标是否完整。
4. `cmd device_state` 模拟合上再展开，两块屏各滑一遍。

## D. 状态

静止在第 2 屏、屏幕亮着 2 分钟，每 10 秒记一次功耗；再记 `ikernel` 各进程内存与可用内存。

## 交回

每项注明电池温度、有没有用散热背夹、温控状态、模块版本。电池到 42°C 就停。打成一个 zip，写清楚哪些没做、为什么。
