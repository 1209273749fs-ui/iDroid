# v95 A/B 测试任务单（给小鱼，代替反重力那份的第二节）

安装包：https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v95/iDroid-v95-c7bd9cc4.apk
SHA-256：`b3bdca13412902dad05d746b0aeb117b4c58708409f386b499a0cfa8a00a8142`

直接覆盖安装。不要清数据、重启手机、退出账号；弹出 0.13.0 更新提示点“稍后”。

## 0. 准备
1. `/data/user/0/dev.idroid.panel/files/duo/gpu-host.args` 应该不存在。若存在，先把内容发给用户，不要自己删。
2. 内屏全程展开，散热背夹、刷新率、充电状态、独享模块两组保持一致（模块 v1.4 若在运行就让它一直运行）。
3. **预热一轮，不计入结果**：新版第一次打开应用要补编显卡程序，会拖慢先测的那组。启动 iDroid，等桌面稳定 1 分钟，照片和 App Store 各打开两次，然后 `am force-stop dev.idroid.panel`，确认 `libgpuhost.so` 已退出。

## 1. 每组的固定动作（两组完全相同）
1. 冷启动 iDroid，桌面出现后等 60 秒，小幅左右滑 3 次。
2. root 运行：`sh sample_mem.sh <本组目录>/gpumem.tsv &`，记下它的 PID。先看文件第二行，`gpuhost_bytes` 一列必须是数字；若是 `-`，保存 `dumpsys gpu --gpumem` 和 `pidof libgpuhost.so` 的原样输出，先告诉用户再继续。
3. 按 照片 → App Store 交替，**共 12 次打开**。每次：记时间戳 → 点图标 → 停 4 秒 → 上滑回桌面并记时间戳 → 停 5 秒。
   - 时间戳用 `python3 -c 'import time;print(int(time.monotonic()*1000))'`，点击和回桌面**各记一次**，写进 `timestamps.txt`。
   - 不要加地图和微信，它们的画面每次不同，会让两组不能比。
4. 最后一次回桌面后静置 15 秒，停掉第 2 步的采样进程（只停你自己启动的那个 PID）。
5. 导出 `gpu-host.log`、`ikernel.log`，再 `am force-stop dev.idroid.panel`，确认 `libgpuhost.so` 已退出。

## 2. 两组
- **A 组（新策略）**：没有 `gpu-host.args`。日志里 `m2v-lazy` 行须是 `keep-ms=3000 classes=1`。
- **B 组（旧策略）**：写入两行后再冷启动，日志须是 `classes=0`：
  ```sh
  F=/data/user/0/dev.idroid.panel/files/duo/gpu-host.args
  [ -e $F ] && echo "已存在，先停下" || { printf '%s\n%s\n' --env IDROID_LAZY_CLASSES=0 > $F; chmod 644 $F; cat $F; }
  ```
  测完删除你刚建的这个文件，确认它不存在。

## 3. 最后（没有 `gpu-host.args`，即新策略）
重新打开 iDroid，看照片、App Store、小组件有没有花屏、错位或残影，各截一张图。

## 4. 发回
两组各四样：`gpu-host.log`、`ikernel.log`、`gpumem.tsv`、`timestamps.txt`；加第 3 步的结论。截图只写结论，不要把含照片的图放进包。

## 5. 判定（分析的人来做，不用你算）
- 每次打开的新分配 MiB 与等待毫秒，A 比 B 至少少三成；迟到帧不变多。
- `gpuhost_bytes` 看整段的中位数和最大值，A 比 B 多出不超过 150 MiB。
- 所有 `rt-fills-cache-view slow at` 行，按时间戳对应到哪次打开。
