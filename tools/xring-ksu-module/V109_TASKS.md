# v109 测试任务单（给小鱼）

上次 v107 做得完整，数据直接帮我们找到了问题。**这次改了显卡画整屏的方式（v108 没有发布，内容都在 v109 里）**，重点看开关应用的动画有没有变顺、画面有没有画错，大约 25 分钟。

## 硬规矩
1. **全部做完、`check_v109.sh` 通过，才能写结论。** 中途只能说“做到第几步”。
2. **没做就写“没测”和原因**，不扣分；把没测写成正常，整份作废。
3. **不许推测、不许用旧版本结果代替、不许编数字。**
4. 每做完一项**当场**运行 `step.sh`。命令报错就原样记下，不要自己改步骤、次数和时间。

不许做：清数据、卸载、重启手机、退出或登录账号、改默认桌面和导航方式、停 `heatguard`、锁频、关温控。不记账号和消息内容。**不要请用户动手**，只在 S06 问用户一次体感。测试时不要在安卓里开别的应用。

## 准备
脚本和结果目录放在一起，用 root 运行。**模块升级到 v1.8**：在解压出来的 `idroid-boost-v1.8` 目录里运行 `sh start-without-install.sh`，看到“已启动 v1.8”。
```
D=/data/local/tmp/v109_test; mkdir -p $D
F=/data/data/dev.idroid.panel/files/duo
```

**S01 装好并确认版本**：先启动 v1.8 模块，再直接覆盖安装 v109。打开 iDroid，等预热完进桌面，再等 3 分钟；照片、App Store 各开 3 次预热。然后：
```
V=$(dumpsys package dev.idroid.panel | grep -m1 -o 'versionCode=[0-9]*' | cut -d= -f2)
{ echo "boot=$(head -1 $F/ikernel.boot)"; echo "package=$V"; } > $D/version.txt; cat $D/version.txt
[ -f $F/ikernel.args ] && cp $F/ikernel.args $D/args.bak; [ -f $F/gpu-host.args ] && cp $F/gpu-host.args $D/gpuargs.bak; ls -l $F/*.args
```
两个数字必须一样。黑屏或闪退就停下，把日志发回。

## 三组对照（同一个安装包）
**顺序必须是 A、B、C。C 和 A 设置完全一样**，用来排除“越做越快”或“越做越烫”。

| 组 | `ikernel.args` 末尾加 | `gpu-host.args` 末尾加 |
|---|---|---|
| A（S02） | `--log`、`frames` | 不加 |
| B（S03） | `--log`、`frames`、`--swaps-pending`、`4`、`--no-transition-gate` | `--no-rt`、`--env`、`IDROID_SLABS_KEEP_LEFT=1536`、`--env`、`RVG_DOORBELL_TAKES=0`、`--env`、`IDROID_REAPER_REST=0`、`--env`、`RVG_FUSE=0` |
| C（S04） | `--log`、`frames` | 不加 |

**一行只写一个词**，数字也单独一行。原有内容不要动。`gpu-host.args` 原来没有就新建，C 组前删掉新建的。三组都要有 `--log`、`frames`，它只是多记每帧延迟。

每组都照这个做：
1. 按表改好设置，`am force-stop dev.idroid.panel`，再打开 iDroid，进桌面后等 90 秒。
2. `sh open_cycle.sh begin $D A`（B 组写 `B`，C 组写 `C`）
3. 照片、App Store 交替开关，**各 6 次共 12 次**：点开 → 停 4 秒 → 回桌面 → 停 3 秒。
4. `sh open_cycle.sh end $D A`
5. **每组都录一次**：`sh record_opens.sh $D/recA`（`recB`、`recC`）。提示的两段期间都要一直交替开关照片和 App Store。
6. 记一步：`sh step.sh $D S02 正常 "A 组开关 12 次并录制完，录制文件大小多少"`

**S08 给下一版录显卡的分段**（约 3 分钟，C 组之后、S05 之前做）
1. 在 `gpu-host.args` 加两行 `--env`、`M2V_TRACE_PASSES=8`，`ikernel.args` 保持 C 组的样子。重开 iDroid，进桌面后等 90 秒。
2. `sh open_cycle.sh begin $D D`，照片、App Store 各开关 3 次，桌面左右滑 5 次，照片里上下滑 5 次，`sh open_cycle.sh end $D D`。
3. 把刚加的两行删掉，重开 iDroid。这一组只录数据，**计时本身会拖慢，不要拿它评价流畅度**。
4. `sh step.sh $D S08 正常 "D 组录完，D.gpu.log 多大"`

**S05 快速看一眼**（C 组设置下）：照片放大一张大图、控制中心开合一次、播放视频 10 秒、桌面左右滑各 5 次（含负一屏和 App 资源库）。再加：打开应用文件夹、锁屏再解锁、下拉通知中心、多任务卡片来回滑 3 次。看有没有花屏、绿屏、画面顺序错乱（该在上面的跑到下面）、图标或小组件缺一块、模糊背景停在旧画面、变糊成块或有硬边。**这次最可能画错的就是这里**，看到一处就截图或录屏，再在 `gpu-host.args` 加两行 `--env`、`RVG_FUSE=0` 重开，看还有没有，两种结果都写下来，然后删掉这两行。

**S06 用户体感**：C 组设置下请用户随便用一会儿，只问一句：“现在开关应用的动画，比 v107 好、差不多、还是更差？”把**原话**写进说明。没问到就写“没测”。

**S07 收尾**：先把 `ikernel.args` 和 `gpu-host.args` 还原成测试前的样子（原来没有的就删掉），再运行：
```
cp $F/ikernel.log $F/gpu-host.log /data/local/tmp/idroid-boost.log $D/
cat $F/ikernel.args > $D/args.after 2>/dev/null || : > $D/args.after
cat $F/gpu-host.args > $D/gpuargs.after 2>/dev/null || : > $D/gpuargs.after
```

## 交结果
运行 `sh check_v109.sh $D`。不合格就补做，不许改文件凑数。通过后写 `结论.md` 并打包整个目录：
```
验收：抄 check.txt 最后一行
没测的项：（没有写“无”）
异常的项：
用户原话：
我亲眼看到的：
我的推测：（和上面分开）
```
