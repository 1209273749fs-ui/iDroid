# v2.1.4 真机原始数据（2027-01-01）

配合 `iphone-duo-xring` 分支 `DEVELOPMENT_LOG.md` 的 5.168 看。这个分支只放数据，和代码没有共同历史，不要合并。

- `go/`：`go.sh` 的全部结果（`v2.1.4_result.tar.gz` 解开的样子）。A4、A5、B5、A7 都带着散热背夹。
- `video_heat/`：小红书看视频。`V1_1`～`V1_5` **没带**背夹；`V2` 播放、`V3` 暂停、`V4` 关硬件解码再播放，都带着背夹，用同一个视频。
- `game_picture/`：绝区零的检查结果。驱动没有 `VK_EXT_sample_locations`，没有往下做，所以没有画面。
- `where_time/`：`where_time.py` 的输出，`.procs.txt` 是按进程分的。

`*.perf.gz` 是 simpleperf 录制，可以直接给 `where_time.py`。

没有放的东西：截图（有手机资料，或是别人的视频画面）和手机的系统设置清单，都留在用户电脑上。