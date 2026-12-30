# v105 测试任务单（给小鱼，只测一组）

直接覆盖安装 v105（链接见用户消息）。不要清数据、重启手机、退出账号；弹出更新提示点“稍后”。
第一次启动仍要预热显卡程序，请等它做完，不要中途强停。
`/data/user/0/dev.idroid.panel/files/duo/gpu-host.args` 应不存在；若存在，先告诉用户。

**先确认跑的真是 v105**：装好后打开 iDroid，等桌面出现，记下
`ls -l --full-time /data/data/dev.idroid.panel/files/duo/{ikernel.log,gpu-host.log,ikernel.boot}`，再 `cat` 一下 `ikernel.boot`。
三个文件的时间都应是刚才，`ikernel.boot` 第一行应等于 `dumpsys package dev.idroid.panel | grep versionCode` 里的数字。
**如果还是黑屏或对不上**：不要继续，也不要卸载、清数据、重启。把这几样发回：上面两条的输出、
`logcat -b all -d -t 5000 > black.txt`（当场抓，别等）、`ps -A -o PID,PPID,ETIME,NAME,ARGS | grep -E "ikernel|gpuhost|dev.idroid" > ps.txt`、`/data/local/tmp/idroid-boost.log`、`ikernel.log`、`gpu-host.log`。

0. **模块仍用 v1.7**，不用重装；`/data/local/tmp/idroid-boost.log` 没有“已启动 v1.7”才运行一次 `sh start-without-install.sh`。
   你自己的后台脚本**不用停**（尤其不要停 `heatguard` 这类散热保护），条件和 v98 保持一致。
1. 内屏展开，散热背夹、充电、其余条件与 v98 测试时一样。第一次启动后等 5 分钟，照片和 App Store 各开两次，左右滑 10 次（预热），再 `am force-stop dev.idroid.panel`。
2. 冷启动，桌面出现后等 60 秒，小幅左右滑 3 次；root 运行 `sh sample_mem.sh <目录>/gpumem.tsv &` 并记 PID。同时记下安卓时间 `date "+%m-%d %H:%M:%S.000"`。
3. 照片 → App Store 交替共 12 次：记 `tap_ms` → 点图标 → 停 4 秒 → 回桌面并记 `home_ms` → 停 5 秒（与 v98 完全相同）。
4. 再依次打开 6 个用户平时常用的应用，各停 4 秒、回桌面，另存 `timestamps_more.txt`。只记第几个，不要记应用名，不要读应用内容。
5. 在 2、3 屏和 3、4 屏之间各来回滑 30 秒，记开始和结束时间。
6. **放着不动 60 秒**（看备用显存会不会归还），停掉自己启动的采样进程，导出 `gpu-host.log`、`ikernel.log`。再用 root 运行 `logcat -b all -d -T "<起点时间>" | grep -E "lowmemorykiller|lmkd|am_kill|am_low_memory" > kills.txt`。
   **开关应用后的滑动这次要单独看**：第 3 步做完后马上在 2、3 屏之间来回滑 20 秒，单独记时间，写“比刚开机时差不多/更卡”。
7. **日志导出后**再录一次“卡在哪”（会拖慢手机，所以不能和前面混在一起）：root 运行 `sh record_opens.sh <目录>/rec105`，它会提示两段，每段 20 秒（第二段这次录整机），期间一直交替打开、关闭照片和 App Store。只读，不改设置。录不到就把报错发回，不用重试。
   录制时另开一个窗口，用 root 记一次每个 iDroid 进程能用哪些核心：
   `for p in $(pgrep -f dev.idroid.panel); do echo "$p $(cat /proc/$p/comm) $(grep Cpus_allowed_list /proc/$p/status)"; done > cpus.txt`
   再看一次最快两颗核心有没有真的空给画面（只读）：
   `for n in SpringBoard backboardd Photos AppStore; do for p in $(pgrep -x $n); do for t in /proc/$p/task/*; do echo "$n $(awk '/Cpus_allowed_list/{print $2}' $t/status) $(cut -d')' -f2 $t/stat | cut -d' ' -f18)"; done; done; done | sort | uniq -c > threads.txt`
   `for n in kswapd0 kcompactd0 zram_copy_worker; do for p in $(pgrep -x $n); do echo "$n $(grep Cpus_allowed_list /proc/$p/status)"; done; done > reclaim.txt`
8. 逐项看有没有坏掉。**喇叭、剪贴板、通知、文件 App 上轮正常，快速看一眼即可；原彩开关是灰的，记一下还灰不灰：喇叭声音、剪贴板、通知、原彩、文件 App、开关应用时的缩略图**。折叠、内外屏切换要用户动手，**这次不测，也不要请用户配合**：
   - 画面：照片、App Store、小组件、液态玻璃、原彩开关，有没有**花屏、串图、错位、残影、闪退**。画面内存这次是切开共用的，这一项最重要。
   - 相机前后摄预览、拍照；喇叭声音；Wi-Fi 上网；定位；剪贴板。
   - “返回安卓”点 2 次，再进 iOS。
   - 后台服务这次往后让了：App Store 首页能否正常加载、是否仍是登录状态、消息通知是否照常到达、有没有比以前明显变慢。只看状态，不要登录、购买，也不要记录账号信息。
   - 打开和关闭应用的动画里，应用画面的缩略图有没有变形、偏色或多出一条边（这版换了缩放方法）。
   - 文件 App 里新建一个文件夹、改名、删除，能否正常；iCloud 云盘那一栏有没有报错。
   - **iCloud 云盘这版第一次可能真的能用**：桌面静置时后台应该安静。静置 60 秒里用 `top -b -n 3 -d 10 | grep -E "fileprovid|bird|spaceattr"` 看它们占多少处理器，写进结论。
   - 在 `ikernel.log` 里数：`grep -ac "Still unable to open account"`、`grep -ac "does not come to rest"`、`grep -ac "GPU's host at"`、`grep -ac "no thread for a request"`，并附上 `grep -a "error in bird"` 的行（只有错误编号，不含内容）。
9. 发回 `gpu-host.log`、`ikernel.log`、`gpumem.tsv`、`kills.txt`、时间戳、`rec105` 整个目录、`cpus.txt`、`threads.txt`、`reclaim.txt` 和第 8 步结论（不要带照片的截图）。

出问题（花屏、闪退、`MemAvailable` 低于 1 GB）：先导出日志，再覆盖装回 v102。
只有花屏时，先试一次对照：在 `gpu-host` 的环境里设 `IDROID_IMAGE_SLABS=0` 重启 iDroid，看是否消失，把结论告诉用户。
**照片里的缩略图**：第 3 步后在照片图库里连续上下滑 20 秒，看缩略图是不是明显出来得慢。若是，在下面说的同一个文件里加 `--no-motion-cap` 对比一次，然后还原。
**这版的重点风险是线程优先级**：如果照片、App Store 内容一直转圈出不来、某个应用卡死超过 10 秒，在同一个文件里改加 `--no-sched-pick`（关掉新的排队规则）对比一次，然后还原，把两次结论都写下。
如果打开应用反而变慢（不是掉帧，是内容出来得晚）：在 `/data/data/dev.idroid.panel/files/duo/ikernel.args` 加一行 `--no-ui-prime`（文件原有内容不要动，做之前先备份），重启 iDroid 再开两次应用对比，然后还原。
