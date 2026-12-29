# v96 测试任务单（给小鱼，只测一组）

直接覆盖安装 v96（链接见用户消息）。不要清数据、重启手机、退出账号；弹出 0.13.0 更新提示点“稍后”。
`/data/user/0/dev.idroid.panel/files/duo/gpu-host.args` 应不存在；若存在，先告诉用户。

1. 内屏展开，散热背夹、充电、模块 v1.4 与 v95 测试时一样。启动 iDroid，等 1 分钟，照片和 App Store 各开两次（预热），再 `am force-stop dev.idroid.panel`。
2. 冷启动，桌面出现后等 60 秒，小幅左右滑 3 次；root 运行 `sh sample_mem.sh <目录>/gpumem.tsv &` 并记 PID。同时记下安卓时间 `date "+%m-%d %H:%M:%S.000"`，作为杀进程统计的起点。
3. 照片 → App Store 交替共 12 次：记 `tap_ms` → 点图标 → 停 4 秒 → 回桌面并记 `home_ms` → 停 5 秒（与 v95 完全相同）。
4. 再依次打开 6 个用户平时常用的应用，各停 4 秒、回桌面，同样记时间，另存 `timestamps_more.txt`。只记第几个，不要记应用名，不要读应用内容。
5. 静置 15 秒，停掉自己启动的采样进程，导出 `gpu-host.log`、`ikernel.log`。再用 root 运行 `logcat -b all -d -T "<起点时间>" | grep -E "lowmemorykiller|lmkd|am_kill|am_low_memory" > kills.txt`，只留时间、进程名和原因。
6. 看照片、App Store、小组件、相机预览有没有花屏、错位、残影或闪退；看安卓侧有没有应用因内存不足被杀。
7. “返回安卓”图标（第一次进 iOS 会自动更新图标，等 1 分钟再测）：
   - 先看 `settings get secure navigation_mode`；若是 0，请用户在小米设置里改回全面屏手势一次。不要用命令改默认桌面或导航方式。
   - 连点 5 次（每次从 iDroid 重新进入）。每次记：是否闪白、是否先回 iOS 桌面、约多久到小米桌面、返回后 `navigation_mode`。
   - 确认重新进 iOS 时停在 iOS 桌面，不是空白页；再试 iOS 底边上滑回桌面是否正常。
8. 发回 `gpu-host.log`、`ikernel.log`、`gpumem.tsv`、`kills.txt`、两份时间戳和第 6 步结论（不要带照片的截图）。

出问题（花屏、闪退、`MemAvailable` 低于 1 GB）：先导出日志，再覆盖装回 v95。
