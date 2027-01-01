# 给 Codex 的交接（2027-01-01，v2.2.6 已出包）

先读这一份，再按需查 `HANDOFF.md`（开头那一段）、`FAILED_ATTEMPTS.md`、`AGENTS.md`、`DEVELOPMENT_LOG.md` 的 5.167、5.178、5.181～5.184、`docs/xring-other-ports.md`。数字和结论以那几份为准。

## 1. 一句话现状

| 项目 | 现在 |
|---|---|
| 上一版 | v2.2.5，代码 `59678232`（真机已测，5.182） |
| 最新安装包，已装，17 步已执行 | **v2.2.6**，代码 `9c1668b34b765926ae6bf6db3b40ad2accfef5a9` |
| 打包 | 运行 `53115189802`：成功。[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v2.2.6/iDroid-v2.2.6-9c1668b3.apk)，41,567,195 字节，SHA-256 `c0e7f61c0a4213920c54c1146aea4b5c7b5674ada5cff90563b4cd4af0e44636`；已下载核对，签名证书同前（`de6b9aa2…`），压缩包完整，计数工具在里面 |
| 云端测试 | 运行 `53115187672`：已跑完：`local`（内核全套）、`build-host`、`guest` 等都通过；`checks` 只有第 7 节列的 10 个旧失败 |
| 模块 | 源码和压缩包 v1.28（`tools/xring-ksu-module/idroid-xring-boost-v1.28.zip`，SHA-256 `69234ed123dd31965b14ced9d436de6c610daa42b4184568ba6afb30e2f42b0e`）；真机已免重启启用 v1.28 |
| 最新提交 | 以 `git log -1 origin/iphone-duo-xring` 为准；`9c1668b3` 之后只有文档、测试脚本和模块说明文字，不影响安装包 |

Astra 独立核验通过。运行 `53115189802` 成功，发布标签 `xring-v2.2.6` 与运行均指向 `9c1668b34b765926ae6bf6db3b40ad2accfef5a9`。实下载 APK 共 41,567,195 字节，SHA-256 `c0e7f61c0a4213920c54c1146aea4b5c7b5674ada5cff90563b4cd4af0e44636`。apksigner 验签通过，证书 SHA-256 `de6b9aa2c43eb875d3d9a16031bdaa9a5dca43e3316d36a1e87bb9a1bca6c8e2`，与重新下载核验的 v2.2.5 一致。没有重新打包。

Windows 真机已核对 v2.2.6 APK 和 v1.28 模块包，SHA-256 均与上表一致。ksud 安装成功，ZIP 内没有 start-without-install.sh，取同提交同目录脚本转 LF 放入 boost128 后免重启启动成功，ready 显示「可以开始」。touchboost、dshboost 都在运行，未动。戴散热背夹完成 A/B/C/D/A2，10 张截图核对通过。控制中心平均显示延迟依次为 17.6、19.2、20.8、19.9、17.3 毫秒。开关设置的差别分不出来。v2.2.6 的 17 步已执行，实测和 check.txt 全文见 DEVELOPMENT_LOG.md 5.185。数据分支 test-data-v2.2.6（1928767），本地 E:\idroid\result\v2.2.6。v1.28 仍运行，测试参数已还原，自动旋转 1/1/1。外屏转向和锁定通过，关自动旋转后内屏取景正。控制中心仍严重卡顿，顶部闪黑，游戏上划回桌面有时失效，外屏底部三格对焦无效，水平仪后仰待复核。四层转测到音游、绝区零、哔哩哔哩双层，画面歪，哔哩哔哩还闪。下一步按 5.178、5.181、5.185 做 v2.3.0 通用多层显示，保留未换层，先查上游。

- 仓库 `1209273749fs-ui/iDroid`，工作分支 `iphone-duo-xring`，上游 `tiann/iDroid`（最后看到 `bf683c6f`，没有新代码）。
- 手机：小米 18 Fold（`lhasa`，玄戒 O3，Mali-G2-Ultra-NX MC16，内核 6.18.21，HyperOS 4）。跑的是 iPhone Duo（`iPhone19,4`，iOS 27.2.1 `24B91034`），KernelSU。
- 目标：流畅、帧率稳、功耗能动态调，最后能日常使用。

## 2. 用户怎么定的

- 用户没有编程经验，**回复一律简体中文大白话**。能自己做的直接做，少让用户动手、少出版本、少测几轮。
- **安装包（APK）由用户自己装**。给直链和 SHA-256，只核对，不代装。
- **模块由电脑端的助手代装**：先 `ksud module install`，再用 `start-without-install.sh` 让新版立刻跑起来。不重启手机，不用 `kill -9`，不动别的模块，不删 `/data/adb` 里的东西。
- 提示词、测试单每次给**一份完整的**，不给“在上一份上补几句”。脚本一条命令跑完，步骤写细。
- 顺序：写代码 → 推送 → 先给用户一段复查提示词让别的 AI 看 → 核实并改 → 再打包发布。
- 每次动手重构前先看上游有没有更新，避免重复造轮子。
- **不降帧率换功耗**；改动可以大胆，每版做当下有依据的最大一批。解决方案要对所有游戏有效，不是只对某一个。
- 控制中心要**原生透明背景**下的流畅，不要灰背景。
- 切回安卓时默认省电（B），等能日常使用了再改成后台继续跑（A），两者都要能切换。
- 模块的“触摸时提高显卡最低频率”（`/data/adb/idroid-gpu-touch`）用户已同意长期开。
- 测试可以戴散热背夹，写明即可；只有“长时间看视频发热”那一项不戴。

## 3. 不能做的

- 不做 2x 分辨率、不固定 60 Hz、不单改 panels2、不关温控、不锁频、不提高 `uclamp.min`、运行中不 `drop_caches`、不用 PanVK。唯一例外是开关应用和触摸时临时抬显卡最低频率。
- 不清 iDroid 数据、不卸载、不退 Apple 账号、不重启手机。不看聊天内容。
- 不索取、不打印、不写入任何账号、密码、验证码、设备编号、令牌、私钥、FairPlay 凭据。不写伪造苹果设备身份或绕过保护的代码。
- 不提交苹果固件、反汇编内容，不抄 APSL 代码。用别的项目的代码要保留版权并写明出处。
- 不覆盖别人的改动，不强推，不重置。推送前先 `git fetch`，只做快进。提交用 `git commit -s`。
- 没在真机上测过的一律写“尚未验证”。没测就写没测，不编。
- `FAILED_ATTEMPTS.md` 里的路不要重走，尤其第 35、36、40、41（已更正）、42 条。

## 4. v2.2.6 改了什么（实测见 5.185）

| 内容 | 位置 | 关掉的办法 |
|---|---|---|
| 从屏幕边往里划时给显卡全速 1 秒，和点按分开算；全速最多连用 25 秒 | `kernel/motion.h`、模块 v1.28 | `/data/adb/idroid-no-gpu-floor`（整个提频都关） |
| 外屏方向锁：先锁再解，中途断了也会补解 | `DuoLockSteps.java`、`DuoOrientationLock.java` | 无 |
| 顶部黑边：只在显示 iOS 时拦住安卓系统栏 | `BarsAway.java` | `files/duo/bars.swipe` |
| 水平仪：运动报告里补上铰链角 | `kernel/iokit.cpp` `motion_hinge` | 无 |
| 相机对焦框超出画面时裁剪，不再丢掉 | `guest/camera/provider.m` | 无 |
| 多层显示探测：补上尺寸能力，数拒绝原因 | `--planes N[r]`（默认关） | 不加就是关 |
| 开关应用去掉多余的透明边 | `kernel/cache_words.h` | `files/duo/mesh.original` |
| 等显卡画完再把画面交给安卓 | `app/jni/display.c` | `files/duo/display.early` |
| 我们的显卡活给安卓让路 | `gpu/patches/metal2vulkan` | `gpu-host.args` 加 `--env` 和 `M2V_QUEUE_PRIORITY=normal`，各占一行 |
| 临时编译显卡程序的线程提速 | `gpu/host/gpu_perf.hpp` | 无 |
| 显卡硬件计数、合并统计（`rvg-fuse` 的 `memory used again alone`） | `gpu/perf/counters`、`fuse.rs` | 只是记录 |

### Astra 对 `45b51353` 的 12 条意见，逐条结果

修正都在 `9c1668b3`，下表为出包时的复核记录，真机结果见 5.185。**修正后 Astra 已复核，未发现必须停测的问题。**

| # | 意见 | 结果 | 说明 |
|---|---|---|---|
| 1 | `DuoOrientationLock.java` 变量重名，编译不过 | 已修 | 状态机拆成 `DuoLockSteps.java`，44 项检查 |
| 2 | 边缘划动能无限续全频；平行滑也算；共用截止时间 | 已修 | 必须往里划；四种来源分开计时；总上限 25 秒，用空后至少 10 秒不给；`h` 清不掉。上限取 25 秒而不是 5 秒，因为连拉几次控制中心会用掉 5 秒 |
| 3 | 显卡最低频率还原记录会丢 | 已修 | 读不到就保留并重试；记录先写好、核对过才提频；带开机编号；没还原成不再写“已还原” |
| 4 | 方向锁中断后遗留，或误解用户的锁 | 大部分已修 | 中断、被杀、发送失败、没回复都会补解。**没修**：处理的那一两秒里用户正好手动改锁，分不清；iOS 那边只回 0 和 1，要加请求编号得改 `idroid-installd` |
| 5 | 43 号统计的锁在 fork 后可能卡死 | 已修 | fork、exec 后重置；拿不到锁就少记一次 |
| 6 | `cc_stage.sh turn` 还原不全 | 已修 | 原来没有的设置删掉并核对；各项分别还原；模拟过失败情形 |
| 7 | 多层开关只在 `--planes` 时生效 | 不用改 | 没加机型判断：只有主动加参数才会进，别的机型不受影响 |
| 8 | `again` 不等于能合并的数量 | 保留计数，没改合并 | 等真机数据，见第 5 节第 3 点 |
| 9 | `motion_hinge` 旧转速可能留到 2 秒 | **没修** | 只在运动报告整个停掉时才会，影响小；水平仪先看真机 |
| 10 | `BarsAway` 没判断是否在显示 iOS | 已修 | 通知栏、返回、输入法、分屏、画中画**还没真机测** |
| 11 | 对焦框裁剪可加 `isfinite` | 没改 | Astra 也说不用专门改；正常数值没问题 |
| 12 | 控制中心结论说得过头 | 已更正 | 5.183、5.184 收窄：排队成立；不说“全由模块规则造成”，不排除 SpringBoard |

### Astra 复核补充（未上手机）

- 方向锁已拆分，stop 会补解、恢复时会重试。仍不能凭 0/1 认定锁的来源。DuoLockSteps.java 的 owed 可跨应用重开，没收到确认并放弃后，下次回前台仍可能解开用户后来手动设置的锁。留意测试第 8 步。MainActivity.java:1218 增加了正在显示 iOS 的条件。
- kernel/motion.h:96–99 只接收向内为主的动作。模块 bin/idroid-boostd.sh:312–383 的四种来源共用全速预算，h 不能补满，正常计时连续约 25 秒后至少停 10 秒。240–295、401–429 修了读失败丢记录。仍有小窗口：切换档位预记新值后、实际写入前被杀，旧档可能被当成别人的值。安装前后及退出后核对最低频率，不强写。模块以最新 ZIP 为准，9c1668b3 之后脚本只补了注释。
- kernel/iosurface.cpp:1553–1579、1925–1936 子进程重置且争锁时跳过统计。cc_stage.sh:18–36、81–91 已分别恢复参数和旋转，原值 null 时删除并核对。被强制终止后仍需查备份。第 15 步确认已还原，再进第 16 步，脚本自身只查旧版 v2.2.5 的参数备份。
- v226.sh:12、153 和采集脚本使用固定输出名。每次先查同名包，有则先留存并核对，改用本轮独立输出路径，不能覆盖旧数据。ready 只打印 APK 哈希，必须另行比对。截图、录屏留本机，上传前按测试单筛查隐私。

## 5. 接下来按这个顺序

1. 发布、核验和真机测试已完成。阅读 5.185，先检查上游更新。
2. 优先分析转屏、顶部黑边、游戏底边上划失效及对焦，控制中心继续用透明背景。
3. **看三个数再决定下一步**：
   - `swaps:` 里 `two`、`three`、`four` 有没有出现，`handing over:` 写了什么原因。有，就做多层显示（v2.3.0 主线，5.178、5.181 末尾，所有游戏和全屏视频都受益）；没有，先按原因查。
   - 控制中心第 3 次以后的频率和断档。频率给足仍卡，就要减少要画的东西。
   - `memory used again alone` 占 `kept for what they share` 多少。占大头，可以研究给临时小图换内存后合并；**这个数只是线索，不等于能合并的数量**，要先处理部分覆盖、透明混合、别名、跨命令缓冲区。占小头，就只能减每段的开销。
4. **转屏卡顿**：还没改，先看 `cc_stage.sh turn` 的录制。
5. 更后面：减少着色、触摸延迟、iOS 独立运行，再做自己的应用「天门」（黑底一道竖光；新包名；数据搬迁要能退回；源码按 GPL 公开，写明基于 iDroid）。

还没解决的用户反馈：下载或安装应用时回桌面卡；照片小组件停在“处理完成后照片将在此处显示”；设置里蓝牙、电池、密码、SOS 四个图标空白；绝区零有青色光、白块、橙黄圈；哔哩哔哩开硬件解码黑屏（默认关着）；设置的分栏页里返回手势无效；音游偶尔爆音；内屏相机界面像普通 iPhone；游戏中上划回桌面偶发失效。

控制中心现在知道的：每张画面都在排队等显卡。低频时明显更差，满频时也很忙；一半以上的显卡时间花在把整块画布读进来再写出去。**没有证明**全是模块规则造成的，也没有排除 SpringBoard。

### 还没做完的修改

- 多层显示：只有探测，没有正式实现；目前分层时是 CPU 拼图，转过的层按没转处理，**不能拿来评画质和流畅度**。
- 合并绘制：只加了计数。
- 内屏转屏卡、露黑角：没动代码。
- 内屏相机界面像普通 iPhone、关自动旋转后展开取景正常，内屏界面仍待查。外屏最下面 3 格不对焦：改了裁剪，**实测仍无黄框、无对焦**。
- 方向锁的请求编号、`motion_hinge` 的旧转速：见上表 4、9。

## 6. 电脑连手机、脚本和数据

- 用户的电脑是 Windows，仓库和结果放在 `E:\idroid`，结果在 `E:\idroid\result\版本号`。截图、录屏只留在那里，不进仓库。
- **当初是这样连上的**：用户用数据线把手机接到这台 Windows 电脑，手机打开 USB 调试；电脑上的 Claude 装好 adb，改成无线连接，然后让用户拔线；之后每一轮都是无线操作、自己看截图，连不上就请用户再插一次线。
- Windows 实测仓库在 `E:\idroid\iDroid`。ADB 37.0.4 在 `%LOCALAPPDATA%\Microsoft\WinGet\Packages\Google.PlatformTools_Microsoft.Winget.Source_8wekyb3d8bbwe\platform-tools\adb.exe`。无线已连，多条连接时用 `adb -t` 指定本次已核对的连接，不记录地址。
- 先运行 `adb devices -l` 看是否还连着。没连上就照当初的办法重来：插线、手机点允许，再改无线。常用命令是 `adb tcpip 5555` 和 `adb connect 手机地址:5555`（这是通用做法，不是当时的记录）。
- root 命令：`adb shell "su -mm -c 'sh /data/local/tmp/kit226/v226.sh ready'"`。推到手机的脚本换行必须是 LF。
- 手机上的位置：iDroid 数据 `/data/data/dev.idroid.panel/files/duo`（日志 `ikernel.log`、`gpu-host.log`、`session.log`）；模块日志 `/data/local/tmp/idroid-boost.log`；脚本放 `/data/local/tmp/kit226`；结果包在 `/sdcard/Download`。
- v2.2.6 用的脚本（都在 `tools/xring-ksu-module/`）：`V2.2.6_TASKS.md` 步骤，`v226.sh` 四组对照和探测，`gpu_where.sh` 显卡计数，`cc_stage.sh` 录控制中心和转屏，`sample_clocks.sh` 记频率。
- 测试数据分支，各有 README.md，**都留着，不要清理**：`test-data-v2.1.3`、`-v2.1.4`、`-v2.1.5`、`-v2.2.3`、`-v2.2.4`、`-v2.2.5`、`-v2.2.6`。v2.1.1、v2.1.2 的原始数据只在用户电脑上。

## 7. 打包和检查

- 打包：`gh workflow run apk.yml -R 1209273749fs-ui/iDroid --ref iphone-duo-xring`；测试：`gh workflow run test.yml -R 1209273749fs-ui/iDroid --ref iphone-duo-xring`。推送不会自动触发。触发后核对构建用的提交号。打包没跑完时不要推 `.github/workflows/` 的改动。
- 产物在 Release `xring-版本号`，文件名 `iDroid-版本号-提交前8位.apk`。签名证书必须是 `de6b9aa2…` 开头，变了用户就装不上，不要发。
- 测试以 `local` 为准。`checks` 有 10 个早就有的旧失败：`test_gpu_present_path` 1、`test_gpu_surface_retire` 1、`test_gpu_unconfirmed_swap` 6、`test_guest_end` 1（报错），`test_camera_link` 1（失败）。多出来的才算新问题。
- 每发一个新 APK 才改 `XRING_VERSION`。只改文档的提交信息带 `[skip ci]`。
- 模块的提频规则改过后跑 `bash tools/xring-ksu-module/sim/all.sh`（要装 `mksh`，约 75 秒），不能出现 `BAD`。
- 显卡补丁只用 `scripts/gpu-sources.sh save` 导出（`gpu/README.md`）。
- 本机用 `javac` 检查 Java 时，缺库、缺符号以外的错误要逐条看：上一版就是漏看了一条变量重名。
- 手机上：`am`、`input`、`cmd`、`settings` 要接 `</dev/null`；`grep` 用 `-E`；屏幕大小读 `mDisplayId=0` 那一段；root 命令用 `su -mm -c`。

固件反汇编用的临时小工具和固件本身只在上一台云端机器上，没有进仓库（固件不能进）。需要时用 `tools/fwprep` 重新准备，已得到的结论都在开发日志里。
