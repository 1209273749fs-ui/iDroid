# v106 测试任务单（给小鱼）

## 先读：四条硬规矩
1. **全部做完、验收脚本通过，才能写结论。** 中途只能汇报“做到第几步”，不能提前说“正常”“通过”“变流畅了”。
2. **没做就写“没测”，写明原因。** 没测不扣分；把没测写成正常，整份结果作废。
3. **不许推测、不许用以前版本的结果代替、不许编数字。** 每个数字都要能在你交的原始文件里找到。看不到画面就写“没测：看不到画面”，不要从日志反推“画面正常”。
4. **每做完一项，当场运行一次 `step.sh`。** 不能攒到最后一起补，时间由手机自动写，验收会查间隔。

命令报错时：原样记下报错，写“没测”，继续下一步。**不要自己改步骤、改次数、缩短时间。**

不许做：清数据、卸载、重启手机、退出账号、登录、购买、改默认桌面和导航方式、停 `heatguard`、锁频、关温控。不记应用名、账号、消息内容；不要带照片或个人信息的截图。折叠和内外屏切换这次不测，**不要请用户动手**。

## 准备
下文 `D` 是结果目录。五个脚本（`step.sh`、`check_v106.sh`、`sample_mem.sh`、`record_opens.sh`、`account_state.sh` 都在压缩包里）和 `D` 放在一起，除 `account_state.sh` 外都用 root 运行。
```
D=/data/local/tmp/v106_test; mkdir -p $D
F=/data/data/dev.idroid.panel/files/duo
```
记一项的写法（说明要写**你做了什么、看到什么**，不能只写“正常”）：
```
sh step.sh $D C01 正常 "照片打开三张不同的大图并放大，没有色块和残影"
```

## 第一部分：按顺序做（S01–S11）

**S01 装好并确认版本**
直接覆盖安装 v106，不要点更新提示。打开 iDroid，第一次会预热显卡程序，等它自己做完进桌面。然后：
```
V=$(dumpsys package dev.idroid.panel | grep -m1 -o 'versionCode=[0-9]*' | cut -d= -f2)
{ echo "boot=$(head -1 $F/ikernel.boot)"; echo "package=$V"; ls -l --full-time $F/ikernel.log $F/gpu-host.log $F/ikernel.boot; } > $D/version.txt; cat $D/version.txt; ls $F/gpu-host.args
```
两个数字必须一样，三个文件的时间必须是刚才。`gpu-host.args` 应该不存在；存在就告诉用户。
**黑屏或对不上就停下**，把 `version.txt`、`logcat -b all -d -t 5000`、`ps -A -o PID,PPID,ETIME,NAME`、两份日志发回。

**S02 模块**：`grep "已启动 v1.7" /data/local/tmp/idroid-boost.log`。没有这一行才运行一次 `sh start-without-install.sh`。然后 `cp /data/local/tmp/idroid-boost.log $D/`。

**S03 预热后冷启动**
内屏展开，散热背夹和充电与以前一样。等 5 分钟；照片、App Store 各开两次；桌面左右滑 10 次；`am force-stop dev.idroid.panel`；再打开，桌面出现后等 60 秒。然后：
```
sh sample_mem.sh $D/gpumem.tsv &     # 记下进程号，S07 之后才停
date "+%m-%d %H:%M:%S.000" > $D/start_time.txt
```
接着在 2、3 屏之间来回滑 20 秒，把起止毫秒写进 `timestamps_swipe.txt`，一行：`before 开始 结束`。

**S04 开关应用 12 次（最重要）**
照片、App Store 交替，**各 6 次，共 12 次**：记毫秒 → 点图标 → 停 4 秒 → 回桌面并记毫秒 → 停 5 秒。
`timestamps.txt` 每行：`第几次 Photos或AppStore 点开毫秒 回桌面毫秒`。毫秒用同一个时钟（`CLOCK_MONOTONIC`），不能手写。

**S05 开关之后马上滑**
S04 最后一次回桌面后**立刻**在 2、3 屏之间滑 20 秒，写 `after 开始 结束`。说明里写和 S03 那次比：差不多、更卡、还是看不出来。

**S06 更多应用和滑动**
1. 另外打开 6 个应用，各停 4 秒再回桌面：`timestamps_more.txt` 每行 `第几个 点开毫秒 回桌面毫秒`，不记应用名。
2. 2、3 屏来回滑 30 秒：`swipe23 开始 结束`。3、4 屏来回滑 30 秒：`swipe34 开始 结束`。
3. 照片图库里连续上下滑 20 秒：`photos 开始 结束`。看缩略图是不是明显出来得慢。

**S07 放着不动**
回桌面，60 秒不碰。期间运行 `top -b -n 3 -d 10 > $D/top_idle.txt`。做完停掉 S03 启动的采样进程（只停你自己启动的那个）。

**S08 导出日志**
```
cp $F/ikernel.log $F/gpu-host.log $D/
logcat -b all -d -T "$(cat $D/start_time.txt)" | grep -E "lowmemorykiller|lmkd|am_kill|am_low_memory" > $D/kills.txt
for k in "Still unable to open account" "does not come to rest" "GPU's host at" "no thread for a request" "no thread to see to held work" "error in bird"; do echo "$(grep -ac "$k" $D/ikernel.log) $k"; done > $D/counts.txt; cat $D/counts.txt
```

**S09 录“卡在哪”**（必须在 S08 之后，录制会拖慢手机）
`sh record_opens.sh $D/rec106`。它提示两段，每段 20 秒，**两段期间都要一直交替打开、关闭照片和 App Store**。录不到就保留报错，写“没测”。

**S10 核心分配**（录制刚结束时做，只读）
```
for p in $(pgrep -f dev.idroid.panel); do echo "$p $(cat /proc/$p/comm) $(grep Cpus_allowed_list /proc/$p/status)"; done > $D/cpus.txt
for n in SpringBoard backboardd Photos AppStore; do for p in $(pgrep -x $n); do for t in /proc/$p/task/*; do echo "$n $(awk '/Cpus_allowed_list/{print $2}' $t/status) $(cut -d')' -f2 $t/stat | cut -d' ' -f18,40)"; done; done; done | sort | uniq -c > $D/threads.txt
for n in kswapd0 kcompactd0 zram_copy_worker; do for p in $(pgrep -x $n); do echo "$n $(grep Cpus_allowed_list /proc/$p/status)"; done; done > $D/reclaim.txt
```

**S11 账号插件状态**（录制后做，全程只读）
用户的现象：App Store 点“获取”，输完密码输入框抖一下；“设置”里反复要密码并显示“验证失败”；音乐一直转圈。密码是对的。**不要替用户输密码、不要问密码、不要登录或退出任何账号。**
1. 用普通终端（不加 su）：`sh account_state.sh > account.txt`，再复制到 `$D/account.txt`。它只输出状态，不含账号。
2. 插件版本（root）：
```
R=/data/data/dev.idroid.panel/files; find $R -path '*dpkg/status' -type f 2>/dev/null | while read s; do awk '/^Package:/{p=$2} /^Version:/{print p, $2}' "$s"; done | grep -iE "auth|ellekit|injector|roothide" > $D/plugin.txt; cat $D/plugin.txt
```
3. 你以前为苹果账号装过、改过什么（插件名、版本、来源、改了哪些文件或设置），写进 `$D/account_history.md`。**只写你确实做过的；不记得就写“不记得”。** 不写账号、密码、序列号等任何编号。

## 第二部分：逐项检查功能（C01–C20）
每项真的操作一遍，做完立刻记一次。

| 编号 | 做什么 | 看什么 |
|---|---|---|
| C01 | 照片里打开 3 张大图并放大 | 花屏、串图、色块、残影 |
| C02 | App Store 首页上下滑 5 次 | 图片错位、串图；内容是否一直转圈 |
| C03 | 带小组件的桌面页停 10 秒 | 空白、错位、内容不更新 |
| C04 | 下拉控制中心，开合 3 次 | 液态玻璃和模糊是否正常 |
| C05 | 看原彩开关 | 是不是还是灰的；能点就开关一次 |
| C06 | 开关应用 3 次，盯着动画里的缩略图 | 变形、偏色、多一条边 |
| C07 | 后置相机预览 10 秒并拍一张 | 黑屏、方向错、卡死 |
| C08 | 切前置预览 10 秒并拍一张 | 同上 |
| C09 | 播放一段有声音的内容 | 喇叭有没有声音；听不到就写“没测：无法听声音” |
| C10 | 打开一个网页 | 能不能加载完 |
| C11 | 地图里看当前位置 | 有没有定位；不要记录位置 |
| C12 | iOS 里复制一段测试文字“测试106”再粘贴 | 内容是否一致 |
| C13 | 拉下通知中心 | 能不能打开；有没有新通知到达 |
| C14 | 文件 App 新建文件夹“测试106”，改名，删除 | 三步是否都成功 |
| C15 | 文件 App 看 iCloud 云盘那一栏 | 能打开还是报错（只记报错文字） |
| C16 | 点“返回安卓”再进 iOS，做 2 次 | 闪白、绕回 iOS、导航方式变化 |
| C17 | 连续快速开关 5 个应用 | 有没有哪个卡死超过 10 秒、一直转圈、闪退 |
| C18 | 桌面放 60 秒后再滑 | 醒来第一下是否卡；手机是否明显发热 |
| C19 | 用 Safari 或照片播放一段 H.264（普通 MP4）视频，至少 30 秒 | 画面有没有变绿、花掉、卡住 |
| C20 | 离 iDroid 启动满 6 分钟后，打开 App Store，点进任意一个免费应用的介绍页（**不要点获取**），再回首页刷新一次；然后运行下面的命令 | 页面能否打开、是否一直转圈；说明里写命令输出的两个数字 |

C20 的命令（查后台服务退出后还能不能被叫醒，这版重点修的就是它）：
```
cp $F/ikernel.log $D/ikernel2.log; { echo "exit=$(grep -ac 'idle-exit after' $D/ikernel2.log)"; echo "again=$(grep -ac 'runs again after its idle-exit' $D/ikernel2.log)"; } > $D/services.txt; cat $D/services.txt
```

## 出问题时
先导出日志再处理。每次对照只改一样，做完**还原**，两次结果都写。改 `$F/ikernel.args` 前先备份，只加一行，原有内容不动，改完重启 iDroid（不是重启手机）。

| 现象 | 加哪一行 |
|---|---|
| 应用卡死超过 10 秒、内容一直转圈 | `--no-sched-pick` |
| 照片缩略图明显变慢 | `--no-motion-cap` |
| 打开应用反而更慢 | `--no-ui-prime` |
| 花屏 | 不改这个文件，在显卡服务的环境里设 `IDROID_IMAGE_SLABS=0` |

闪退不断、可用内存低于 1 GB：停下，覆盖装回 v102，告诉用户。

## 交结果
1. 运行 `sh check_v106.sh $D`。
2. 显示“不合格”：**补做那一步**，再检查。不许为了通过而改时间、改次数或造文件；补不了就记“没测”并说明，照样把 `check.txt` 交上来。
3. 按下面格式写 `结论.md`，然后把整个 `$D` 目录打包发回。
```
验收：抄 check.txt 最后一行
版本：boot=？ package=？
没测的项：编号和原因（没有就写“无”）
异常的项：编号、现象、出现几次
最低可用内存：抄 check.txt 的“信息”那行
对照实验：做了哪个、两次各是什么结果（没做就写“没做”）
我亲眼看到的：……
我的推测：……（必须和上面分开）
```
有任何一项没测，就不能写“全部通过”。
