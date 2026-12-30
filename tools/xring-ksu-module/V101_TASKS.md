# v101 测试任务单（给小鱼，只测一组）

直接覆盖安装 v101（跳过 v99、v100，链接见用户消息）。不要清数据、重启手机、退出账号；弹出更新提示点“稍后”。
第一次启动仍要预热显卡程序，请等它做完，不要中途强停。
`/data/user/0/dev.idroid.panel/files/duo/gpu-host.args` 应不存在；若存在，先告诉用户。

**先确认跑的真是 v101**（v100 那次黑屏，是因为背后其实还是旧的 v98）：装好后打开 iDroid，等桌面出现，记下
`ls -l --full-time /data/data/dev.idroid.panel/files/duo/{ikernel.log,gpu-host.log,ikernel.boot}`，再 `cat` 一下 `ikernel.boot`。
三个文件的时间都应是刚才，`ikernel.boot` 第一行应等于 `dumpsys package dev.idroid.panel | grep versionCode` 里的数字。
**如果还是黑屏或对不上**：不要继续，也不要卸载、清数据、重启。把这几样发回：上面两条的输出、
`logcat -b all -d -t 5000 > black.txt`（当场抓，别等）、`ps -A -o PID,PPID,ETIME,NAME,ARGS | grep -E "ikernel|gpuhost|dev.idroid" > ps.txt`、`/data/local/tmp/idroid-boost.log`、`ikernel.log`、`gpu-host.log`。

0. 模块 v1.6 已经在跑就不用再换；没有的话：解压 v1.6，用 root 运行 `sh start-without-install.sh`，看到“已启动 v1.6”。
   你自己的后台脚本**不用停**（尤其不要停 `heatguard` 这类散热保护），条件和 v98 保持一致。
1. 内屏展开，散热背夹、充电、其余条件与 v98 测试时一样。第一次启动后等 5 分钟，照片和 App Store 各开两次，左右滑 10 次（预热），再 `am force-stop dev.idroid.panel`。
2. 冷启动，桌面出现后等 60 秒，小幅左右滑 3 次；root 运行 `sh sample_mem.sh <目录>/gpumem.tsv &` 并记 PID。同时记下安卓时间 `date "+%m-%d %H:%M:%S.000"`。
3. 照片 → App Store 交替共 12 次：记 `tap_ms` → 点图标 → 停 4 秒 → 回桌面并记 `home_ms` → 停 5 秒（与 v98 完全相同）。
4. 再依次打开 6 个用户平时常用的应用，各停 4 秒、回桌面，另存 `timestamps_more.txt`。只记第几个，不要记应用名，不要读应用内容。
5. 在 2、3 屏和 3、4 屏之间各来回滑 30 秒，记开始和结束时间。
6. **放着不动 60 秒**（看备用显存会不会归还），停掉自己启动的采样进程，导出 `gpu-host.log`、`ikernel.log`。再用 root 运行 `logcat -b all -d -T "<起点时间>" | grep -E "lowmemorykiller|lmkd|am_kill|am_low_memory" > kills.txt`。
7. **日志导出后**再录一次“卡在哪”（会拖慢手机，所以不能和前面混在一起）：root 运行 `sh record_opens.sh <目录>/rec101`，它会提示两段，每段 20 秒（第二段这次录整机），期间一直交替打开、关闭照片和 App Store。只读，不改设置。录不到就把报错发回，不用重试。
   录制时另开一个窗口，用 root 记一次每个 iDroid 进程能用哪些核心：
   `for p in $(pgrep -f dev.idroid.panel); do echo "$p $(cat /proc/$p/comm) $(grep Cpus_allowed_list /proc/$p/status)"; done > cpus.txt`
   再运行一次（只读系统文件的目录，给出热点属于哪个系统库，不含内容）：
   `python3 name_addresses.py /data/data/dev.idroid.panel/files/duo/root/private/preboot/Cryptexes/OS/System/Library/Caches/com.apple.dyld > names.txt`
8. 逐项看有没有坏掉。**v98 那次没测的几项请补上：前后摄切换、声音、剪贴板、通知、原彩、返回安卓**。折叠、内外屏切换要用户动手，**这次不测，也不要请用户配合**：
   - 画面：照片、App Store、小组件、液态玻璃、原彩开关，有没有**花屏、串图、错位、残影、闪退**。画面内存这次是切开共用的，这一项最重要。
   - 相机前后摄预览、拍照；喇叭声音；Wi-Fi 上网；定位；剪贴板。
   - “返回安卓”点 2 次，再进 iOS。
   - 后台服务这次往后让了：App Store 首页能否正常加载、是否仍是登录状态、消息通知是否照常到达、有没有比以前明显变慢。只看状态，不要登录、购买，也不要记录账号信息。
   - 打开和关闭应用的动画里，应用画面的缩略图有没有变形、偏色或多出一条边（这版换了缩放方法）。
   - 顺便搜 `gpu-host.log` 里有没有 `zero-hole deferral on`，有没有都写进结论。
   - 文件 App 里新建一个文件夹、改名、删除，能否正常；iCloud 云盘那一栏有没有报错。
   - 在 `ikernel.log` 里数一下：`grep -ac "Still unable to open account"`、`grep -ac "answers ENODEV"`、`grep -ac "GPU's host at"`，三个数写进结论。
9. 发回 `gpu-host.log`、`ikernel.log`、`gpumem.tsv`、`kills.txt`、时间戳、`rec101` 整个目录、`names.txt`、`cpus.txt` 和第 8 步结论（不要带照片的截图）。

出问题（花屏、闪退、`MemAvailable` 低于 1 GB）：先导出日志，再覆盖装回 v98。
只有花屏时，先试一次对照：在 `gpu-host` 的环境里设 `IDROID_IMAGE_SLABS=0` 重启 iDroid，看是否消失，把结论告诉用户。
