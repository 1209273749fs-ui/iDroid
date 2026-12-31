# v2.1.5 真机原始数据（2027-01-01）

配合 `iphone-duo-xring` 分支 `DEVELOPMENT_LOG.md` 的 5.171 看。这个分支只放数据，和代码没有共同历史，不要合并。

- `video_who/`：`video_who.sh` 的全部结果。H1 哔哩哔哩开硬件解码，H0 平时设置；W1 小红书平时设置，W2 开 `refresh.half`。四组都戴散热背夹。
- `video_who/H1-first/`：第一次录的 H1，录的时候视频卡在“正在缓冲”，不算数，只留作日志参考（1920×1080 的视频）。
- `where_time/`：W1、W2 的 `where_time.py` 输出。

`*.perf.gz` 是 simpleperf 录制，可以直接给 `where_time.py`。截图和 plist 没有放，留在用户电脑上。