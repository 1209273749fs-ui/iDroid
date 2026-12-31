# v2.1.3 真机原始数据（2027-01-01）

配合 `iphone-duo-xring` 分支 `DEVELOPMENT_LOG.md` 的 5.164 看。这个分支只放数据，和代码没有共同历史，不要合并。

- `go/`：`go.sh` 的全部结果（`v2.1.3_result.tar.gz` 解开的样子）。`*.perf.gz` 是 simpleperf 录制，可以直接给 `where_time.py`。
- `game/`：绝区零 A、B 两组。`A.1`、`B.1` 是 HIA 大厅，`A.2`、`B.2` 是实战模拟战斗；`.mp4` 是 20 秒录屏，`a.png`、`b.png` 是同一处的两张截图。A 是平时的设置，B 关掉 `RVG_FUSE`、`M2V_JOIN_SCRATCH`、`M2V_COMPRESS_COLORS`。

和原件不同的地方：

- 截图和录屏右下角的游戏编号用黑块盖住了，不是画面错误。
- 录屏重新压缩成每秒 60 帧，不能拿来判断帧率或细小的压缩花纹；看细节请用 PNG。
- 手机的系统设置清单（settings）有隐私，没有上传。
