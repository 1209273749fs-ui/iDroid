# v107 测试任务单（给小鱼）

v106 的功能全部通过，**这次只测一件事：开关应用的动画卡不卡**，大约 20 分钟。

## 硬规矩
1. **全部做完、`check_v107.sh` 通过，才能写结论。** 中途只能说“做到第几步”。
2. **没做就写“没测”和原因**，不扣分；把没测写成正常，整份作废。
3. **不许推测、不许用旧版本结果代替、不许编数字。**
4. 每做完一项**当场**运行 `step.sh`。命令报错就原样记下，不要自己改步骤、次数和时间。

不许做：清数据、卸载、重启手机、退出或登录账号、改默认桌面和导航方式、停 `heatguard`、锁频、关温控。不记账号和消息内容。**不要请用户动手**，只在 S05 问用户一次体感。

## 准备
脚本和结果目录放在一起，用 root 运行。模块还是 v1.7，没启动才运行 `sh start-without-install.sh`。
```
D=/data/local/tmp/v107_test; mkdir -p $D
F=/data/data/dev.idroid.panel/files/duo
```

**S01 装好并确认版本**：直接覆盖安装 v107，打开 iDroid，等预热完进桌面，再等 3 分钟；照片、App Store 各开 3 次预热。然后：
```
V=$(dumpsys package dev.idroid.panel | grep -m1 -o 'versionCode=[0-9]*' | cut -d= -f2)
{ echo "boot=$(head -1 $F/ikernel.boot)"; echo "package=$V"; } > $D/version.txt; cat $D/version.txt
[ -f $F/ikernel.args ] && cp $F/ikernel.args $D/args.bak; ls -l $F/ikernel.args
```
两个数字必须一样。黑屏就停下，把日志发回。

## 三组对照（同一个安装包，只改一个设置）
| 组 | `ikernel.args` 末尾加的两行 | 含义 |
|---|---|---|
| A（S02） | 不加 | v107 的新做法 |
| B（S03） | `--swaps-pending` 和 `2` | v106 的旧做法 |
| C（S04） | `--swaps-pending` 和 `0` | 完全不限制 |

**注意：一行只写一个词，数字单独占一行。** 原有内容不要动。

每组都照这个做，**顺序必须是 A、B、C**：
1. 按表改好设置，`am force-stop dev.idroid.panel`，再打开 iDroid，进桌面后等 90 秒。
2. `sh open_cycle.sh begin $D A`（B 组写 `B`，C 组写 `C`）
3. 照片、App Store 交替开关，**各 6 次共 12 次**：点开 → 停 4 秒 → 回桌面 → 停 3 秒。
4. `sh open_cycle.sh end $D A`
5. **每组都录一次**：`sh record_opens.sh $D/recA`（`recB`、`recC`）。提示的两段期间都要一直交替开关照片和 App Store。
6. 记一步：`sh step.sh $D S02 正常 "A 组开关 12 次并录制完，录制文件大小多少"`

**还原**：C 组做完，把 `ikernel.args` 恢复成 `$D/args.bak` 的内容；原来没有这个文件就删掉它。再重开 iDroid。

**S05 用户体感**：还原后，只问用户一句：“现在开关应用的动画，比 v106 好、差不多、还是更差？”把**原话**写进说明。没问到就写“没测”。

**S06 收尾**
```
cp $F/ikernel.log $F/gpu-host.log /data/local/tmp/idroid-boost.log $D/
grep -a "picks threads as it did" $D/*.log > $D/refused.txt
for p in $(pgrep -x 'kswapd0|kcompactd0|zram_copy_worker'); do echo "$(cat /proc/$p/comm) $(grep Cpus_allowed_list /proc/$p/status)"; done > $D/reclaim.txt
cat $F/ikernel.args > $D/args.after 2>/dev/null || : > $D/args.after
```

**S07 快速看一眼**：照片放大一张大图、控制中心开合一次、播放一段视频 10 秒，看有没有花屏、绿屏、画面顺序错乱。再左右滑动桌面各 5 次（含负一屏和 App 资源库），看图标、小组件有没有空白、重影或不更新。

## 交结果
运行 `sh check_v107.sh $D`。不合格就补做，不许改文件凑数。通过后写 `结论.md` 并打包整个目录：
```
验收：抄 check.txt 最后一行
没测的项：（没有写“无”）
异常的项：
用户原话：
我亲眼看到的：
我的推测：（和上面分开）
```
