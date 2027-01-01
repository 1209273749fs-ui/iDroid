# v2.2.5 真机测试原始数据（2027-01-01）

说明和结论见 `iphone-duo-xring` 分支 `DEVELOPMENT_LOG.md` 的 5.182。小米 18 Fold，全程戴散热背夹，没插充电线。

- `v225/`：`v225.sh` 的结果。`ikernel.*.log` 只留了含 `planes:`、`frames:`、`is held as`、`rientation` 的行；其余文件没有删减（空文件没放）。
  - `check.txt`：全部汇总。里面作废的：第一条 `z0`（3.6 W）、前一组 `r1`、`r2`、第一条 `level2`、第一条 `outer5`。「窗口」大小取错了屏，不能用。
  - `n1`、`n2` 普通透明度拉控制中心；`r1`、`r2` 降低透明度。`m` 音游，`z` 绝区零，`x` 小红书视频，`b` 哔哩哔哩全屏，`home` 桌面；结尾 `0` 普通，`4` 是 4层，`4r` 是 4层转。
- `cc_stage_result.tar.gz`：第 15 步 `cc_stage.sh` 的原包，没有改动。`cc_stage-output.txt`：它当时打印的内容。
- `v225.as-run.sh`、`cc_stage.as-run.sh`：手机上实际运行的副本，只改了读屏幕大小的那一行。`n1` 之前的步骤用的是没改过的 `v225.sh`。
- `user.txt`：用户原话。`lock-notes.txt`、`camera-notes.txt`、`level-notes.txt`、`black-edge-notes.txt`、`script-notes.txt`：当时的对照记录。`end-output.txt`：第 14 步的输出。

截图和录屏没有上传，只在用户电脑上。