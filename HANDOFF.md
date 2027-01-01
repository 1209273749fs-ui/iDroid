# iDroid × 小米 18 Fold（玄戒 O3 / iPhone Duo）跨 AI 协同交接档案（HANDOFF.md）

> **给接手本项目的任意 AI（ChatGPT / Claude / Gemini / Antigravity 等）**：
> 本文档是本项目的**单一总入口交接档案**。阅读本文件 + [`DEVELOPMENT_LOG.md`](./DEVELOPMENT_LOG.md) + [`FAILED_ATTEMPTS.md`](./FAILED_ATTEMPTS.md)，即可在第一次接触项目的前提下零损耗接手全部进度、架构约束与下一步计划。
> **强制交接规范**：每次提交新版本或完成一轮真机验证，**必须同步更新本文件的「版本演进总表」「当前状态」「下一步待办」**，并同步递增根目录 [`XRING_VERSION`](./XRING_VERSION)（如 `v20` → `v21`）。

> **现在到哪了（每轮更新这几行，2027-01-01）**
> - **v2.2.4 已出包，等真机测（5.177、5.179）**：代码 `c24c1039`，构建 `53084020313`，云端测试 `53084022251`（`local` 通过，`checks` 只剩 10 个已知旧失败），[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v2.2.4/iDroid-v2.2.4-c24c1039.apk)，SHA-256 `332f8924ded86045cca6501d66dc42ac5c151576493b212507ee88fb4d614936`，证书同前；模块换 [v1.27](https://github.com/1209273749fs-ui/iDroid/raw/iphone-duo-xring/tools/xring-ksu-module/idroid-xring-boost-v1.27.zip)，SHA-256 `9fad41fc850736597912aa961e0a8a0b680533eb689f5aa11819a152cd98650d`。Astra 看过修正前的 `d1ba7e76`，修正后没人复核。内容：手机转过来 iOS 跟着转（姿态报告里的朝向以前写死了）、内屏倾斜坐标轴改正、画面落后时显卡补频并少排一张、锁的边界。按 `V2.2.4_TASKS.md` 测，只用 `v224.sh`。**全部 `尚未验证`。**
> - **下一个大头已找到（5.178）：多层显示，v2.3.0 的主线。** 打游戏时约四分之三的显卡时间花在合成和搬运上，因为我们自己告诉 iOS 屏幕只有一层。所有游戏和全屏视频都受益。还没写代码。
> - **v2.2.3 真机已测（5.176，10 步全做完）**：小红书同一视频，旧做法 6.2 W、120 帧/秒，**自动帧率 3.6 W、32 帧/秒**，再加“图片只搬一次”仍 3.6 W（`backboardd` 37.1 → 32.5）；滑设置三组 2.4～2.5 W，最高都到 114～119 帧。不戴背夹连看 5 分钟 3.3 W。第 7 步六项都没看到旧图片。按下到第一张画面：滑设置中位 53 毫秒，控制中心和开关设置中位 78 毫秒、最长 156。设置里 4 个图标一直不出来，三组都一样。用户手感原话：“没啥区别”。**原始数据在 `test-data-v2.2.3` 分支。**
> - **v2.2.3 的改动与发布记录（5.172、5.174、5.175）**：代码 `ae35bae1`，构建 `53030365208`，云端测试 `53030367952`（`local` 通过，`checks` 只剩 10 个已知旧失败），[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v2.2.3/iDroid-v2.2.3-ae35bae1.apk)，SHA-256 `759f61da9331f1171c7c41aa62897b8df1907524eccb72286140a960ac174f66`，证书同前，模块仍是 v1.26。任务单 `V2.2.3_TASKS.md`，只用 `v220.sh`。**v2.2.0、v2.2.1、v2.2.2 不要装。** 内容：自动帧率（看视频不再白画 120 帧；`refresh.fixed` 回旧）、合成器图片只搬一次（`images.inplace` 回旧）、同一份数据只能开一套 iOS（`root.in-use`）；安全模式不用前两项。另有上游 0.15.1 的 4 处稳定性修复。Astra 复核过两轮，第二轮之后的修正（5.175）没人复核。**“只画变化的部分”取消**（失败清单 36），“画面直接上屏”不做（失败清单 40）。
> - **显卡接口层（`reims-graphics.bundle`）可以改**：GitHub 的苹果电脑会自动重编，不要再说动不了。
> - **v2.1.5 真机已测（5.171，四组都戴背夹）**：**小红书同一视频，平时 6.0 W、120 帧/秒，开 `refresh.half` 后 3.4 W、31 帧/秒**，画面正常（各录一次）；小红书自己的提交几乎没变（每秒 69 → 66），**交得最多的是 SpringBoard（176 → 70）**。用户手感：“小卡顿肯定是有的，变顿倒不至于，控制中心下滑依旧断档式卡顿”。**哔哩哔哩开硬件解码仍黑**：真正大小（852×480）的会话问了一次“是不是硬件”，答了“是”，仍只出 1 张；平时设置（硬件解码关）有画面。两个软件都声明了要高刷。**原始数据在 `test-data-v2.1.5` 分支。**
> - **v2.1.5 的改动与发布记录（5.169、5.170）**：代码 `db859301`，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v2.1.5/iDroid-v2.1.5-db859301.apk)，SHA-256 `476097e7030849165fd8758763e00ab9657a3b92431500021dc8d3bdcc42654b`，证书同前，模块仍是 v1.26。Astra 看过修正前的 `ffefe599`，修正后没人复核。硬件解码改为默认关（`files/duo/video.on` 才开），哔哩哔哩平时不再黑；补上播放器会问的“是不是硬件在解”；记录哪个软件每秒让屏幕画多少次；对照开关 `files/duo/refresh.half`（默认关）。出包后按 `V2.1.5_TASKS.md` 测，只用 `video_who.sh`。
> - **v2.1.4 真机已测（5.168，带散热背夹，温度不能和以前比）**：**哔哩哔哩开着硬件解码仍黑屏**：播放器反复用 160×90 试解码器，手机最小只收 144×144，74/75 次拒收；苹果的解码器启动了但每次只接 1 张。关掉硬件解码正常。**小红书看视频 10 分钟（没带背夹）一直 5.4～5.9 W**，电池 34.5 → 40.0 度；同一视频播放 6.1 W、暂停 1.3 W，硬件解码关 5.8 W，**没有看出省电，因为开着时解码芯片也没动**；播放时每秒送出约 120 帧，最忙的是显卡服务和 `backboardd`。三指分屏已关掉且能还原。音游 120 帧、7.5 W，歇手时提速全放。绝区零没往下做：驱动没有 `VK_EXT_sample_locations`。**原始数据在 `test-data-v2.1.4` 分支。**
> - **v2.1.4 的改动与发布记录**：代码 `e6d4bcaf`，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v2.1.4/iDroid-v2.1.4-e6d4bcaf.apk)，SHA-256 `c82c544180ea445ff3cb93d021f296abc54cde812abd3f75db9dd31e28daab5c`，证书同前（5.165、5.166；反重力没额度，只有 Astra 看过修正前的版本）：手机解码器拒收时在同一个会话里接上苹果自带的解码器；游戏自定义采样点（绝区零网点）做成实验，**默认关**，`game_picture.sh` 的 A 组临时打开；模块 v1.26 在 iOS 里自动关小米三指分屏等手势、离开还原（`/data/adb/idroid-keep-gestures` 不要它）；上游的 ARM 驱动崩溃规避。任务单 `V2.1.4_TASKS.md`。**更正**：5.164 说的 3089 次“缺渲染过程”其实都画了，只是采样点用了默认位置。
> - **v2.1.3 真机已测（5.164）**：**哔哩哔哩黑屏、只有声音**：手机解码器连得上了，但 avc1 会话 238 次有 237 次被拒收（`No compatible hardware decoder`），也没有退回软件解码，用 `video.copy` 一样黑；建 `video.off` 后正常。小红书没有变差；音游稳定 120 帧，1593 MHz 从 11/29 降到 7/29，C7 录到了，但提速费多少电仍不能下结论。擦屏幕变半屏对应小米“三指左右横滑进分屏”（`system` 的 `three_gesture_horizontal_ltr`、`three_gesture_horizontal_rtl`，设置里没找到开关）。绝区零的脚下光圈、数字白块在关掉三项画面优化后仍在；日志有大量 `rt-unbuilt-render-pass`（自定义采样点没支持）。**原始日志、性能录制、截图和录屏在 `test-data-v2.1.3` 分支。**
> - **大方向（用户已同意，5.167）**：v2.2.0 重构画面、触摸、独立运行；另做自己的应用“天门”（用户定名），换名字、图标、包名（`TRADEMARKS.md` 要求改过的版本必须换），数据要能搬过去。
> - **用户最关心的发热场景是小红书长时间看视频**（不是上下滑）。以前的 A4 都没测到它；`video_heat.sh` 专门测，见 `V2.1.4_TASKS.md` 附加二项。
> - **下一步（5.175）**：① v2.2.3 已测（5.176）；② **减着色**：整屏绘制约占显卡 61%，下一个大头；③ 按触摸记录查按下到第一张画面为什么要 53～72 毫秒、控制中心断档；④ iOS 独立运行（锁已有，应用开机前的准备还不受它保护），再到“天门”；⑤ 哔哩哔哩硬件解码只出 1 张、绝区零贴图换办法。
> - **v2.1.3 的改动与发布记录**（5.162、5.163；代码 `293d8a47`，Astra 复核过前一次提交，之后的修正因反重力没额度没人复核）：硬件解码接不上的根因是名字的指针在 ikernel 自己的内存里，每次都是 EFAULT，已改；解码后的画面直接写进显存（退回用 `video.copy`）；模块 v1.25 认得出打歌；go.sh 三个毛病已改。安装包 SHA-256 `38aa26891e9b0e7b0f3fa561c755ffec52cf62e464551c4992bd50bc809e2f1f`，用户自己装；电脑上的 Claude 按 `V2.1.3_TASKS.md` 测。任务书末尾有两个附加项：安卓多指手势的开关名、绝区零贴图错误（`game_picture.sh`）。
> - **我们自己的模块（`idroid-xring-boost`）以后由电脑上的 Claude 代为启动（用户 2027-01-01 决定）**，用 `start-without-install.sh`，不重启手机，步骤见 `V2.2.4_TASKS.md` 第 1 条。**软件本体（APK）仍由用户自己装。**
> - **真机测试以后都由用户电脑上的 Claude 做（用户 2026-12-31 决定），不再交给小鱼（DeepSeek）。** 它经无线 adb 看截图、操作手机；云端的 Claude 连不上手机，只写代码、出包和任务单。任务单按这个写，用户只做打歌这类必须用手的事。**安装包每次由用户自己手动装**，测试的 AI 只核对手机上那份的 SHA-256，不安装。
> - **v2.1.2 真机已测（5.161）**：视频仍没有用上硬件解码，但断点找到了：应用找系统要了解码器，我们的也被选中，**连接手机解码器时失败**（323 次会话全是 `declined, left to iOS`，错误码没有打出来）；小红书开提速只多费约 0.2–0.3 W（上一版约 0.8 W）；音游稳定 120 帧，但显卡放手几秒后又回到 1593 MHz；**C7（音游关提速）没测**，`go.sh` 的 500 MHz 门槛不适合会自己抬下限的游戏；三键导航已确认，小红书左边缘返回成功。
> - **5.161 留下的下一步（都已在 v2.1.3 动手）**：① 让 `declined` 打出错误码，并记下在哪一步返回，这是目前第一个挡着的地方，接上后能不能顺利解码还不知道；② 查音游里提速为什么反复；③ 改 `go.sh` 的三个小毛病（见 5.161），再补 C7。
> - **v2.1.2 的改动与发布记录**（5.159、5.160；提交 `8ab3c09e`，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v2.1.2/iDroid-v2.1.2-8ab3c09e.apk)，任务单 `tools/xring-ksu-module/V2.1.2_TASKS.md`）：H.264 解码器标明硬件并加会话记录；触摸提速分“全速 0.4 秒、之后半速、连续 5 秒放手”，不再压低系统自己的下限（模块 v1.24）；`go.sh` 会核对录的软件。iCloud 云盘补丁已撤掉。测试文件都在仓库里，不另发压缩包。
> - **v2.1.1 真机已测（5.158）**：视频没有用上硬件解码（登记成功，解码芯片没有动）；小红书关掉触摸提速少约 0.8 W；音游数据不能下结论；返回手势在小红书成功、在 iOS 设置（分栏页面）不成功，`iDroidBack` 0 行。发布记录：提交 `6fe898d3`，构建 `52955306797`，内核云端测试 `52955309811`，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v2.1.1/iDroid-v2.1.1-6fe898d3.apk)，SHA-256 `224402e2e0226c50c8fefb321ee6dcf4b0e2ceff7d9f43efd0f0d87edcb7c031`，证书同前，模块仍用 v1.23。
> - **5.158 留下的问题**（前两项已在 5.159 动手）：先查 `videocodecd` 为什么没走安卓解码器；再调触摸提速的显卡下限（连续点按时不会及时释放）；返回手势先确认导航方式和分栏页面的真实行为。背景见 5.156、5.157。4 个空白图标不是缓存问题，继续查。之后的重点仍是“按下到第一张画面要 55–75 毫秒”。
> - **v2.1.0“iOS 模式”第一步，真机主要功能通过**（5.154；设计见 5.152、5.153），提交 `344d484e`，构建 `52930167189`，内核云端测试 `52930169638`（`local` 通过，`checks` 只剩 10 个已知旧失败），[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v2.1.0/iDroid-v2.1.0-344d484e.apk)，SHA-256 `2fe31555668fd7646017732ae7c4dbd9b10f227f7181ccd97453229b400820a5`，证书同前。反重力复核两轮、Astra 一轮，成立的都已并入。配模块 v1.23：应用被安卓结束时 iOS 不再跟着死，回来直接接上；离开 30 秒后 iOS 放慢；图标自动重建一次。任务单 `tools/xring-ksu-module/V2.1.0_TASKS.md`。
> - **v2.0.11 已测完**（5.151）：换核成功（81 次 0 失败），但流畅度和不换核没有可测出的差别。**不要再调处理器。** 已提交、未出包：停用崩溃循环的 `lskdP7d`、Duo 升级后自动重建一次图标，已随 v2.1.0 出包。
> - 发布记录：v2.0.11 提交 `56176df8`，构建 `52916923128`，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v2.0.11/iDroid-v2.0.11-56176df8.apk)，SHA-256 `06d3f66fd6b30febf05eef1aa5e7b92d2e06c36175f2a815747e2865ff733a95`。
> - 账号插件占内存：小鱼已查，见 5.152，只是处理大软件时的一阵子，新版也没改善，不动。
> - 跳过不测：**v2.0.10**（已发布，提交 `0618eeab`，构建 `52915550684`），归还快核的约定有漏洞，被 v2.0.11 取代。
> - 跳过不测：**v2.0.9**（已发布，提交 `d3d13beb`，构建 `52913945467`，SHA-256 `ed366364…8ae472d`），还原快核的消息丢了就不会再还，被 v2.0.10 取代。
> - 上一版：**v2.0.8（A 组测过后停止；合成器生效，软件主线程没有生效）**，提交 `f5b5f023`，构建 `52905006247`，内核云端测试 `52905008355`，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v2.0.8/iDroid-v2.0.8-f5b5f023.apk)，SHA-256 `8e95ba70b7c2b5b31a980b012495166988bdeef76469485eea7170dd57037b54`，签名同 v2.0.7：v2.0.7 加上 Astra 复核的修正（内屏的合成线程也被照顾、恢复失败会重试、不缩短软件启动时的照顾、验收分开查软件和合成器），见 5.145，任务单 `V2.0.8_TASKS.md`。模块仍用 v1.19。
> - 跳过不测：**v2.0.7（已发布，被 v2.0.8 取代）**，提交 `6fdc0f0c`，构建 `52902832692`，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v2.0.7/iDroid-v2.0.7-6fdc0f0c.apk)，SHA-256 `4115dd46d15bbfbb10f51140d995e3ee7a479102ded3654123ceb74e41e5ae8c`，签名同 v2.0.6，内核云端测试 `52902834977`：对付“软件里上下滑动卡”。原因已证实：卡的那一下是软件主线程在中核上连续排版 14–80 毫秒，而两个超大核三分之二时间闲着。现在触摸后 2.5 秒内前台软件主线程用超大核、合成器不落小核（关闭 `--no-frame-cores`）；另含上游 `e3ce045b`、`140895de`。模块不用换（v1.19）。见 5.143、5.144，任务单已改名为 `V2.0.8_TASKS.md`。
> - 上一版（真机已测，用户说“开关和左右滑已比较流畅，上下滑仍卡，发烫好一些”，见 5.143）：**v2.0.6**，提交 `13803ce7`，构建 `52890330098`，云端内核测试 `52890276818` 通过，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v2.0.6/iDroid-v2.0.6-13803ce7.apk)，SHA-256 `7c410658…2841aa7`，签名同 v2.0.5：v2.0.5 加上反重力复核的修正（首次启动不再绕过内存门槛、放手线提高），并入上游的开机排队、流量 DNS、网页引擎内存上限（上游已看到 `cc0b1a37`），模块 v1.19，见 5.140。任务单 `tools/xring-ksu-module/V2.0.6_TASKS.md`，验收 `check_v2.0.6.sh`。
> - 下一大版本方向：v2.1.0“iOS 模式”，三方意见已核实，取舍见 5.142，**第一步已出包**。上游已到 `6e2bb756`，v2.1.1 动手前已看到 `ba5bdf6f`。
> - 跳过不测：**v2.0.5（已发布，被 v2.0.6 取代）**（提交 `e81a1e7a`，构建 `52888034576`，[下载](https://github.com/1209273749fs-ui/iDroid/releases/tag/xring-v2.0.5)，SHA-256 `03c09cb4d56d993b418bb424a6ffcdc4a86955271a25c4f9274a589e116eea42`，证书 `de6b9aa2…`；内核云端测试 `52888037340` 的 `local` 全部通过，`checks` 只剩 10 个已知旧失败）：用模块 v1.18 把被最多进程共用的 iOS 公共库页钉在内存里（最多 384 MiB），省掉 `kswapd0` 刚启动时 15 秒/20 秒的处理器时间，外加上游 12 项。关闭：`echo 0 > /data/adb/idroid-hold-mib`。见 5.139，复核题在末尾。
> - 上一版（真机已测，用户说“体感又变高了”，没有再被杀，见 5.138）：**v2.0.4（真机已测）**（提交 `a4e5834c`，构建 `52838317253`，[下载](https://github.com/1209273749fs-ui/iDroid/releases/tag/xring-v2.0.4)，SHA-256 `b8061f8afcd2fa3c0373cc38bbe4b3856c8c56152659892f2449c0db2825538c`，证书 `de6b9aa2…`；内核云端测试 `52836683981`（`16ca8e55`，之后内核没有再改）的 `local` 全部通过）：含 v2.0.3 全部内容，再加反重力复核提出的两项：壁纸、小组件进程内互相推优先级也不能插队；显存备用池在内存紧张且静置 45 秒后慢慢还到 1.1 GiB（关闭：`IDROID_SLABS_CALM=0`）。用户要求并进这一版，见 5.136。模块 v1.17。Astra 的复核已并入（5.137）。
> - 跳过不测：**v2.0.3（已发布，被 v2.0.4 取代，流畅度没有测过）**（提交 `562c469f`，构建 `52830829873`，[下载](https://github.com/1209273749fs-ui/iDroid/releases/tag/xring-v2.0.3)，SHA-256 `eba9481e01a8712d5ce39e85e0c61b5ab68704061331f20561838a97b762cef7`，证书 `de6b9aa2…`）：针对用户报的两个卡顿。刚启动时壁纸、小组件扩展给桌面让路（关闭：`--no-snapshots-behind`）；手指碰屏幕时抬高显卡最低频率（用户已同意，有文件 `/data/adb/idroid-gpu-touch` 才生效）；模块 **v1.16** 不再把 `swappiness` 压到 10（保持系统的 60）；v1.15 打开的多代 LRU **已撤**，因为 iDroid 两次被内核 OOM 杀掉（5.135），因为刚启动时 21% 的处理器时间花在腾内存上（5.133，复核后的修正见 5.134，退回：`/data/adb/idroid-old-reclaim`）。退出相册闪的黑条判断为上一个软件的卡片，不用修。原因、数据和四道复核题见 [5.132](./DEVELOPMENT_LOG.md)，任务单已并入 V2.0.4。下一步：等真机结果，用新的函数常量记录决定“读回屏幕”和 6–7 毫秒怪分段怎么改。
> - 上一版 **v2.0.2（真机已测，有效：每帧延迟一半由 9 毫秒降到 4 毫秒，用户说“第一次觉得真得变顺畅了”）**：发现画布压缩自 12-27 同步上游后一直被关，已重新打开（关闭：`M2V_COMPRESS_COLORS=0`），见 [5.131](./DEVELOPMENT_LOG.md)。模块用 v1.12，提交 `f3452324`，构建 `52813252136`，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v2.0.2/iDroid-v2.0.2-f3452324.apk)，SHA-256 `f0a72879bf98124648ace91f6ed675cf4e54341372a6a2f25ed1c7794d135d68`，签名同前，任务单 `tools/xring-ksu-module/V2.0.2_TASKS.md`，复核题在 5.131 末尾。上一版 v2.0.1 见下面那一条。
> - **用户长期要求（2026-12-30 再次强调）**：每一版都做当下能做的最大改动，不要温吞地一次改一点。证据指向的多项改动合成一包，附开关或退回版本；过头了再往回调。帧率不能拿来换功耗，“禁止”清单仍然有效。
> - **动手做新版本之前，先看上游（用户 2026-12-30 定的规矩，所有助手都要遵守）**：避免重复造轮子。看完更新下面的“已看到”，要搬的和不搬的都写明理由。
>   - 命令：`git fetch https://github.com/tiann/iDroid.git main && git log --no-merges --oneline <已看到的提交>..FETCH_HEAD`
>   - **已看到：`47068de0`（2026-12-31）**，清单见开发日志 5.123、5.124、5.139、5.144、5.145、5.147、5.148、5.152。挑着搬，不要整个合并；搬之前先查我们是不是已有同等修法。
>   - 另一个 Duo 分支 `shuwxn/DuoPanel` 已看到 `57d5523`：高帧主要靠把画布压到 300 万像素以内，不可取；只有 `--adaptive-phase` 值得下一版试，见 5.125。
> - 过程与理由：开发日志 5.100–5.110（**5.110 末尾是 Astra 这轮的只读任务**，反重力暂时没有额度）；待测步骤：`tools/xring-ksu-module/V106_TASKS.md`；详细状态：本文第 4 节里搜“最新，先看这里”。
> - **先复核，后发布（用户 2026-12-31 要求，所有助手遵守）**：代码写完、推送之后，**先**把复核提示词交给用户转给 Astra 和反重力，**暂不打安装包**；收到意见、核实并改完，再打包发布。没有额度的一方可以跳过，要说明。v2.1.1 是先发布后复核，用户指出顺序不对。
> - **测试脚本要快、要傻瓜化（用户 2026-12-31 要求）**：以 `tools/xring-ksu-module/go.sh` 为模板：整套只有一条命令，每次只说下一件事，写到点哪个图标；不离开 iDroid，不用安卓的返回和桌面键；轮到用户时打开 **iOS 里的**备忘录（不是小米便签）并震动，结束也一样。功率一录就知道，不要让用户等凉、等 5 分钟；能实时切换的开关就不要重新打开 iDroid。
> - **测试任务单的写法（用户 2026-12-30 要求）**：写得具体，每项要有原始证据，配自动验收脚本；必须全套做完才能下结论，没做写“没测”，不许推测或编造。以 `V106_TASKS.md`、`step.sh`、`check_v106.sh`（都在 `tools/xring-ksu-module/`）为模板。收到结果先看 `check.txt`，再用原始日志复核。
> - **当前版本是 v2.0.1（最新，先看这里，`尚未验证`）**：已出包，提交 `dba352bf`，构建 `52776947468`，[下载](https://github.com/1209273749fs-ui/iDroid/releases/tag/xring-v2.0.1)，SHA-256 `1dca213cb674b1f88021b08028faaf8aadb16f13ff4fc02377b0f1d82806a566`；真机已测：没有画错，但**数据没有改善**。原因：模块的显卡提速一次也没跑起来，而开关软件时显卡全程满载。模块 v1.10 修好后真机证实有效（一半帧的延迟 21 → 11 毫秒）；持续顶住核心时钟后到 5 毫秒；再抬公共时钟反而变慢，已证伪。**模块定型为 v1.12，调频到此为止**；显卡开销已用 `gpu-cost` 量完，据此做了 v2.0.2，见 [5.126–5.130](./DEVELOPMENT_LOG.md)（5.130 是 UniXNU、SukiDroid 四个仓库的结论，不用再查）。查清 v109、v2.0 的“合并绘制”为什么一次也没生效（带临时画布的一律被挡），两层都改好；另让系统动画先用显卡、应用排后面；模块在开关软件的 1.5 秒内抬高显卡最低频率（用户已同意，只限这一处）。关闭开关：`RVG_FUSE=0`、`M2V_JOIN_SCRATCH=0`、`M2V_DISPLAY_FIRST=0`。反重力已复核，4 条问题都已在出包前修好（临时画布要先清零那条会真的画错）。见 [5.124](./DEVELOPMENT_LOG.md) 末尾；任务单 `tools/xring-ksu-module/V2.0.1_TASKS.md`。
> - **上一版 v2.0（真机已测：没有画错，用户觉得“差不多一样卡”，合并 0 次；即原来的 v110，改名后没有 v110 安装包，以后依次 v2.0.1、v2.0.2）**：v109 真机结果说明两处判断错了，v2.0 都改了：Duo 画面排队改回最多 3 帧（不限时延迟会涨到 100–300 毫秒）；整屏绘制的合并在 v109 一次也没生效，现在对“边收边画”的命令也起作用。见 [5.120、5.121](./DEVELOPMENT_LOG.md)，任务单 `tools/xring-ksu-module/V2.0_TASKS.md`。**已发布，待真机**：`3f1cf275`，云端 `52748445398`，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v2.0/iDroid-v2.0-3f1cf275.apk)，SHA-256 `a86834f4…1e22180c`，签名同前。**比较流畅度看每帧延迟（`--log frames`），不要再看“准时率”。** 安装包已发布，没有发布前不要让用户安装。
> - **v109（真机已测：没有画错，用户觉得“差不多”，越用越卡）**：含 v108 全部内容（**v108 没有发布，不要找它**），新增“把一帧里被打断的整屏绘制合成一口气画完”，关掉用 `RVG_FUSE=0`。原理和验证见 [5.118](./DEVELOPMENT_LOG.md)，Astra 的复核已处理完，见 5.119；**已发布，待真机**：`d7b00523`，云端 `52728010666`，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v109/iDroid-v109-d7b00523.apk)，SHA-256 `d88ff776…61b0939a`；任务单 `tools/xring-ksu-module/V109_TASKS.md`，验收 `check_v109.sh`。5.117 的“46%”偏高，已更正。
> - **上一个真机测过的是 v107**，含 v106 全部内容，修正 v106 自己带来的动画卡顿，并合入上游 12-30 的 25 项（到 `da0407b6`），见 [5.113](./DEVELOPMENT_LOG.md)；任务单 `tools/xring-ksu-module/V107_TASKS.md`。[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v107/iDroid-v107-71f0ccf6.apk)，SHA-256 `4b1e7ade…a3055b2`，签名同前；云端内核测试通过，`checks` 仍是原有 10 项旧失败。（**Release 目前仍是草稿，直链打不开**：构建显示成功，但发布步骤没把它转为公开，原因未查明。Claude 的会话无权修改 Release，需要仓库主人在发布页点 Publish；安装包已直接发给用户。以后出包后要查 `draft`。）`尚未在真机验证`。
> - **上一版 v106（真机已测：功能通过，动画仍很卡）**，含 v103–v105 的全部内容，另加后台服务唤醒修复、H.264 绿屏修复等，见 [5.112](./DEVELOPMENT_LOG.md)。**v103、v104、v105 都不要安装测试。** `尚未在真机验证`。
> - **云端内核测试（`52695812880`，`f0674633`）全部通过**，“临时提级”和“提级时目标退出”两条是第一次真正跑到（以前因权限被跳过，见 5.111）。看测试结果时要找每条测试自己的输出行，不能只看总状态。
> - **安装包构建期间不要推送 `.github/workflows/` 的改动**。v105（`52694139479`）编译成功，但 `xring-release` 建标签时报 403 `Resource not accessible by integration`。当时构建中途推送过 `test.yml` 的改动（`f0674633`）；以前成功的几次没有这种情况。推断是 GitHub 不让构建令牌给工作流文件与分支现状不同的提交建标签，`尚未证实`。安装包本身仍在该次运行的附件里。
> - **v106 已发布，待真机**：`33a1de59`，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v106/iDroid-v106-33a1de59.apk)，SHA-256 `6ebf84c2…88b69d9`，签名与 v102 相同。云端 `52697902019`：`local`（内核测试）通过，`checks` 仍是原有 10 个报错，`guest`（iOS 端程序）没有跑。任务单 `tools/xring-ksu-module/V106_TASKS.md`，S11 是账号插件状态。卡顿、绿屏、账号的效果 `尚未验证`。
> - **v108（并入 v109，没有单独出包）**：显卡接力线程实时优先级、350 毫秒闸门、模糊材质、模块 v1.8。逐条核对见 [5.114](./DEVELOPMENT_LOG.md)，两边复核已完成，修正见 5.115；`a69a998b` 云端测试已通过（运行 52710856451，`checks` 仍是原有 10 项旧失败）。v107 真机结果已回（用户：“差不多，还是十分卡顿”），据此又修了显存池来回申请归还、去掉 Duo 的排队上限，见 [5.116](./DEVELOPMENT_LOG.md)。云端测试已通过（仍是那 10 项旧失败）。随后又加进：显卡库按玄戒 O3 编译、按门铃的线程直接转手创建和销毁、回收线程攒一帧再干。Astra 第二轮复核已处理（5.116）。**v109 主线改为合并整屏画面段**（占显卡 46%，零拷贝只占 7%），等 v108 测试里的 S08 录制，见 5.117。**v108 正在出包**（第一次的运行 `52718962060` 已取消，以 Actions 里最新一次为准），任务单 `tools/xring-ksu-module/V108_TASKS.md`（A/B/A 对照），全部 `尚未验证`。
> - 分工：Claude 改代码和构建；Astra 只读复核；反重力只读调查；小鱼（DeepSeek）真机测试。没有分到任务时，不要改代码或触发构建。

---

## 1. 项目终极目标与用户背景

换助手时可复制 [接手提示词](XRING_AGENT_PROMPT.md)。

- **用户背景**：非编程背景用户，使用通俗语言描述体验；**所有回复必须用简体中文大白话说明（做了什么 / 为什么做 / 有什么证据 / 结果如何 / 下一步）**，避免空洞术语。
- **终极目标**：在 **小米 18 Fold（玄戒 O3）** 上深度适配并优化 **iPhone Duo（`iPhone19,4` / `V68AP` / iOS 27.2.1 `24B91034`）**，做到高流畅、低发热、低功耗、核心功能完整（内外屏折叠、触控、前后摄拍照/录像、墙纸、Wi-Fi/音频等）。
- **仓库与分支**：
  - GitHub 仓库：`1209273749fs-ui/iDroid`（本地 remote 名 `myfork`，上游为 `tiann/iDroid`）
  - 工作分支：`iphone-duo-xring`
  - 永久签名密钥：已存入 GitHub Actions Secret `ANDROID_KEYSTORE`，因此每次 CI 构建的 APK **均支持直接覆盖安装，无需重下 12.5 GB IPSW**。
  - 产物命名规则（自 `v20` 起）：读取根目录 [`XRING_VERSION`](./XRING_VERSION)，自动打包为 `iDroid-v20-<shortsha>.zip` / `.apk`。

---

## 2. 宿主与 Guest 硬件指纹（全部真机实测确认）

| 项目 | 实测参数 |
| :--- | :--- |
| **宿主手机 / 代号** | 小米 18 Fold / `lhasa`（`2608BPX34C`） |
| **宿主系统 / 内核** | Android 17 (SDK 37) / HyperOS OS4.0 / Linux `6.18.21-android17-5` (`aarch64`, 4K 页) |
| **SoC / CPU** | **玄戒 O3**（10 核：`0-3` 4×3.15GHz E，`4-7` 4×3.69GHz P，`8-9` 2×4.36GHz Prime；**缺少硬件 `FEAT_CSSC` / `FEAT_PAuth_LR` / `FEAT_CPA`**） |
| **GPU / Vulkan** | **Mali-G2-Ultra-NX MC16**，`v1.r56p0-15bet0`，`drvID=9` (`VK_DRIVER_ID_ARM_PROPRIETARY`) |
| **GPU 内存特性** | `heap0=15104 MiB`, `heap1=1432 MiB`; `Private=mt8`, `Shared=mt12/mt14(HOST_CACHED)`; `VK_EXT_external_memory_host=true` (`align=4096`); **`VK_EXT_attachment_feedback_loop_layout=false`**; `DRM_FORMAT_MOD_LINEAR` + `HOST_ALLOCATION_EXT` 在 `mt=12` 上经实机探针证实 `UNDEFINED→GENERAL` **5/5 完整保留像素** |
| **物理屏幕与相机** | 早期记录折叠外屏 `1080×2520`（待复核），本次原厂相机双屏模式外屏 `1168×1712`（`min<1500`），展开内屏 `2364×1672`（`min>=1500`）；后摄全部 `SENSOR_ORIENTATION=90`，前摄全部 `SENSOR_ORIENTATION=270` |
| **内存与 Root** | 16 GB RAM（`MemTotal=15.00 GB`）+ 16 GB ZRAM；临时 KernelSU Root + Termux；已常驻自研轻守护 `idroid-boostd v1.2`（`/data/adb/idroid-xring-boost/`） |
| **Guest 固件** | **iPhone Duo**（`iPhone19,4` / `V68AP` / iOS 27.2.1 `24B91034`，外屏 `1398×2034`，内屏 `2007×2853`；共享缓存 `dyld_shared_cache_arm64e_x1`，UUID `fc6d6d5139133c879f9daff2afe3e936`） |

---

## 3. 全版本迭代总表（`v1` → `v90`）

| 版本 | 核心 Commit | CI Run ID | 核心改动 | 真机实测结果与状态 |
| :--- | :--- | :--- | :--- | :--- |
| **v1–v3** | `a849e6e`..`f26f48e` | `51298583725`..`51376702161` | 接入 `iPhone Duo (V68AP)` 机型配置、固定签名、适配 `dyld_shared_cache_arm64e_x1` 与基础指令集兼容 | 解决解压/签名/安装流程，定位启动崩溃点（`als` / `b3a8` / 缺失 ISA） |
| **v4–v5** | `42b1079`..`e66f73e` | `51450034196`..`51465764755` | 移除 `V68AP` `als` 节点止住 `backboardd` 崩溃；支持 2 平面 `b3a8` 帧缓冲；设置外屏 `1398×2034` / 内屏 `2007×2853`；禁 Mali `COMPOSER_OVERLAY` | 仍黑屏（定位到未上报活跃显示切换与触摸路由）；同时证伪 PanVK（见 `FAILED_ATTEMPTS.md` #1） |
| **v6** | `3f9ef5a`..`ffa0f2d` | `51496843440`..`51515163742` | 修复展开态 `display_power` / `swap.display` / `touchscreen2` 路由；去掉 `dispext0/dispext1` 提速启动 | **首次点亮 iPhone Duo 内屏桌面，比例正确**，但触控无响应、极烫、启动慢 |
| **v7** | `8b80186`..`b2d104c` | `51538660031`..`51550562112` | 重写 `FEAT_CSSC` 孤岛、修复 `PAuth_LR/CPA` 竞态、修正 `grade_cputype` 与 `csstore` 缓存、调优 Jetsam | **首次实现可流畅滑动与打开系统应用（设置/日历/时钟）**；但液态玻璃/小组件黑角、资源库黑背景、极烫 |
| **v8** | `307b3b7` / `16338de` | `51591185312` | 适配 Mali-G2 分离式内存类型（`mt=8/14`）、开启 GPU RenderBox 液态玻璃、修复上滑回桌面手势、修补 `corecrypto` CSSC 陷阱 | **液态玻璃、资源库背景、天气定位全部正常**；CSSC 陷阱风暴归 0；但出现左半屏 27% 闪烁与严重发热 |
| **v9 / v10** | `58191a2` / `b5eddc3` | `51608223803` | 修复 `reims-vgpu` 中 XR10 (`550`) 平面步长 4B→2B Bug；调整 Duo Jetsam；部署 `idroid-boostd v1.0` | **左半屏闪烁归 0，命令缓冲失败 `5,549→0`**，中位帧时 `12.55→2.60 ms`；但仍烫，实测查出 `rt-imports-refused=100%`（194 GB 影子拷贝） |
| **Boost v1.1–1.2** | `60fb8bb` / `6bab96a` | 脚本热更 | 移除导致 9s 卡死的 `drop_caches` 与 `uclamp.min`；加入实时电池瓦数/温度/精确 `iOS:<进程名>` Top-8 采样 | 彻底消除切控制中心卡顿；实锤 `iOS:trustd (102%)` 等 12.7W 发热元凶 |
| **v11 / v11b** | `48a3d85` | `51694008177` | 真机 Vulkan 探针后打通 Mali-G2 `mt=14` 零拷贝主机内存导入；补全 V68 前摄预设 | **`rt-imports-refused` `1,173→0`，CPU 影子比对 `194 GB→0 B`，`p90` `51.2→6.3 ms`，Jetsam `0`** |
| **v12** | `8e36266` | `51769537102` | 单点优化：`kernel/isa_compat.cpp` 对 `libcorecrypto.dylib` 已执行 `PAuth_LR/CPA` 位置做 COW 原地补丁 | **`iOS:trustd` 彻底消失（<2%），常规功耗 `9.9–12.7W → 2.5–4.5W`，裸机退出 `42–43°C`** |
| **v13 / v13b** | `b91c457` | `51776385749` | 真机线性纹理读回探针后改用 `mt=12` 实现缓冲区+线性纹理双零拷贝；裁剪 V68 无效 H16 相机进程 | **导入纹理拷贝暴降 200×；裸机日常 `1.4–2.1W / 39–44°C`，活跃 `44.6 fps`（峰值 `61.4 fps`），`kswapd0=0%`** |
| **v14** | `56a3765` | `51783204100` | 真机验证 `UNDEFINED→GENERAL` 像素保留（5/5），实现 `metal2vulkan` `Keep::Direct`；修复 fork 陷阱计数继承 | **`rt-restoring-makes` `1,004→0`，`2.53 s` 同步卡死→`0 ns`，导入贴图 `100.0%` 零拷贝，`fps p10` `+19.3%`** |
| **v15** | `0dc9672` | `51799600606` | X-Ray 查明 V68 共享缓存内置 `ISP.mediacapture`；`duo-2` 原地改写路径为 `iDr.mediacapture` 绕过缓存 | **重大突破**：首次加载驱动并申请 `2670×1878` 画布，暴露出 `'&8f0'` 压缩格式被拒 |
| **v16** | `73acfbd` | `51813689504` | `iosurface.cpp` 归一 `'&8f0'→'420f'`；加 `open_camera` 日志；`duo-3` 补丁 `PhotosFormats` 图层栈 `'hvc1'→'jpeg'` | **前置相机首次出画面并可真实拍照存相册！** 外屏实测 **`54–60 fps / 3.0–3.6 ms`**；暴露后置未拉起与方向偏移 |
| **v17** | `949a7bf` | `51820464554` | 剥离 V68 后置 19 个 H18 ISP 专属键、Duo 单摄后置；按小米 18 Fold 实测 `mount=90/270` 补偿内外屏方向 | **后置相机首次出图并拍照存相册，外屏前置完全摆正！** 确认内屏前后摄恰差 `180°` |
| **v18** | `dce8a3f` | `51858717753` | 精确修正全 4 态方向（外前 `0°`、外后 `0°`、内前 `270°`、内后 `90°`）并锁单流 `sentDuoInner` | **内外屏前后摄全 4 态方向完全摆正，录像成片可正常播放！** 暴露录像取景器 `'&8v0'` 被拒 + 折叠瞬闪横屏 |
| **v19** | `d54434e` | `51861259803` | `iosurface.cpp` 归一 `'&8v0'→'420v'` 解冻录像取景器；`PanelView.java` 修复折叠过渡窗口瞬闪横屏 | **已真机验证**：录像取景器恢复实时画面，桌面折叠不再闪横屏！ |
| **v20** | `f55a87d` | `51866258643` | **单变量实验**：`registry.go` 设 Duo `arm-io/soc-generation="H10\0"`（`duo-6`）+ 移植 V68 `QuartzCore` P3 位补丁 `0x184363F0C`（`duo-4`）；启用 `iDroid-v20-<sha>` 版本命名 | **已实机验证（证实 BGRA 收益，但 H10 有严重副作用）**：`SwapEnd` 成功 100% 切 `BGRA`，首分钟 `rt-fills` 仅 `625 MiB`、GPU 忙时降 3×；但 `H10` 导致前置相机黑屏 + **204 次 PosterBoard 死循环（11.4W / 87°C）**（已记入 `FAILED_ATTEMPTS.md` #8） |
| **v21** | `311236b` | `51870203351` | **定点修复 v20 副作用 + 墙纸保存**：恢复 Duo 原生 `H19`（`duo-7`）；V68 `QuartzCore` 补丁 `0x1842D85B4` + `0x1842D809C` 保留单平面 `BGRA`；`PRSCodableImage` (`0x1C5546904`) & `PFParallaxAssetResource` (`0x1B39DD7A8`) 改 `UTTypePNG`（`duo-5`） | **已实机验证（大幅降温 + 照片墙纸打通）**：裸机功耗 `11.4W → 1.7–4.3W`、电池 `47.6°C → 36.8°C`（`-10.8°C`）；照片首次可设墙纸；暴露「添加新墙纸」触发 Mali-G2 `TRANSLATION_FAULT` (`VK_ERROR_DEVICE_LOST`) 假死与 `69.9 GB` `rt-over-copy` |
| **v22** | `ffd3e92` | `51885826899` | `metal2vulkan-runtime`：① `submit.rs` + `memory.rs` 增加 `Work::submitted_progress` 延后释放 Mali-G2 `HostMemory` 导入块；② `texture.rs` 尝试放开 `DRM_FORMAT_MOD_LINEAR` + `COLOR_ATTACHMENT` | **已实机验证（假死归 0 + 外屏满帧，但线性渲染目标损 AFBC）**：**`VK_ERROR_DEVICE_LOST` `9,064 → 0`**！整局进程退出仅 `6` 次；前后摄全正常、设置里可直接设墙纸不卡死；**外屏稳定 `57.8–60.4 fps`**。但放开线性 `COLOR_ATTACHMENT` 丧失 AFBC 致 `rt-shared-flushed` 涨到 `388.9 GB`（已记入 `FAILED_ATTEMPTS.md` #9） |
| **v23** | `e20f435` | `51890194289` | ① 撤回 `texture.rs` 线性 `COLOR_ATTACHMENT` 恢复 Mali AFBC（保留 `submitted_progress`）；② 尝试将 `identity.go` `panels2` 改为 `1668×2370`（`duo-8`）；③ `CameraYuv.copyFitted` + `CameraLink` 实时折叠摆正；④ 全链路解锁 Duo 蓝牙 | **已实机验证（AFBC 恢复大胜，但仅改 `panels2` 致画布失配）**：AFBC 恢复后内屏在 `2007×2853` 下即跑到 **`51–56 fps`**、`rt-shared-flushed` `388.9 GB → 7.9 GB`、`VK_ERROR_DEVICE_LOST = 0`、开机后回落 `3.9W`、`discovery.sock` 创建成功；但因 V68AP `WindowServer` 仍固定分配 `2007×2853` `IOSurface`，仅改 `panels2=1668×2370` 导致图标右偏且触控失灵（已记入 `FAILED_ATTEMPTS.md` #10） |
| **v24** | `8d73def` | `51897444514` | **恢复内屏比例与触控**：将 `identity.go` `panels2[duoDevice]` 恢复 `{2007, 2853}`（`duo-9`），完整保留 `v23` 的 Mali AFBC 恢复、零 `DEVICE_LOST`、相机折叠实时摆正与蓝牙开关解锁 | **已实机验证**：屏幕比例与触控完全恢复；**相机折叠/展开自动摆正成功**（外屏相机稳跑 `58–59 fps`，仅切换瞬间顿约 1 秒）；电池温度降至 **`37.6–38.7°C`**、待机功耗 **`1.3W`**、`VK_ERROR_DEVICE_LOST = 0`；外屏 **`59.8–60.4 fps` (`1.8–2.3 ms`)**；内屏仍偏卡（`28–52 fps` + `30–70 ms` 尖峰）；**设置→蓝牙开关已可拨绿**，但几秒后自动变灰关闭（探针证实安卓蓝牙权限与开关均正常，且 `V68AP` `bluetoothd` 含 `AppleOLYHAL`/`BT_HCI_TRANSPORT` 但无 `Koa`） |
| **v25** | `010e057` | `51900963279` | **放大镜广色域映射 + 内屏触控抢核 + Duo 硬解视频 + 蓝牙 HCI 透视**：① `reims-vgpu` 映射 `P3_D65`/`DCI_P3`→`BT.709`；② Duo 开启 `--home-cores`；③ Duo 放行 `VideoDecoderLink`；④ 蓝牙增加有界 HCI 日志 | **已实机验证（精准暴露三大深层根因）**：① 放大镜常态预览仍黑屏、点拍摄能出真实静态照片，日志实锤 `rt-unbuilt-iosurface-texture: 23`（预编译 `v0.12.0` Guest Bundle 仍发 `SurfaceMatrix::Other`）+ `Magnifier: IOSurface create refused (no layout): 122880x1 'L008' off 0x78000 size 0x1e000`；② **查出内屏长期卡顿的双屏核心 Bug**：`kernel/iokit.cpp` 的 `g_frame_info` 是单屏全局单例，展开后 `disp0` 关屏时把 `dispsec`（内屏）的垂直同步/帧时队列一并关停，导致内屏计时器完全脱轨且日志里仍停在 `120 Hz (budget 6.25 ms)` 与 60 fps 上限硬打架；③ **查出刚进桌面左半边小组件空白根因**：`PanelLink` 建连后未补发折叠角 `HINGE`，`backboardd` 启动先读到 `hinge_default(0.0°)` 误按折叠外屏初始化，再被 `179°` 强切内屏，导致左半屏 Today 小组件未触发首绘直到手滑；④ 蓝牙本轮未拨动开关，未触发 `bluetooth:` 日志 |
| **v26** | `0ddd9fc` | `51905323037` | **根治内屏双屏帧同步脱轨 + 开机左半屏小组件空白 + 放大镜预览黑屏双因**：① `kernel/iokit.cpp` 将 `g_frame_info` 彻底重构为**双屏独立 `g_frame_info[2]`** + `g_swap_display[64]` 按 `swap_id` 精准路由，外屏关屏不再杀掉内屏 VSync/FramePace/FramePhase；② `MotionSensors.java` + `PanelLink.java` 在建连握手即补发真实折叠角 `seedHinge()`（未出传感器前按展开屏物理宽度兜底 `180°`），消除开机 `0°→179°` 误切换；③ `reims-vgpu` (`buffer.rs`) 在宿主侧将 `SurfaceMatrix::Other`/`Smpte240M1995` 兜底映射 `BT.601`（对齐上游 M5 实测并兼容预编译 Bundle），并在 `Unbuilt::IosurfaceTexture` 加前 8 次精确格式日志；④ `kernel/iosurface.cpp` 兼容非平面表面传入 `offset + 像素数据大小` 的 `alloc_size`（放行放大镜 `122880×1 L008 off=0x78000 size=0x1e000`）并补单测 | **`尚未验证`**（已被 `v27` 完整包含并进一步升级） |
| **v27** | `fef0d4c` | `51916871285` | **精准合体版（吸收上游 PR `#4928`/`#5020`/`#4927` 与 `zygame/iDroid_o3` Duo 蓝牙/预热发现，完整保留本支相机/墙纸/BGRA/corecrypto 成果）**：① `metal2vulkan` 移植上游 **PR `#4928`**（MMMHT/weishu）：Mali-G2 无 `feedback_loop` 时启用片上直读 **`VK_EXT_shader_tile_image`** 动态渲染（`RUNTIME_VERSION` 2661→2662）；② `metal2vulkan` 移植上游 **PR `#5020`**（Arlia Étoile）：Arm 私有驱动每 64 次动态渲染自动释放命令池视图缓存；③ 移植上游 **PR `#4927`**（MMMHT）：`MainActivity`/`PanelView`/`display.c`/`DisplayRefreshFilter`/`FrameHint::notify_resume`/`home_cores` 抬手续期；④ `kernel/bluetooth.cpp` + `main.cpp` 接入 Duo `24B91034` 专属 3 条 H4 初始化指令（`0xfc06→0xff0b→0xfe44`）+ `logf()` 诊断；⑤ `tools/fwprep/cache.go`（`duo-6`）跳过 `FigCapturePreloadShaders`（`0x1B074E658` NOP）+ `launchd.go`（`p1-2-v39`）禁用 `com.apple.ap.promotedcontentd` | **已实机验证（`/tmp/idroid-logs-v27`）**：① **温控功耗大幅胜利**：`#4928` 成功激活（`rt-attachment-in-place-reads=185,991`、`VK_ERROR_DEVICE_LOST=0`），电池温度从 `v25` 的 `40.8°C` 骤降至 **`33.9→36.6°C`**，CPU8 `49°C` / GPU `47–49°C`，活跃功耗 **`3.1–4.6W`**；② `v26` `seedHinge()` 生效（`hinge #1 deg=178.0`，零误切）且放大镜 `122880×1 L008` 拒绝归零；③ **精准锁定三大剩余根因**：(a) **放大镜黑屏残余**：`reims-vgpu` 诊断抓到 `ostype="|8f0" (0x7c386630)`（苹果有损压缩 420f，未在 `compress_normalize` 归一化）致 `rt-unbuilt-iosurface-texture=9` / `251` 次命令缓冲拒绝；(b) **Duo 蓝牙 13 次重启循环**：`0xfc06→0xff0b→0xfe44→0x0c03→0x1001..0x1004` 全部成功，但随后 18 条厂商指令（`0xfff8..0xfd10..0xfd73(0)`）返回 `status=1`，紧接 `0xfd73(0)` 后 `bluetoothd` 立即关闭并重启 13 次（切忌盲目全回 `status=0` 0 字节，见 `FAILED_ATTEMPTS.md` #11）；(c) **内屏流畅度**：本局因 `RUNTIME_VERSION` 2661→2662 首次启动清缓存重编 `2,394` 条管线（耗时 `28.0s` 转译 + `12.0s` 建管线），稳态下 GPU 中位帧时仅 `2.8–4.6 ms` 但最高止步 `52–59 fps`（仍有 `42,809` 次 `9.72 GB` 任意 UV 模糊影子拷贝），左半屏小组件刚开机仍需滑屏才显出主体 |
| **v28** | `360d9e5` | `51934719834` | **放大镜 `\|8f0` 根治 + 后台冻结/ZRAM 减压/前台回温/冷启动加速全家桶 + Duo 蓝牙 128 步全链路追踪（不改 `RUNTIME_VERSION`，完整保留 `v27` 226.5 MiB 热着色器缓存）**：① `kernel/iosurface.cpp` 归一化 `\|8f0`/`\|8v0` → `420f`/`420v` + 单测；② 移植上游 `#4539`/`#4655`/`#4820`/`#5129`/`#5145`/`#5150`/`#5158`/`#5168`/`#5179`；③ `kernel/bluetooth.cpp` 扩展 Duo 前 2 次会话 128 步全指令与退出点日志 | **已实机验证（`/tmp/idroid-logs-v28`）**：① **放大镜彻底打通**：`command-buffers-failed=0`（`v27` 为 `251`）、`rt-unbuilt-iosurface-texture=0`（`v27` 为 `9`），实机可用；② **热缓存与内存/休眠大见效**：`pipeline-cache-misses` 从 `621 → 18`、管线编译从 `12.0s → 1.18s`（10× 加速），`#5168` 自动回收 `25` 个空闲 `.appex` 扩展，ZRAM 降至 **`5.55 GB`**，关放大镜后功耗立刻回落 **`1.6W`**，内屏活跃中位帧率从 `24.8 → 34.3 fps`（p75 `48.5` / p90 `55.4` / max `60.4`）；③ **蓝牙 128 步彻底水落石出**：`seq=1..25`（3 条 Duo 启动 + 22 条标准 HCI 指令）**100% 全部通过**，紧接 `seq=26..43`（18 条厂商 VSC `0xfff8..0xfd73(0)`）返回 `status=1`，**第 43 条 `0xfd73(0)` 后 `bluetoothd` 未发第 44 条指令、无崩溃报告、直接调用 `exit()` 退出并由 `launchd` 拉起循环**；④ **内屏仍逊于外屏与峰值发热根因锁定**：内屏 `2007×2853`（5.73M 像素 = 小米 18 Fold 物理内屏 `1672×2364` 的 `1.45×`、外屏 `1398×2034` 的 `2.02×`）在 4.5 分钟内产生 `108,158` 次液态玻璃影子拷贝（**`20.86 GB`**）与 **`60.21 GB`** 共享刷写，快速滑动峰值冲至 `12.3W`（`bat=41.4°C`），且开屏左半屏小组件仍空白 |
| **v29** | `db57aa6` | `51938138553` | **Duo 蓝牙回调级精准修复 + 可逆 Duo `@2x` 流畅省电渲染倍率开关（不改 `RUNTIME_VERSION`，保留热缓存）**：① `kernel/bluetooth.cpp` + `bluetoothtest.cpp` 实装 13 个状态类 VSC（`status=0` 0B）与 3 个查询类 VSC 安全负载（`0xfe01` 4B、`0xffa3` 8B、`0xfd73` 4B）；② 新增可选 `2x` 开关（默认 `3x`） | **已实机验证（`/tmp/idroid-logs-v29`）**：① **蓝牙重大突破**：`seq=1..43` **100% 全部通过且零 `BRK` 崩溃**，控制中心/设置蓝牙开关终于成功点亮并冲进 **`seq=44..69`**（`0x0c24×4` + 21 条新厂商指令，最终在 **`0xff1e (len=42)`** 退出，`0xfe3b (len=4)` 返回 `status=18`）；② **`3x` 比例正常，桌面左右滑动比之前更顺畅**，`rt-pipeline-cache-misses=0`，热缓存 `121.0 MiB` 预热仅 `96 ms`，ZRAM **`4.20 GB`**；③ 点开软件及【设置】内上下滑动仍卡顿（缺冷启动 ADPF 与前台主线程 P 核绑定）；④ **`2x` 比例错位**且用户明确要求**以原生 `3x` 为前提**（已记录 `FAILED_ATTEMPTS.md` #12） |
| **v30** | `310d830` | `51940358032` | **纯原生 `3x` 回归 + 专治“点开软件与设置卡顿”的上游 `#5192` + 隐藏帧快速回收 `#4899`（保留 `v29` 蓝牙 `seq=1..43` 修复与热缓存）**：① 回退 Duo `2x` 开关，永久锁定原生 `3x`；② 移植 `#5192`（冷启动 `idroid-launch` ADPF + `launch_boost.h` 前台 App 主线程绑 6 颗 P 核）；③ 移植 `#4899`（后台同屏隐藏帧快速回收 + 100 ms 节拍）；④ 新增 `probe_v68_bt_seq2.py` | **已实机验证（`/tmp/idroid-logs-v30`）**：① **纯原生 `3x` 与 `#5192` 见效**：【设置】内上下滑动更顺畅，中位帧时从 `v28` 的 `5.0/9.9 ms` 压至 **`3.5/6.5 ms`**（p75 `49.0` / p90 `54.5` / max `60.4 fps`），`pipeline-cache-misses=6`（编译仅 **`0.69 s`**），影子拷贝降至 `12.67 GB`（`v28` `20.86 GB`）、共享刷写降至 `39.08 GB`（`v28` `60.21 GB`）；② **抓住【设置→蓝牙】卡死主因**：`bt open_endpoint` 循环重启 **17 次**（34 行），每次都卡死在 **`0xff1e (len=42)` (`_ACI_LeSetScanEnableWithParameters`)** 返回 `status=1`，同时 `probe_v68_bt_seq2.py` 已拿到 `seq=48..69` **全部 21 条指令的精确回调表**（见第 4 节，Codex 可直接实装 `v31`！）；③ 桌面仍偶有掉帧（`p25=24.0 / p50=32.7 fps`，仍有 `88,666` 次影子拷贝与 `5` 次 `vkCreateGraphicsPipelines signal 11`） |
| **v31** | `d71238f` | [51945846546](https://github.com/1209273749fs-ui/iDroid/actions/runs/51945846546) | Duo 第二批 16 条状态指令按长度应答，前两次会话记录至 192 步并观察扫描首字节 | CI 成功，`iDroid-v31-d71238fb.apk` 校验通过，签名证书与 v30 一致。ARM64 Linux QEMU `bluetoothtest: ok`，真机蓝牙可发现周边设备、切换设置页不卡，日志只一组端点，跑至 seq=192。相机可用，用户反馈 3 倍模糊、卡顿发热严重 |
| **v32** | `e4457fe` | [51948006469](https://github.com/1209273749fs-ui/iDroid/actions/runs/51948006469) | lhasa Duo 未指定刷新率时默认 60 Hz，新增相机、外屏诊断。保留原生 3x、GPU 和缓存 | 3 项刷新率测试与 CI 通过，APK 校验正常，证书与 v31 相同。实测手选 60 Hz 更卡，最高约 30.7 fps，见失败记录 #13 |
| **v33** | `6ba9dae` | [51950439908](https://github.com/1209273749fs-ui/iDroid/actions/runs/51950439908) | 恢复自动默认值，保留用户显式选择。相机旋转分组拷贝，增加两款应用崩溃诊断 | CI、刷新率、CameraYuv 和诊断样例测试通过，APK 校验正常，签名同 v32。主机 90° 三轮加快，270° 有一轮变慢。真机 AUTO 已恢复，测距仪和手记仍闪退 |
| **v34** | `9367053b` | [51955119907](https://github.com/1209273749fs-ui/iDroid/actions/runs/51955119907) | Duo 注册表升级到 duo-10，过滤其他节点的 ane-type，核对 ARKit 开关，首次相机串流只读查询外屏演示能力 | fwprep 全包、Java 样例、CI 及 APK 校验通过，签名同 v33。用户复核：① **测距仪成功打开**并显示「移动 iPhone 开始测量」与动态后摄取景（待实际走动测读数）；② 确认两张照片分别点了 **1 倍与 3 倍**，坐实 iOS 3 倍未下传 Camera2；③ 手记本轮未点开，外屏监听超时未返回 |
| **v35** | `bc1409a0` | [51959551147](https://github.com/1209273749fs-ui/iDroid/actions/runs/51959551147) | **原生 `3x` 流畅度与内存保留全家桶 + 外屏双屏探测完善 + 免解压 APK 直链自动发布（保留热着色器缓存）**：① 移植上游 `#5198`（冷启动 `dyld_shared_cache`/资源异步预读 + 响应 Darwin `madvise`/`fcntl` 预读提示）；② `#5199`（冷启动 P 核绑定适配玄戒 O3 温控核热插拔）；③ `#5226`（按 16 GB 大内存缩放后台挂起应用保留上限 + 拆分辅助 `.app`）；④ `#5162`（修复 `swap_warm` 跳过私有 memfd 与 `[uprobes]`）；⑤ `RearDisplayProbe` + `CameraLink` 每次相机会话只读复测外屏演示/后屏状态并显式记录超时；⑥ `apk.yml` 新增 `xring-release` 自动发布免解压 `.apk` 直链（`xring-v35`） | **已实机验证（`/tmp/idroid-logs-v35`，直链 `iDroid-v35-bc1409a0.apk` 覆盖安装成功）**：① **纯原生 `3x` 帧率大幅跃升**：全程活跃中位帧率从 `v34` 的 `37.15` 飙升至 **`48.51 fps`（最高 `61.39 fps`）**，其中第 2/3 分钟中位分别达 **`59.41 / 59.00 fps`**（103 个活跃窗口仅 1 个低于 30 帧），交换耗时中位数 `6.30 ms`（第 1 分钟仅 `3.45 ms`），管线缓存未命中 `1/0/0/0`，`VK_ERROR_DEVICE_LOST = 0`；② **温控功耗表现优秀**：桌面 `3.6W (50°C/48°C)`，静置待机 **`1.4–1.5W (42–44°C)`**；③ **测距仪全程 0 断点崩溃**（持续运行 40 秒+）；④ **手记仍闪退**：单测命中同一 `UIKitCore + 0x1b6b0d8` (`pc 0x1862400d8`) `BRK` 断点；⑤ **外屏双屏权限实锤定案**：澎湃 OS `WindowExtensions=10` 明确返回 `rearPresentationStatus=0` 与 `rearDisplayStatus=0`（`WINDOW_AREA_STATUS_UNSUPPORTED`），证实普通 App 无法直接调用官方 WindowArea 点亮背面外屏 |
| **v36** | `5bd7ec3e` | [51981079902](https://github.com/1209273749fs-ui/iDroid/actions/runs/51981079902) | ① `ios` 作业恢复从本分支源码编译 iOS 小组件（此前全部 XRING 包用的是 v0.12.0 旧件），Metal bundle 暂留 v0.12.0 并按 SHA-256 固定；② `duo-7` 缓存补丁：Duo 应用实际走的共享内存显示信息通道补 P3 位（`0x1844FEC48`），启动快照保持标准色域（`0x1A7C6C770`） | **`尚未验证`**。fwprep 全包测试通过，补丁已在真实 24B91034 缓存上应用并逐字回读，CI 成功，`iDroid-v36-5bd7ec3e.apk`（SHA-256 `b85595ceec9e2a6c9dfb1976cf2bd74cff576bcbe232c6010b8241da26c2215e`）已发布到 `xring-v36`，签名证书同 v35，缺失的 camera-zoom、status-bar、Install.app 均已进包。**真机（2026-12-27 07:41–07:49，背夹）：手记可以打开，根因坐实；墙纸、定位正常**。卡顿和发热仍严重，相机倍率仍未下传，声音未测 |
| **v37** | `b2104a7f` | [52021535036](https://github.com/1209273749fs-ui/iDroid/actions/runs/52021535036) | 单变量性能修复：`launchd` 也在自己进程内把加密库里玄戒不支持的 `PAuth_LR/CPA` 指令改成普通指令（v12 当时跳过了它）；子程序 exec 时重新映射原始页，仍走快速启动。陷阱计数日志增加 100 万、1000 万两档 | **真机已测（带背夹）：`launchd` 陷阱告警消失，10 条功耗采样的高占用名单里也没有它，用户体感没 v36 烫，但耗电差不多，桌面帧率仍低**。ARM64 模拟器单测 `keptpagestest: ok`。CI 成功，`iDroid-v37-b2104a7f.apk`（SHA-256 `6b90fc227be2468d0aba0d4516e09fd0e8f31463743da7532b6d0a9602310c37`）已发布，签名同 v35，与 v36 相比功能文件只有 `libikernel.so` 不同 |
| **v38** | `bd592eea` | [52024667238](https://github.com/1209273749fs-ui/iDroid/actions/runs/52024667238) | 单变量帧率修复：Duo 的 `CA_HEARTBEAT_RATE` 改为刷新率的 2 倍（`kernel/heartbeat.h`），解除“永远只跑一半帧率”。原生 3x、GPU、缓存均未动 | **真机已测（带背夹）：流畅度提升十分明显，发热与耗电也有改善，方向坐实**。中位 48.5 帧、最高 120 帧。真固件反汇编与 v31/v32 两组实测吻合，`displayrefreshtest` 与刷新率字典测试通过。CI 成功，`iDroid-v38-bd592eea.apk`（SHA-256 `e82af649048bba48398b62d941083b3690f7602e2e6bf1f3844fbe598bc20e57`）已发布，签名同 v37，功能文件只有 `libikernel.so` 不同 |
| **v39** | `15188cc0` | [52028901728](https://github.com/1209273749fs-ui/iDroid/actions/runs/52028901728) | 单变量性能修复：Duo 在屏幕上且可用内存 ≥900 MB 时，不再因安卓 swap 占用高而清理空闲后台服务（`hold_daemons_on_screen`）。另加只读诊断：记录 iOS 写给显示服务的属性名与数值，用来接通亮度滑块 | **真机已测：清理次数 167→0，但没治好 `launchd` 空转与语言包卡住**。`locktest` 在 ARM64 模拟器通过。CI 成功，`iDroid-v39-15188cc0.apk`（SHA-256 `91fbb2f293f631db381a8d4dea7b48d9a7cf4d1dc60d060d51a10e5750a737ff`）已发布，签名同 v38，功能文件只有 `libikernel.so` 不同 |
| **v40** | `03c0ea3e`（代码 `d6e7574a`） | [52032893455](https://github.com/1209273749fs-ui/iDroid/actions/runs/52032893455)，APK SHA-256 `c647ea14…66ccefd`，签名同 v39，只有 `libikernel.so`、`libfwprep.so` 有功能变化 | 接通 iOS 亮度：Duo 重新建 `AppleARMBacklight`，亮度范围取自 `exbright`，补滑块换算表，EDR 夹到 1.0；`backboardd` 一旦崩溃，本次开机自动撤掉该设备。另加两项只读诊断：`launchd` 持续空转时自动抓调用栈；账号服务只记录错误域与错误码 | **`尚未验证`** |
| **v41** | `21592619` | [52033688281](https://github.com/1209273749fs-ui/iDroid/actions/runs/52033688281)，APK SHA-256 `812da970…4de9da4`，签名同 v40，与 v40 相比只有 `classes.dex` 有功能变化 | 只改一处：设置里的“使用客体系统亮度”开关原来只对 `Device.PHONE` 显示，Duo 看不到，v40 的亮度因此无法打开；改用 `current.phone()`。内核与 v40 相同 | 真机：开关可见，亮度通路接通，但一拖就全暗（算出的尼特恒为 0）；翻译空转根因已抓到；语言包卡在一半；苹果账号仍失败 |
| **v42** | `92938848` | [52036189842](https://github.com/1209273749fs-ui/iDroid/actions/runs/52036189842)，APK SHA-256 `5fb7154b…9ae95d9f`，签名同 v41，只有 `libfwprep.so` 有功能变化 | `duo-8` 缓存补丁：① CoreBrightness 亮度倍率初值 0→1；② `AADeviceManager` 不再连接已裁掉的 `audioaccessoryd`，消除翻译与 `launchd` 空转 | 真机：翻译空转消除，停在翻译时 1.0–1.7 W（v41 为 5.6–10.2 W），日志无 `launchd busy`；亮度仍一拖就全暗（补丁位置会被后面的代码覆盖）；语言包仍不动 |
| **v43** | `62c69c7c` | [52039908949](https://github.com/1209273749fs-ui/iDroid/actions/runs/52039908949)，APK SHA-256 `6e5a309c…81ec3df9`，签名同 v42，只有 `libikernel.so`、`libfwprep.so` 有功能变化 | `duo-9`：① 亮度倍率改在唯一的设置入口 `__DisplaySetBrightnessFactor` 固定为 1，两处创建初值也改；② 语言包相关后台服务的错误码与下载进度写入日志 | 真机：**亮度可以调节了**；原彩开关看不出变化（Duo 没有环境光传感器节点）；语言包仍不动，但日志给出原因：朗读语音包解压失败（`STExtractorError` 6，内层 45） |
| **v44** | `85499f19` | [52041881618](https://github.com/1209273749fs-ui/iDroid/actions/runs/52041881618)，APK SHA-256 `f2c50406…0f26a88`，签名同 v43 | `duo-10` / 注册表 `duo-12`：① AppleArchive 解压一律写普通文件，不写 decmpfs 压缩；② 接回 `als`，`backboardd` 首次崩溃先撤它，第二次才撤背光；③ 光线、色彩矩阵、解压错误日志 | 语言包下载完整；原彩无变化（一个光线样本都没有）；朗读不出声；亮度未见退步，`backboardd` 未崩溃；仍卡顿 |
| **v45** | `f7662ee6` | [52044465063](https://github.com/1209273749fs-ui/iDroid/actions/runs/52044465063)，APK SHA-256 `a933fea7…c65171d0`，签名同 v44 | 注册表 `duo-13`：① 内外屏各一个光线传感器，补 `crgb`/`Placement`/`Orientation`；② `sirittsd` 报错日志；③ 帧间隔日志 `swap rhythm`。**没有性能改动** | 原彩无变化（已查明，见下）；开关原彩流畅度无差别，但两轮实际都没有调色；朗读仍不出声；流畅度中位 67 帧，仍有长帧 |
| **v46** | `19defc86` | [52046550918](https://github.com/1209273749fs-ui/iDroid/actions/runs/52046550918)，APK SHA-256 `61d7b861…451034f1`，签名同 v45 | 补丁 `duo-11` / 裁剪 `p1-2-v40`：① 色温取 TCS3760 的第二个数；② 外屏熄灭时光线与原彩模块不再停；③ 恢复 `modelcatalogd`（按需启动）；④ 朗读查找日志。**没有性能改动**，另附帧耗时脚本 | 色温已读对（灯下 x≈0.46）、传感器不再停，但 iOS 仍没发出新的颜色矩阵；朗读：用户用中文译日语点了喇叭，**没有声音**；10 个滑动窗口为每秒 24–77 帧，**查到安卓每帧多做一次整屏 GPU 合成** |
| **v47** | `3a80be7e` | [52048297649](https://github.com/1209273749fs-ui/iDroid/actions/runs/52048297649)，APK SHA-256 `44b1fa77…c480c272` | **唯一性能变量**：`gpu/host/display_out.hpp` 恢复上游的 `GPU_SAMPLED + COMPOSER_OVERLAY` 画面缓冲（PanVK 仍用线性），`--display-linear` 可退回；另加原彩判断日志、`Translate` 朗读日志、合成原因探针 | 真机：画面正常、无黑屏；新缓冲已生效，但内屏仍由 GPU 重画（`forceClientComposition=true`），**流畅度目标未达到**；首次收到原彩渐变，但只来自外屏；用户：流畅度没有区别、仍很卡，朗读中译日/中译英都无声 |
| **v48** | `122e6cfe` | [52051989845](https://github.com/1209273749fs-ui/iDroid/actions/runs/52051989845)，APK SHA-256 `f4b675b0…4ccafb`，签名同 v47，只有 `libikernel.so` 有功能变化 | **唯一性能变量**：两块屏的颜色矩阵分开保存，只用当前显示那块屏的，外屏残留淡色不再触发内屏圆角强制合成；另放宽 `CoreBrightness` 建屏日志。`guest/`、`gpu/`、`fwprep` 未改 | **未在真机安装，直接由 v49 取代**（用户要求只测一个包） |
| **v49** | `66f9f3ec` | [52052875911](https://github.com/1209273749fs-ui/iDroid/actions/runs/52052875911)，APK SHA-256 `60414b0d…fce1ae2c`，签名同 v47，只有 `libikernel.so` 有功能变化 | v48 的全部改动，唯一性能变量不变（两块屏颜色分开）；另修正翻译 App 程序名使朗读日志生效，新增 `speaker: sound begins` | **真机（2026-12-27 12:54–13:00）**：亮度可调；流畅度**没有改善**，内屏仍被强制 GPU 合成，“残留调色”猜测**证伪**；朗读无声，但抓到确切报错 `561145203`；原彩仍无断点 |
| **v50** | `787348b2` | [52056148193](https://github.com/1209273749fs-ui/iDroid/actions/runs/52056148193)，构建成功 | Duo 的“硬件与权限”页补上麦克风开关（此前只有普通 iPhone 显示）；麦克风接通时记 `microphone: iOS has an audio input`；修正原彩日志丢短句。**没有性能改动** | **未在真机安装，由 v51 取代** |
| **v51** | `04568a7d` | [52056495739](https://github.com/1209273749fs-ui/iDroid/actions/runs/52056495739)，APK SHA-256 `dda5831a…4cb52f10`，签名同 v49 | v50 全部内容，加“Duo 专用整理”：打开被写死成“仅普通 iPhone”的功能入口，折叠未安装的其他系统（见「Duo 设置整理」）。**没有性能改动** | **真机（2026-12-27 13:49–13:52）**：**翻译朗读出声**（用户确认，麦克风已打开）；流畅度与 v49 同一水平；其他补回的入口未收到反馈 |
| **v52** | `b32766e4` | [52060513292](https://github.com/1209273749fs-ui/iDroid/actions/runs/52060513292)，APK SHA-256 `3f09e8f9…7038c00e7`，签名同 v51，只有 `libikernel.so` 有功能变化 | **只加诊断，没有性能改动**：每 5 秒滑动多记两行 `swap timing`，分别统计准时帧与迟到帧里，iOS 合成线程和桌面主线程“在算 / 等处理器”的时间 | **真机（2026-12-27 14:11–14:15）**：诊断正常记录；流畅度没有变化（用户：该卡的还是卡），与预期一致 |
| **v53** | `9ba75f70` | [52064531115](https://github.com/1209273749fs-ui/iDroid/actions/runs/52064531115)，APK SHA-256 `11cab371…c69e78770e`，签名同 v52，只有 `libgpuhost.so` 有功能变化 | **唯一性能变量**：`gpu-host` 把每帧 GPU 实际工作时间如实报给安卓性能提示接口（ADPF，API 35 的 `reportActualWorkDuration2`），让系统自己决定是否提高 GPU 频率。**不锁频**，可用 `--no-gpu-work-hint` 关闭 | **已实机验证，不够**：`gpu work` 每帧都成功分开上报；3↔4 核心频率中位 576→653 MHz，但迟到帧仍 49%、每帧 GPU 仍约 10 ms。用户体感：“123 屏顺畅了一点点，但该卡的还是卡，远没有到可以使用的地步” |
| **v54** | `6b24bec7` | [52069888216](https://github.com/1209273749fs-ui/iDroid/actions/runs/52069888216)，APK SHA-256 `da83c1dd…5f238834b`，签名同 v53，只有 `libikernel.so` 有功能变化 | 单变量：Duo 按整拍计数（`CA_DISABLE_APT=1` 加心跳 120），去掉 80 帧这一档；`swap rhythm` 增加一拍半计数 | **真机有效**：3↔4 约 71→102 帧；2↔3 仍有长停顿 |
| **v55** | `cec39b68` | [52072322941](https://github.com/1209273749fs-ui/iDroid/actions/runs/52072322941)，APK SHA-256 `8a719bc0…b4d4dba674`，签名同 v54，只有 `libikernel.so` 有功能变化 | 单变量：共享内存块的回收移到后台线程，不再停住滑动中的桌面 | **已真机验证：回收确实移到了后台（`collection … beside the programs`），但用户“依旧十分卡顿”，2↔3 最长一帧仍 75–99 ms**。改动保留 |
| **v56** | `0b3c3b78` | [52075901334](https://github.com/1209273749fs-ui/iDroid/actions/runs/52075901334)，APK SHA-256 `de6b0499…6286f4f`，签名同 v55，功能变化只在 `libfwprep.so`（补丁）和 `libikernel.so`（日志） | 单变量：补丁 `duo-12`，桌面保留屏幕两侧各一屏宽以内页面的图标和小组件，不再每次滑出就拆、滑回就重建；另修日志不记录超过 100 ms 停顿的漏洞 | **已真机验证，部分有效**：1、2、3 屏更顺，桌面开机后左半屏仍空白，滑到 4 屏仍很卡（见 5.39） |
| **v57** | `e4e251c9` | [52089239547](https://github.com/1209273749fs-ui/iDroid/actions/runs/52089239547)，APK SHA-256 `2d205192…fca3db976`，签名同 v56，变化只在 `libikernel.so` 和 `libfwprep.so` | 性能单变量：空闲工作线程只让最后睡下的那个盯新活，其余立即睡。另修功能问题：补丁 `duo-13`，桌面可见页数变化后立刻通知小组件页“已出现”，针对开机左半屏空白（用户未反馈，`尚未验证`）。撤销脚本 `undo_v57_widgets.py`。**真机结果**：只在 2↔3 内滑动约 97–102 帧/秒，高于 v56 的 81–97，空转改动没有降帧；一露出 4 屏就掉到约 54–79 帧/秒，GPU 每帧 8–15 ms；发热仍在 |
| **v58** | `1e775b84` | [52095158224](https://github.com/1209273749fs-ui/iDroid/actions/runs/52095158224)，APK SHA-256 `d153b1ad…e66a0fe2`，签名同 v57，变化只在两个 `libreims_vgpu*.so` | **只加显卡记录**：`m2v-shadows`、`m2v-costs`。**没有发给用户**，内容全部并入 v59，直接测 v59 |
| **v59** | `61deb967` | [52096237996](https://github.com/1209273749fs-ui/iDroid/actions/runs/52096237996)，APK SHA-256 `020f217b…b1b4b153`，签名同 v57、v58，相对 v58 功能变化只在 `libikernel.so`，已发给用户 | 性能单变量：**铰链角度修正**（`kernel/hinge.h`）。平放的 177 度报成 180 度，转动速度按 100 毫秒平均，避免 iOS 误以为正在折叠而点亮看不见的外屏。含 v58 的显卡记录。`尚未验证` |
| **v60** | `8f277d5d` | [52101205405](https://github.com/1209273749fs-ui/iDroid/actions/runs/52101205405)，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v60/iDroid-v60-8f277d5d.apk)，SHA-256 `7966a2a0…a3642b32`，签名同 v59 | 苹果账号网络前置修复 [#4766](https://github.com/tiann/iDroid/pull/4766)，增加 iOS 路径 DNS 实测和本地账号错误码摘要。包含 v59，未变动 GPU、铰链或运行时缓存版本。真机网络四项通过，未点登录时已有账号服务错误。登录、退出**尚未验证** |
| **v61** | `3fddffc1` | [52103834406](https://github.com/1209273749fs-ui/iDroid/actions/runs/52103834406)，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v61/iDroid-v61-3fddffc1.apk)，SHA-256 `1abd4459…bc6a44c9`，签名同 v60 | 移植 [#4767](https://github.com/tiann/iDroid/pull/4767)，补 iCloud 文件服务间传递当前用户信息和按条件查找用户。面板可对比同一次启动中首次检查后新见的账号错误码。无外部插件。真机第二次检查未见新增错误种类。登录、同步及真机稳定性**尚未验证** |
| **v62** | `14bec0d5`（内核 `570cae5`） | [52106182349](https://github.com/1209273749fs-ui/iDroid/actions/runs/52106182349)，SHA-256 `d2a17f2e…a4186481`，签名同 v59 | [#4815](https://github.com/tiann/iDroid/pull/4815) 补齐接收方线程使用当前用户信息的逻辑，线程复用时清理。真机启动、登录、iCloud 同步**尚未验证** |
| **v63** | `beb59d70` | [52108114442](https://github.com/1209273749fs-ui/iDroid/actions/runs/52108114442)，SHA-256 `e62f11b7…bef2988b`，签名同 v62，相对 v62 功能变化只在 `libikernel.so`，已发给用户 | 含 v59–v62 全部内容。① 移植上游 [#5079](https://github.com/tiann/iDroid/pull/5079)：文件的 ACL 能存能读，供 iCloud 文件服务 `bird` 建立同步域；② v62 每个工作线程干完一件活都要抢一次全局 IPC 锁来清用户信息，改为真的带有信息时才抢。登录、iCloud、流畅度均**尚未验证** **真机结果**：折叠切换正常，外屏没有再持续白画（全程只画 9 帧）；2↔3 约 87–100 帧，3↔4 约 86–97 帧，但 3↔4 迟到帧约多一倍，用户仍感觉 3↔4 前半段很卡（见日志 5.46）。 |
| **v64** | `48c86d73` | 52111276169，未发给用户，直接用 v65 | **为下一步定位 3↔4 屏的显卡瓶颈，本版不预期更流畅，`尚未验证`**。① 安装包新增独立测速程序 `libidroidblurbench.so`（源码 `gpu/perf/blur-bench/`）：同样的模糊换七种画法、四种图片存法各测一遍，同时读出驱动有没有压缩图片；平时不会运行，要用 Termux 手动启动。② `m2v-costs` 日志加上每类绘制实际覆盖目标的百分比（100% 不写）。只改诊断，不改画面、分辨率或共享缓存。 |
| **v65** | `18db2b03` | [52112034570](https://github.com/1209273749fs-ui/iDroid/actions/runs/52112034570)，APK SHA-256 `6537c1de…7d0e3b0b`，签名同 v63，已发给用户 | 含 v64 全部内容。功能修复一项：缓存补丁 `duo-14`，把询问屏幕的重试时间从 5 秒放宽到 40 秒，避免小组件后台服务 `chronod` 每次开机崩溃一次（移植普通 iPhone 版已有的上游 #1847，Duo 清单一直漏着）。**真机结果**：`chronod` 不再崩溃，但左半屏仍空白，两者无关（失败记录 29）。测速完成，见日志 5.48。 |
| **v66** | `bd4dd951` | [52115270045](https://github.com/1209273749fs-ui/iDroid/actions/runs/52115270045)，APK SHA-256 `f5e721e8…d1ebc81b`，签名同 v65，已发给用户 | 性能单变量：在 Mali-G2-Ultra 上，400 万像素以上的半精度浮点绘制目标关闭显卡无损压缩，画面和尺寸不变，依据是 v65 测速。另加默认关闭的 `--home-log`，记录桌面和 `chronod` 关于小组件的话。**真机结果**：4 屏背景正常；3↔4 每帧 GPU 约 8.0→7.1 ms，约 94–102 帧/秒，但未改动的绘制项也同样降了约一成，**不能证明是本改动的功劳**；进 4 屏第一瞬间仍卡。`--home-log` 只录到报错（见 5.49）。 |
| **v67** | `a45bfe7c` | [52118370154](https://github.com/1209273749fs-ui/iDroid/actions/runs/52118370154)，APK SHA-256 `88fbc6e6…e9c5e1c5`，签名同 v66，功能变化只在 `libikernel.so`，已发给用户 | 只改诊断，性能与 v66 相同：`--home-log` 录全桌面的普通记录，并带时间。**真机已测**：录到了左半屏空白的全过程，原因已定案（5.50）。 |
| **v68** | `16098333` | [52124525986](https://github.com/1209273749fs-ui/iDroid/actions/runs/52124525986)，APK SHA-256 `20269cac…7a921e78`，签名同 v67，已发给用户（首次构建 52121352408 因 `CameraLink.java` 一处非 final 变量失败，已修） | 一次合入上游 main（338 个提交：显存池零拷贝、直接上屏、共享内存显卡通道、阴影副本复用、相机高清预览/JPEG 拍照/后置变焦）；`duo-15` 修左半屏空白。**真机结果**：左半屏空白修好、3 倍更清晰、亮度和折叠正常；但引入两处退步：内屏按 1398×2034 出画面再放大（上下细黑边、失去原生清晰度），辅助触控“主屏幕”失灵。均在 v69 修。 |
| **v69** | `44efef08` | [52135171272](https://github.com/1209273749fs-ui/iDroid/actions/runs/52135171272)，APK SHA-256 `416a99dc…9469b1ad`，签名同 v68，已发给用户（首次构建 52129931066 卡在 Metal bundles 约 30 分钟，代码无关，取消后重跑成功） | 出图缓冲随内外屏切换改尺寸（恢复 2007×2853）；Duo 恢复主屏幕键双击识别并清掉 v68 写入的开关；虚拟主屏幕键写日志。`尚未验证`。 **真机（无背夹）**：黑边消失、画面清晰、图标与小组件开屏即有；辅助触控“主屏幕”单击双击仍无反应（v70 修）；3↔4 仍卡，带出 2 屏时更卡 |
| **v70** | `9d0c3ea3` | [52140596232](https://github.com/1209273749fs-ui/iDroid/actions/runs/52140596232)，APK SHA-256 `92c66003…dc2cec1`，签名同 v69，只有 `libikernel.so` 有功能变化 | 修辅助触控“主屏幕”：`XmlParser` 支持 `IDREF`（合并上游 #4583 后的退步）；创建虚拟按键设备的成功与失败都写日志。**没有性能改动** | **`尚未验证`**，用户要求先不测，等 Astra 做完苹果账号部分再一起测 |
| **v71** | `285da13f` | [52143348277](https://github.com/1209273749fs-ui/iDroid/actions/runs/52143348277)，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v71/iDroid-v71-285da13f.apk)，SHA-256 `9cabd4ff…2a94b3ad`，签名同 v70 | 苹果账号诊断区分首次检查后的新增码和再次出现的旧码，保留 v70。 | 02:20 截图确认新增分类可显示。商店无法连接，登录与下载**尚未验证** |
| **v72** | `cf27cf2a` | [52146917819](https://github.com/1209273749fs-ui/iDroid/actions/runs/52146917819)，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v72/iDroid-v72-cf27cf2a.apk)，SHA-256 `3bff08f7…48c43f79` | 补 en0 网络变化通知，现有诊断区分商店服务错误，保留 v70/v71 | 09:39 用户报告仍失败，见 5.55 |
| **v73** | `ffe397b1` | [52197110036](https://github.com/1209273749fs-ui/iDroid/actions/runs/52197110036)，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v73/iDroid-v73-ffe397b1.apk)，SHA-256 `3d431e94…c48492f7`，回下载核验同签名，2131 → 2133 | 修复同页并发写入可能导致的 securityd 崩溃，诊断优先显示商店与钥匙串记录 | 09:54 未见 securityd 信号 11，商店仍无法连接 |
| **v74** | `67eb9aff` | [52200077136](https://github.com/1209273749fs-ui/iDroid/actions/runs/52200077136)，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v74/iDroid-v74-67eb9aff.apk)，SHA-256 `fb49e8c9…7b53567c`，回下载核验同签名，2133 → 2137 | Duo 按需恢复两个媒体服务，区分商店页面与后台错误 | 10:14 页面和服务均报 4099，10:15 页面重复。下载未确认 |
| **v75** | `259e01b9` | [52202240118](https://github.com/1209273749fs-ui/iDroid/actions/runs/52202240118)，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v75/iDroid-v75-259e01b9.apk)，SHA-256 `3cf1950c…6a6c14ed`，已回下载核验同签名，2137 → 2140 | 刚收到 App Store 消息的服务短暂延后空闲退出，标注连接目标和原因 | 实测四个来源查找失败，目标未知，登录和下载尚未验证 |
| **v76** | `5b07a071` | [52204717688](https://github.com/1209273749fs-ui/iDroid/actions/runs/52204717688)，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v76/iDroid-v76-5b07a071.apk)，SHA-256 `65757a53…820e18`，签名同 v75，只有 `libikernel.so` 和 `classes.dex` 有功能变化 | 保留 v71–v75 全部账号改动。流畅度：滑动期间桌面主线程只用两个超大核（`--home-prime`），停手 0.8 秒后放开；显示：内屏上下约 4 像素的黑边铺满；日志：滑动时记录三组处理器的当前频率和上限 | **真机（无背夹）**：黑边消失、辅助触控单击双击恢复（v70 的修复）；用户感觉没有更烫，但仍卡。帧数 2↔3 中位 91→95，3↔4 中位 85→92；迟到帧比例 21.7%→20.6%，基本没变 |
| **v77** | `53468719` | [52207889219](https://github.com/1209273749fs-ui/iDroid/actions/runs/52207889219)，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v77/iDroid-v77-53468719.apk)，SHA-256 `208886f7…274092`，签名同 v76，只有 `libgpuhost.so` 和 `classes.dex` 有功能变化 | 滑动时动态提速（安卓官方性能提示接口，不用 root）：`--slide-hint` 把桌面主线程的真实耗时报给系统，连续出帧时把目标从 6.25 ms 收紧到 3.1 ms，停手即恢复；程序自己轮流开关比较，没用就自动关掉。保留 v76 及账号改动 | **真机结果：自动比较结论为 `dropped`**（收紧目标时桌面每帧 4.28 ms，平常 3.80 ms，反而更差）。用户：1、2、3 屏已比较流畅，只剩资源库背景变模糊时卡。v78 已撤掉这部分代码 |
| **v78** | `d852c82c` | [52209574879](https://github.com/1209273749fs-ui/iDroid/actions/runs/52209574879)，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v78/iDroid-v78-d852c82c.apk)，SHA-256 `0bd28970…a85437`，签名同 v77 | 资源库背景模糊先缩到四分之一再算（原来按内屏原尺寸复制）；撤掉 v77 无效的滑动提速。图标、文字仍是原生 3x | **改动已生效，体感仍卡**：2048×2880 大图基本换成 504×716，资源库时段显卡每帧约 6–9.5 → 5–6.5 ms；用户说一进 4 屏还是卡。背景外观用户没有提到异常 |
| **v79** | `579715c2` | [52213611474](https://github.com/1209273749fs-ui/iDroid/actions/runs/52213611474)，APK SHA-256 `6e06fd76…9cfc89b658`，签名同 v78，已发给用户 | **临时画布的显存循环使用**（metal2vulkan `Runtime-give-a-gone-transient…`），`passes over` 一行多记“等待线程自己申请显存”的次数和时间。**真机：用户觉得“没什么区别”。** 滑动约 78–100 帧。新计数显示一分钟仍申请显存 20.2 万次、等 10.1 秒：方向对，只治了临时画布，漏了普通图 |
| **v80** | [52220448208](https://github.com/1209273749fs-ui/iDroid/actions/runs/52220448208) | **没有出包**：苹果构建机 40 多分钟没有开始，已取消，内容并入 v81 | **所有图片的显存循环使用**（metal2vulkan `Runtime-keep-every-gone-image-s-memory…`）；`passes over` 再加“创建图片”的次数和时间。真机**`尚未验证`** |
| **v81** | `a2f95065` | [52226179016](https://github.com/1209273749fs-ui/iDroid/actions/runs/52226179016)，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v81/iDroid-v81-a2f95065.apk)，SHA-256 `e51213e638dbf8c775f62a75cc156d50e9a76117d43430622dcd8dd16b688da2` | v80 的显存循环使用 + **iOS 作为手机默认桌面**（`HomeActivity`、`AndroidHome`、`AndroidHomeState`）+ iOS 里的“返回安卓”图标（`guest/home`）。真机（DeepSeek，2026-12-28，自动滑动）：**显存修复有效**；**默认桌面退不回小米，会死循环**，v82 修复 |
| **v82** | `b0b36f3d` | [52286332806](https://github.com/1209273749fs-ui/iDroid/actions/runs/52286332806)，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v82/iDroid-v82-b0b36f3d.apk)，SHA-256 `f570eef9add428f0c9251ba41fff91f44c8df9b5828bb291d53f5541e61cdc2e` | 修复默认桌面退回小米时的死循环；设为默认桌面后划掉任务不再重启 iOS。流畅度没有改动。真机**`尚未验证`** |
| **v83** | `3cd42539` | [52291440098](https://github.com/1209273749fs-ui/iDroid/actions/runs/52291440098)（苹果机器第一次没排到，重跑成功），[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v83/iDroid-v83-3cd42539.apk)，SHA-256 `4fba43e44d71f2a23b47edeab84991ca8039660db540f449400cb9aaa7799a5f` | 合并上游 main 到 `9eb0a1de`（118 个改动），含 v82 的默认桌面修复。重点：原彩/夜览颜色并入 iOS 画面，减少重复复制，显卡程序常驻内存，藏起来的画面限速。真机（DeepSeek，2026-12-28）：滑动稳定段约 95–102 帧、慢帧 9–11%；全段平均 65 帧（两份日志含开机后头几段）；相机、网络、定位通过；默认桌面来回切正常，但点“返回安卓”再回来是黑页，v84 修 |
| **v84** | `fa7e3751` | [52317122386](https://github.com/1209273749fs-ui/iDroid/actions/runs/52317122386)，SHA-256 `35b4108a…8f28b6a32` | 翻页时不再拆掉重建小组件（共享缓存补丁 `duo-16`）；“返回安卓”先让 iOS 回主屏幕，修黑页；首次选定默认桌面直接进 iOS。未发给用户测试，由 v85 代替 |
| **v85** | `90b06710` | [52318029550](https://github.com/1209273749fs-ui/iDroid/actions/runs/52318029550)，SHA-256 `2760d9d3…902658bad`，签名同 v84 | v84 全部内容，另加“等活时让核心歇着”（`shm::spin_for_change` 用 WFE）。**请直接测 v85，跳过 v84**。真机（DeepSeek，2026-12-28 23:51 起，用户说“确实比较顺畅了，但还是会有小卡顿”）：真正晚一到三拍的帧 12%→7%，第 1、2 屏约 1.5%，进出资源库仍约 9%；翻页时 60–110 ms 的长停顿消失；默认桌面来回 5 次无黑屏；WFE 没启用（手机内核不报告 `EVTSTRM`） |
| **v86** | `8a105ab6` | [52327567689](https://github.com/1209273749fs-ui/iDroid/actions/runs/52327567689)，SHA-256 `1aae8f35…f196c982` | 资源库图标滑出后不再拆掉；桌面左右各保留两屏；等活改用 WFET 歇着（补丁 `duo-17`）。真机**`尚未验证`** |
| **v87** | `69428bf7` | [52338030810](https://github.com/1209273749fs-ui/iDroid/actions/runs/52338030810)，SHA-256 `bd2ea1af…2bef6bcc` | 翻页停稳前不再原地卡住约 5 拍（补丁 `duo-18`）；日志把慢帧按手指状态分类。真机已验证停稳前不再卡 |
| **v88** | `18d53711` | [52350698765](https://github.com/1209273749fs-ui/iDroid/actions/runs/52350698765)，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v88/iDroid-v88-18d53711.apk)，SHA-256 `72545d98…61315f92` | Duo 按需恢复媒体同步和设备检查，按固件接口识别服务，合入两次返回安卓修复。实测商店仍无法连接，4099 仍见，返回安卓待确认 |
| **v89** | `a04189be` | [52356190936](https://github.com/1209273749fs-ui/iDroid/actions/runs/52356190936)，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v89/iDroid-v89-a04189be.apk)，SHA-256 `749feb89…d2e96a24` | 修复同批错误漏报，实测五个服务与商店互发，五个进程收到 TCP443 数据，四个来源报服务未收录 |
| **v90** | `788566c4` | [52358193924](https://github.com/1209273749fs-ui/iDroid/actions/runs/52358193924)，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v90/iDroid-v90-788566c4.apk)，SHA-256 `013d0fc6…0290b3ef` | 仅对 Duo 的 jetpackassetd 尝试 TCP 回退，补齐原厂服务表对照。真机已见 TCP 收包、#103 和 #79，页面结果待确认 |

---

## 4. 当前功能与性能状态快照（v90 商店资源进程已见 TCP 收包，页面、登录、下载和返回安卓待验证）

- **已验证能力**：开机进桌面（~30s）、**纯原生 `3x` 全屏比例（内/外屏）**、动态折叠切换无横屏闪烁、液态玻璃/资源库/天气/设置/日历/时钟、设置与相册直接保存壁纸无假死、前后置拍照与录像实时取景、**放大镜实时可用（`command-buffers-failed=0`）**、**测距仪全程 0 崩溃稳定运行**、**开相机折叠/展开自动摆正方向**、蓝牙零重启可扫周边设备、原生 `H19` 下 `SwapEnd` 100% 单平面 `BGRA`、**`VK_ERROR_DEVICE_LOST = 0`**、**Mali-G2 `#4928` `VK_EXT_shader_tile_image` + `#5020` 64 帧释放** + **冷启动预读（`#5198`）+ 核热插拔 P 核绑定（`#5192`/`#5199`）+ 16 GB 大内存保活（`#5226`）+ 后台挂起/回收（`#4655`/`#5168`/`#4899`/`#5162`）** → **`v35` 纯原生 `3x` 全程活跃中位 `48.51 fps`（稳态第 2/3 分钟 `59.41 / 59.00 fps`、峰值 `61.39 fps`）、`pipeline-cache-misses=1`、桌面 `3.6W` / 待机 `1.4W`**。
- **v31 实测**（2026-12-26 21:21:58，散热背夹）：`0xff1e` 在 seq=76、115 均成功，p0=2、scanning=0，seq=186 Classic Inquiry 成功。不要据此认定 BLE 已通或直接用 p0 开启扫描。相机 stream 5→7→5 后 display=0 收到 on→off，shown 仍为 1。安卓 logcat 仅最后 3.1 秒，无 Camera2 输出尺寸。
- **v31 性能**：222 个报告窗口，帧耗时中位数的 p50/p90 为 4.4/19.76 ms，174 个目标为 6.25 ms，48 个为 12.50 ms。末次累计 98,560 次影子拷贝 11.12 GB，共享刷写 107.26 GB（逐分钟增量 6.56/15.29/40.11/45.31 GB），管线缓存未命中 4，未见 signal 11。四个分钟内各报告窗口中位耗时的中位数 2.8/3.1/5.8/13.6 ms。末分钟 rt-fills-cache-view 增加 15,921,456 KiB、3.61 CPU 秒。整机采样电池 38.4→43.9°C，峰值 10.1 W。场景与时长不同，不能直接比较累计量或归因单一进程。
- **v32 实测**（2026-12-26 21:40:29、21:42:29，带散热背夹）：同一局累计日志，首份含测距仪开相机。手动 HZ60，203 个报告窗口全为 12.5 ms 预算，安卓 live refresh 报 120 Hz。按 ≥10 fps 统计，首份 p50 20.7、全局 p50 22.6，上限 30.7。21:40:58→21:41:58 共享刷写 +74.88 GB，影子拷贝仅 +0.60 GB，缓存填充 +28,961,840 KiB，21:41:45 相机期整机 11.1 W、kswapd0 101%。勿将刷写量等同实际 DRAM 流量。
- **相机**：后摄预览 1440×1080，两次独立静态输入均 4096×3072、5.35 mm、zoom=1、未裁切，iOS 3 倍没传至 Camera2。前摄静态配置 2304×1728。外屏 SwapEnd 计数达 512，安卓仅见 display 0 内屏，尚需验证系统双屏并发能力及第二路输出。v33 未改变焦与双屏路由。
- **v33 实测**（22:24:30，散热背夹）：AUTO 120/60 切换，111 个窗口，耗时中位数 p50/p90 3.9/11.1 ms，活跃 ≥10 fps 分位 p25/50/75/90/max 为 24.76/35.82/46.75/53.53/59.41，98 个活跃窗口中 39 个低于 30 fps。末次累计 3309 帧，缓存未命中 1，共享刷写 40.08 GB，影子拷贝 3.10 GB。仅 4 个本轮功耗点，启动图标服务 226% 时 9.7 W，相机 8.3 W，电池采样最高 39.8°C。场景混合，未证实省电。后/前静态输入分别 4096×3072、2304×1728，均 1 倍，仅见屏 0。
- **v34 实测**（22:53:33，背夹，AUTO，9367053b）：152 个窗口，148 个 ≥10 fps，39 个低于 30，活跃中位 37.15、最高 60.40 fps，交换到显示耗时中位数 8.1 ms。22:51:32→22:52:32→22:53:32 两段共享刷写增量 63.41/59.63 GB，影子拷贝 1.54/1.36 GB。混合场景，不能直接推断功耗因果。启动阶段 13.4 W，相机相关采样 7.0/12.1 W，电池采样 31.7→39.2°C。用 `python3 tools/xring_log_summary.py <日志ZIP> ...` 在电脑离线复核。
- **v35 实测**（23:37:07，AUTO，bc1409a0）：284 个窗口，228 个 ≥10 fps，42 个低于 30，**活跃中位 `48.51 fps`、最高 `61.39 fps`**（其中 `14:33:27` 段 58 窗中位 **`59.41 fps`** 0 窗低于 30，`14:34:27` 段 45 窗中位 **`59.00 fps`** 仅 1 窗低于 30），交换到显示耗时中位数 **`6.30 ms`**；管线缓存未命中仅 `1` 次；`Measure` 0 断点（连续运行 40s+）；`Journal` 命中 1 次 `UIKitCore + 0x1b6b0d8` (`pc 0x1862400d8`) 断点；蓝牙仅 1 组端点（0 重启）；`RearDisplayProbe` 第二次相机会话明确返回 `windowExtensions=10`、`rearPresentationStatus=0`、`rearDisplayStatus=0`（`STATUS_UNSUPPORTED`），本次标准接口报告不支持，未发起演示会话；功耗采样：桌面 `3.6W (50°C)`，相机 `7.1–8.2W`，静置待机 **`1.4–1.5W (42–44°C)`**。
- **v34 测距仪与手记**：注册表已重建，完整 ane-type 键未检出，开机时 ARKit 开关为 false。用户确认测距仪已成功打开并显示「移动 iPhone 开始测量」与动态后摄画面（尚未实际走动测读数）；手记在 v34 未打开，v35 单测复现 `UIKitCore + 0x1b6b0d8` 断点。
- **v34 相机**：用户确认 22:52:09、22:52:24 两次拍照分别点了 1 倍与 3 倍，日志显示两次静态输入均 4096×3072 / 5.35 mm / zoom=1.0 / 全幅，坐实预编译 `guest/camera/provider.m` 仅发送快门字节、CameraLink 未接收连续变焦倍率。v35 `RearDisplayProbe` 已证实普通 App 侧 `rearPresentationStatus=0 / rearDisplayStatus=0`（标准接口报告不支持）。
- **v33 崩溃**：测距仪仍报 AppleCV3D MLDescriptorExtractor.cpp:116，区别于上游 #3631（v34 已解决启动闪退）。手记在 UIKitCore 0x1862400d8 BRK，P3 补丁存在，image/icon 标志均 0，未证实与 #1635 同因，v35 单测仍复现。
- **小米双屏模块线索（18duo 2.2.68，仅静态分析，真机接入尚未验证）**：相机分支在原厂相机已有的非默认屏 Presentation 中叠加本地视频。另一个 OPENED_REVERSE_PRESENTATION 用于 QQ 音乐帐篷背光，方向相反，不能推定为原厂相机的双屏状态。仅参考行为，不引入模块、素材或代码。已用只读 `tools/xring-ksu-module/probe_lhasa_displays.py` 采样，结果见下。先核实 [Android 官方双屏模式](https://developer.android.com/develop/adaptive-apps/guides/foldables/support-foldable-display-modes) 的 WindowAreaController 同时显示能力，普通应用权限与系统相机不同。成功后先显示测试色块，再在 `kernel/iokit.cpp` 非当前屏帧回收前设计独立输出，保持内屏触控，外屏慢时可丢帧，关屏、折叠或退后台立即释放相机画面。不要把 iOS display=0 直接当安卓 displayId=0，也不要用当前 macOS/TV 的整屏迁移逻辑。
- **lhasa 原厂相机双屏实测（v33 测试期间，独立于 iDroid）**：基础姿态始终是 `3 OPENED`。0 秒仅内屏亮，3 秒系统切到 `5 OPENED_PRESENTATION`，两块面板已亮，逻辑屏 1 仍 OFF。6 秒逻辑屏 1 为 ON 且有 PRESENTATION 标志，21 秒恢复状态 3、外屏 OFF。采样间隔 3 秒，不能据此推断切换恰需 3 秒。内屏逻辑 0 为 1672×2364，外屏逻辑 1 为 1168×1712。这是本轮映射，运行时应按显示事件、可用状态和目标窗口尺寸判断，勿写死编号、尺寸或等待时间。保留 iOS 原生 3x。原厂能并发不代表普通应用获准，v32 外屏计数 512 也只证明提交，未核实帧内容。
- **miDuo Next 1383 v341 静态分析**：`FoldDualScreenRenderer.DualOutputSession` 为折叠过渡分别管理两路输出，`requestPhysicalTargetState` 对内外目标请求 3 / 0。`SystemServerFoldLease` 涉及系统侧临时接管，未发现相机持续使用状态 5 的依据。`FoldGyroAngleFuser`、`FoldPanelSnapshotCache` 可供评估折叠预测与桌面衔接，不应缓存相机画面。未运行模块，不依赖其内部接口。v35 已检查标准接口。以后找到受支持的双屏路径时，先测色块与退出清理，再做第二路送帧。
- **v36 手记闪退根因（真固件静态证据，真机尚未验证）**：断点 `0x1862400d8` 属于 `UIImage.init(resource:)`，找不到图片就主动中止。手记的 `EmptyJournalIcon`、`NotificationsWarmingImage` 只有 P3 版本。旧补丁 `0x184363F0C` 位置没错，但只管 `get_display_info`；Duo 的 `CADeviceUseDisplayInfoShmem` 与设备树 `product-id` 匹配，应用改从 `build_display_info_data` 写的共享内存读标志，那里没补 P3 位。`0x1842D85B4` 实为 `_CADeviceSupportsUniversalCompression`，旧注释名称有误，效果不受影响。
- **v36 旧预编译件（已核对安装包）**：v35 缺 `daemons/idroid-camera-zoom.dylib`、`daemons/idroid-status-bar.dylib` 和 `assets/share` 整套 Install.app（IPA 分享、安卓文件入口、剪贴板助手），相机 provider 也是旧版。源码重编不等于真 3 倍变焦，`provider.m` 仍只传快门字节，倍率要另行接到 Camera2。
- **v36 小组件与旧件的差别**：改用 Xcode 26.6 后 SDK 标记由 27.2 变 26.5，每件约大 18 KB，均为签名预留区。芯片类型、最低系统、原有各件的依赖库与代码段大小一致。若开机、声音、定位、手柄或相机出现新问题，先怀疑这次重编。
- **v36 实测**（2026-12-27 07:41–07:49，背夹，AUTO，5bd7ec3e）：440 个窗口，411 个 ≥10 fps，109 个低于 30，活跃 p10/25/50/75/90/max 为 21.5/29.4/39.6/50.0/55.9/60.8，交换到显示耗时中位数 5.2 ms、p90 13.0 ms。场景混合（天气、桌面、翻译、地图、相机），不能直接断定比 v35 退步。GPU 每 60 秒只忙 14–28 秒，瓶颈多在 CPU 侧。
- **v36 发热最高的一段（07:47:09–07:48:29，9.2–11.9 W）**：`launchd` 190%/180%，同时 `SequoiaTranslator` 106%/122%、`STExtractionService` 41–69%、`nsurlsessiond` 12–46%，安卓侧网络收包 17–21%，像是翻译语言包下载解压，待用户确认是否打开过翻译。日志证实 `launchd` 开机早期就触发 ≥10 万次加密库非法指令陷阱（`ccder_blob_decode_range`、`ccrng_crypto_generate`），之后没有计数，**190% 全由陷阱造成只是推断**，由 v37 验证。
- **v37 判读**：正常时日志里 `launchd` 不应再出现 `hit 100000`，同类操作时 `iOS:launchd` 占用应明显下降。若仍 >100%，陷阱不是主因，要抓 `launchd` 调用栈。若开机异常，先回退 `patch_corecrypto_until_exec`。
- **v37 实测**（2026-12-27 08:05–08:16，背夹，AUTO）：433 个 ≥10 fps 窗口，138 个低于 30，p10/25/50/75/90/max 为 23.0/29.0/34.7/46.5/54.0/61.4，交换到显示中位 5.65 ms。场景与 v36 不同（无边记、Safari 视频、相机），不能当退步。功耗采样 2.0–9.6 W。Safari 加载时可用内存最低约 2.2 GB，触发过一批后台服务清理。`cc_fips_test` 开机自检仍有 100 万次以上陷阱，属一次性正常现象，不要给它打补丁。声音、视频播放、翻译语言包下载正常，亮度滑块仍无效。
- **帧率减半的根因（真固件反汇编）**：`AppleInternalDisplay::heartbeat_rate`（`0x18426a874`）优先用 `CA_HEARTBEAT_RATE`。`SupportsPerseus` 机型在 `update_display_limits`（`0x1844717e4`）置标志 `0x10`/`0x100`，于是 `hardware_minimum_frame_duration`（`0x184279df8`）返回 2 拍，`preferred_frame_duration`（`0x1843648f8`）返回 4 拍。不设环境变量时 QuartzCore 自己会取半个刷新周期作一拍。旧代码按刷新率给 120 拍，Duo 就只有最高 60、常规 30；给 60 拍则为 30（v32 实测 30.7）。iPhone14,7 没有这条规则，所以上游不受影响。
- **v38 判读**：日志应有 `display beat 240 a second for a 120 Hz screen`，`the display: N frames` 应出现明显高于 61 的值。若出现但低于 30 的窗口不减少，瓶颈就在单帧 CPU/GPU（v37 每帧 GPU 约 7–14 ms，120 帧只有 8.3 ms）。若异常，只需回退 `heartbeat_rate`。
- **v38 实测**（2026-12-27 08:43–08:53，背夹，AUTO，bd592eea）：日志确认 `display beat 240`。396 个活跃窗口，100 个低于 30，p10/25/50/75/90/max 为 23.8/29.1/48.5/64.0/79.4/120.0（v37 中位 34.7、最高 61.4），交换到显示中位 4.7 ms。功耗采样 3.6–12.4 W。仍有几分钟中位只有 33–36 帧，其中一分钟影子拷贝约 29 GB。
- **后台服务误杀（v39 主攻）**：清理空闲服务的次数 v36 为 2、v37 为 136、v38 为 167，当时可用内存仍有 2–3 GB。原因是安卓 swap 占用 ≥45% 就触发，`duo_headroom` 没管住这条路径。被清理的有 `MobileAsset.DownloadService`、`STExtractionService`、`translationd`、`appstored`，以及苹果账号相关的 `akd`、`appleaccountd`、`cdpd`。它们会马上被 `launchd` 重新拉起，v38 有一次 `launchd` 184%、整机 12.4 W。**它导致翻译下载卡住只是推断**，由 v39 验证。`SequoiaTranslator` 持续约 100% CPU 的原因未知。
- **v39 判读**：前台时日志里 `shed at memory level` 应接近 0（离开屏幕 30 秒后仍会清理）；看 `launchd` 占用、翻译下载进度、可用内存最低值。若可用内存明显变低或卡顿变多，回退 `hold_daemons_on_screen` 即可。
- **v39 实测**（2026-12-27 09:08–09:19，AUTO，15188cc0）：`shed at memory level` 为 0 次（v38 为 167）。251 个活跃窗口，p10/25/50/75/90/max 为 13.7/24.0/40.8/68.3/88.1/118.0，场景混合，不能直接与 v38 比。可用内存 2.12–3.27 GB。功耗最高 12.4 W。
- **`launchd` 空转（v41 日志已找到根因，v42 修复 `尚未验证`）**：两组 `launchd busy` 都是 `SequoiaTranslator` 在 `-[AADeviceManager _activate:]` → `_activateXPC:reactivate:` → `_ensureXPCStarted` 里不停查找 `com.apple.AudioAccessoryServices`（耳机配件服务，随 `com.apple.cloudpaird` 被我们裁掉），失败后无间隔重来，`launchd` 约 208% 是它的另一头。不要直接恢复 `cloudpaird`（无蓝牙时它自己会空转，见 `launchd.go` 注释）。以下是 v39 时的记录：09:15–09:17 几乎没有画面时仍有 7.3–7.7 W，`launchd` 204–210%、`SequoiaTranslator` 100%、`logd` 13%。v36、v38 开翻译时也有。**v39 证明它不是误杀后台服务造成的**，也没有进程反复重启（最后的进程号只到约 304）。原因未知。
- **v40 判读（空转）**：日志搜 `launchd busy`，会列出最忙的线程和旁边的进程；紧跟着的 `ikernel: thread ... pc ...` 与 `frame N` 用云端 `ipsw dyld a2s` 反查。开机 2 分钟后才触发，每次开机最多 2 组，间隔 3 分钟。抓栈时 `launchd` 会短暂停顿。
- **怎么读这份档案**：每个问题为什么这样怀疑、为什么选这个测试、怎么排除别的可能，写在 [开发日志 5.23](./DEVELOPMENT_LOG.md)；通用步骤在开发日志 2.1。改方向前先看那里，新一轮排查也照同样格式补记。
- **Duo 设置整理（v51，`尚未验证`）**：用户要求做 Duo 专用版，补回被隐藏的功能，收起不用的。
  - **根因**：界面写 `== Device.PHONE`，而 Duo 是 `Device.DUO`；底层多数已用 `phone()`（两者都算）。**以后新增或合并上游功能时，先问 Duo 能不能用，能用就写 `phone()`。**
  - **已打开**：麦克风、相机总开关、系统音效、剪贴板互传、快捷操作和悬浮按钮、画中画、右缘返回、屏幕固定、划掉任务时停止 iOS、启动卡住时的帮助按钮。除相机与右缘回主屏外，默认都是关的。
  - **故意没开**：界面大小、画质与像素对齐（会破坏原生 3x）；灵动岛（iPhone 14 专用改造）；状态栏、底部留白和导航栏（会缩小画面，未评估 Duo 几何）；安全模式（用 CPU 绘制）；广角镜头（Duo 相机走自己的倍率逻辑）；CarPlay、Sileo（未在 Duo 上评估）。
  - **精简方式**：iPad、Mac、Watch、TV、HomeView 未安装时收进“其他系统”一行，**不删代码**：它们没安装就不运行，不占性能；删掉会让合并上游 `tiann/iDroid` 时大量冲突。
- **全面体检与上游对比（2026-12-27，v56 已发布但用户尚未安装；没有出新包，产品代码未改）**：
  - **规模**：分叉点 `f24c02b3`（12-23），我方多 187 个提交，上游多 327 个（截至 `df9f5722`）。模拟合并有 **43 个文件冲突**。我方真正独有的运行代码约 `kernel/` 2,000 行、`fwprep` 1,300 行、`app/` 700 行、`gpu/host` 280 行；其余多为提前移植的上游改动、测试和文档。**臃肿主要不在运行时。**
  - **最大的浪费是“空转等活”（上游 `#3547` 的设计，不是我方写的；修法 `尚未验证`）**：`shm::spin_for_change` 让线程睡前先盯最多 200 微秒。按 `probe_v68_wait.py` 录音（v54，取样，仅统计被录的程序），它占全部 CPU 周期 **2↔3 约 24%、3↔4 约 19%**，其中空闲工作线程 20.5% / 16.2%，等 Mach 消息 3.8% / 3.2%，主要在 `backboardd`。
  - **为什么认为能省又不掉帧**：`start_worker` 只叫醒 `g_idle` 链表头，即最后睡下的线程；但现在每个空闲线程都在盯，录音里 `backboardd` 有 10–11 个线程做过这件事。候选改法：**只让链表头盯，其余立即睡**。能省多少未知，不要直接写成“省 24%”。
  - **不要直接关掉**：上游在 SM-X730 上实测 `--rcv-spin 0` 使拖窗口从约 100 帧掉到约 75 帧，100 微秒只剩四分之一收益。违反“不牺牲帧率”的前提。
  - **渲染进程的另外两处**：`mali-mem-purge`（驱动不断归还显存）占 2.5–4.4%；`rvg-ring0-*` 里同一个驱动系统调用约占 3.5–5%，**推测**是共享内存缓存同步（v55 一分钟 `rt-shared-flushed-bytes` 增加 38 GB，这是声明的范围，不是真复制了 38 GB；计时增加约 1.2 秒）。
  - **我方诊断日志**：v55 整份 `ikernel.log` 只有 908 行，几乎都有次数上限。`backboardd` 与桌面里带系统日志函数的调用栈各约占自身 1%，不全由我方的 `OS_ACTIVITY_DT_MODE` 引起。删日志**不会**带来可感的流畅度。原彩查清后可去掉 `backboardd` 的那一项。
  - **整理**：23 个已有结论的一次性脚本移入 `tools/xring-ksu-module/archive/`（没有删除；旧提交的下载链接不受影响）。仍在用的是 `frames`、`layers`、`pages`、`wait`、`undo_v56_pages`、`probe_lhasa_displays`。它们都不进安装包。
  - **保留待查，不要凭感觉删**：1,059 行的 `Keep-two-plane-XR10-IOSurfaces…` 补丁（v21 起主画面走单平面，但没证明别处不用）；`RearDisplayProbe`（外屏双屏预览未解决）；`--display-linear`、`--half-refreshes`、`--no-collector`、`--no-gpu-work-hint`（回退开关，平时不花时间）。
  - **上游可借鉴，按顺序**：

    | 上游 | 作用 | 对本机的判断 |
    | :--- | :--- | :--- |
    | `#5301` | 图形通信改用共享内存；刚用完的画面块短暂留着再用 | 最对症：可能减少 `mali-mem-purge` 和来回唤醒 |
    | `#5338` | 图形共享内存零拷贝（DMA_BUF） | 可能去掉缓存同步；本机驱动能否导出未知，不支持时会自动退回 |
    | `#5318`、`#5328` | 显示提交不再堵住渲染队列；绕开图像中转站 | 上游在高通机上实测有效。本机交换到显示中位约 4–5 ms，没有证据说明在这里堵，收益未知；与我方 `resize`、Mali 缓冲用途改动冲突，须人工合 |
    | `#5233` | 异步归还画面 | `#5301` 的前置，一起看 |
    | `#4633`、`#4632`、`#3676` | 后摄变焦走 `CONTROL_ZOOM_RATIO`、更清晰的预览与照片、点按对焦 | 对应用户说的 3 倍发糊 |
    | `#4964`、`#4797` | 减少事件系统调用、回收闲置命令缓冲 | 小而独立，可随同步带入 |
    | `#4580`、`#5014` | Mali 特定驱动的花屏绕行 | 只认准特定驱动版本，不照搬 |

  - **推荐顺序**：① 用户测 v56；② v57 只改“只让链表头盯”，随后做 iOS 专用模式；③ 单独做一次上游同步（另开本地分支，43 个冲突逐个合，先不改行为），通过后再逐项开启图形改动；④ 相机变焦。每版仍只改一个性能变量。同步时必须保住 FAILED_ATTEMPTS #9（渲染目标不进线性导入内存）与原生 3x。
  - 判断依据与方法见 `DEVELOPMENT_LOG.md` 5.37。
- **“双系统 / 更底层”可行性（用户 2026-12-27 提问；只查公开资料，没有动代码，也没有在手机上试）**：
  - **结论**：不是物理上做不到，已有同类先例；但在这台手机上没有现成方案，**现阶段不建议作为主线**，也不要让用户拿主力机刷机。
  - **路线 A，真双系统（苹果公开源码的 XNU 直接跑在硬件上）**：先例是 [`GIT-LINCC/nx789j-hakios-ios26`](https://github.com/GIT-LINCC/nx789j-hakios-ios26)（红魔 10 Pro，A/B 槽，可见历史 11-22 至 12-27 共 864 个提交，且首个提交已是完整栈；效果是其自述）。本机要补：① 能启动自制镜像，即引导锁已解。档案只记了“临时 KernelSU Root”，**引导锁状态未核实**；外媒说 18 Fold 有非官方解锁，似乎靠漏洞，细节与修补情况不明。② 玄戒 O3 的显示、存储、触控、供电、温控、相机、基带驱动要逐个写，没有查到公开先例。③ 显卡：先例用高通的开源驱动 Turnip，Mali-G2 在 Mesa 中没有查到支持（26.2 说明列到 G1），本项目的 PanVK 也已证伪。
  - **路线 B，把 XNU 当 Linux 模块装入（最值得长期关注）**：[`AFK-surf/xnulinux`](https://github.com/AFK-surf/xnulinux)。安卓的 Linux 和驱动照常工作，理论上不必换系统。但 README 只验证了 arm64 电脑和虚拟机上的 macOS，没有提到安卓或 iOS；要求 4K 页、PAC、48 位地址、`TCR2_EL1.PIE` 关闭、**至少 16 GB 内存并给它预留 8 GB 连续内存**，还要改开机参数。本机 `MemTotal` 15 GB，直接照搬不够。
  - **路线 C，虚拟机**：比现在多一层，显卡还要转发，对流畅度通常不利；本机是否开放 `/dev/kvm` 未核实。
  - **路线 D，“像双系统”的专用模式（推荐，现有架构可做）**：让 iDroid 可设为安卓默认桌面、开机直达，使用期间暂停不需要的安卓后台，并保留一键退回。`AndroidManifest.xml` 目前**没有** `category.HOME`，也没有开机启动。它改善体验和后台干扰，**不能许诺帧数**。
  - **为什么更底层也不等于不卡**：iDroid 的程序本来就由 CPU 直接执行，不是 CPU 模拟。已定位的长停顿主因是桌面反复拆建小组件（5.36），换内核仍会做同样的事；每帧 GPU 工作量也不变。能省的是系统调用、线程唤醒和安卓合成，份额未知。
  - **规则**：不引入这些仓库里与激活、设备身份、应用加密有关的内容；可参考的是内核、驱动、图形思路。XNU 源码是 APSL，按 `AGENTS.md` 不得抄进本仓库。
- **看不见的外屏在陪画，v59 修正铰链角度**：过程见 [开发日志 5.41](./DEVELOPMENT_LOG.md)。
  - **现象（日志实测）**：用内屏时 iOS 反复打开外屏并给它画画面，画完就被我们丢弃。v57 至少 2048 帧、v55 至少 512 帧；v51、v52、v53、v54、v56 只有 4–8 帧。用户确认没有折叠、锁屏或拉通知栏。
  - **原因（代码吻合，`尚未验证`）**：SpringBoardFoundation 的默认设置是离开 175 度就算开始合上，铰链转速超过 40 度/秒就提前点亮另一块屏。小米平放时只报 177–179 度，离 175 只差两三度；整度跳动一次，按瞬时算就是上百度/秒。
  - **看 v59 日志**：`the host's hinge ran from A to B deg` 是小米原始角度范围；`the outer display drew N frames meanwhile` 应当消失，`RequestPowerChange display=0 on=1` 应只在开机出现一次。若外屏仍被点亮而 iOS 收到的一直是 180，则铰链不是原因，改查 `SBDisplayContentModeCoordinator` 的其他触发者。
  - **注意**：即使外屏问题修好，露出 4 屏仍可能卡（v56 没有外屏问题，也有 7.1–8.5 ms）。届时用 `m2v-costs` 继续查。
  - **开机左半屏小组件**：v57 的 `duo-13` **真机证伪**，仍空白（FAILED_ATTEMPTS #27）。补丁暂留，不与本版变量混改；真因未知。
- **v57 真机结果与 v58**：过程见 [开发日志 5.40](./DEVELOPMENT_LOG.md)。
  - **2↔3 变好，4 屏仍卡**：卡顿与 GPU 每帧 8–15 ms 同时出现，那时从交画面到上屏中位常为 20–25 ms，GPU 排队。3↔4 后半程自己回到约 102 帧/秒，GPU 约 7.5 ms。
  - **新线索（只是相关，`尚未证实`）**：慢的时段每帧多约 23 MB 的“影子复制”，约等于一张内屏大图（2007×2853×4）。复制本身多半不是 GPU 时间的大头，但它能指出是哪种效果。
  - **代码里已确认的缺口**：`render_encoder.rs` 的 `in_place_color` 在没有 `own_inputs()` 时直接放弃。Mali G2 走 `shader_tile_image`，`own_inputs()` 为假，所以“用纹理读自己像素”的绘制一律先复制；`[[color(n)]]` 读取不受影响。**卡顿时是不是它，还不知道。**
  - **v58 日志怎么读**：`own pixel, input would do` 占多数 → 让 tile image 支持 `in_place_textures`，省掉复制；`fetched colour` → 查那条管线为什么没有原地读取；`whole texture` → 是模糊金字塔，查逐级复制；若慢时没有大复制，直接看 `m2v-costs` 里最贵的步骤。
- **v56 真机结果与 v57**：过程见 [开发日志 5.39](./DEVELOPMENT_LOG.md)。
  - **v56 有效但不够**：2↔3 稳定段每 5 秒约 403–487 帧（v55 差时 256–388），但仍有 148、282 毫秒的停顿；3↔4 约 484–509 帧，几乎没变。用户体感：1–3 屏顺了一点，滑到 4 屏“十分卡顿”。
  - **4 屏的主要嫌疑是 GPU 快满**：每帧 GPU 约 7.1–8.5 毫秒，120 Hz 的预算是 8.3 毫秒；2↔3 只有 4.9–6.0。这是 v57 之后的首要流畅度目标。
  - **发热（没用背夹）**：滑动 9.7–11.5 瓦，电池 33→38.7 °C，CPU 大核 72–80 °C；静置 1.2–1.7 瓦。
  - **开机左半屏小组件空白**：反汇编推断，`setVisiblePageSlots` 后没有人调用 `updateAppearanceStateForPageViewControllers:`，小组件页要到下一次滑动才收到“已出现”。v57 照苹果旋转后的做法补上。**原因来自代码推断，没有真机日志直接证明**，`尚未验证`。若 v57 仍空白，下一步查小组件宿主与 `chronod`（它每次开机都会 brk 一次，v53–v56 都有，v53 之前未查）。
  - **v57 判读**：和 v56 比两段的帧数、最长一帧，以及 `backboardd` 的 CPU 和功耗。帧数降了就撤掉空转改动（前提是不拿帧率换功耗）。预期省电有限：同时盯着的线程估计平均不到两个，因此省下的上限约为总 CPU 开销的一成以内。
- **计划：专用辅助模块（用户 2026-12-28 提出，尚未写）**：等 iOS 流畅且低功耗后，用户打算关掉现有的美化模块，换成 iDroid 专用的，并腾出内存。
  - **基础已有**：手机上在跑 `idroid-boostd`。做法是扩充它，不另起一个；**可以做成 KernelSU 模块 ZIP**：用户指出别的模块包都能刷，旧禁令的依据有误，已解除（失败记录第 4 条）。
  - **用户提供的可刷样本 `dshperf v1.0`（2026-12-28，第三方，不入库）**：ZIP 结构和我们的一致，`customize.sh` 只设权限，没有申请免重启安装；我们的包没有发现结构错误。
  - **`xring_o3_daily_powermod v2.0.1` 静态分析（2026-12-28，用户提供，第三方，不入库）**。过程见 [开发日志 5.69](./DEVELOPMENT_LOG.md)。
    - **没有主动降频**：配置里 `CAP_PCT_*`、`GPU_CAP_PCT` 全是 100，`dev.idroid.panel` 又在它的 `games.list`，前台时走 `restore_all`。
    - **但可能把低上限锁住（待证实）**：它启动时把当时的 `scaling_max_freq` 当“原始值”存进 `orig.freqs`，之后进入游戏名单应用和亮屏时写回。若启动时小米正在限速，就会把临时上限固定下来。v76–v79 的 45 条记录里 cpu0 恒为 2745、cpu4 恒为 2544，cpu8 在 3148/3273/3878 间变化；两种解释（被锁住 / 小米固定策略）都符合。
    - **`dshboost`（同模块自带的 ELF）**：每次触摸把 `top-app` 的 `uclamp.min` 写成 100，并把 `gpufreq_core` 的 `min_freq` 抬到 `max_freq`；事件流停 150 ms 或满 3 秒后还原。**更正**：用户的 `dshboost.conf` 是 `150 100 0`，第三项为 0，**不动显卡**，只抬处理器请求。滑动时处理器请求等于反复拉满，也干扰了以往的功耗数据和 v77 的 ADPF 开/关对照。它的写入同时说明：需求拉满时大核仍到不了 2.54 以上，所以那是硬上限，不是“没提速”。
    - **`service.sh` 会停掉小米温控 `mi_thermald`**：违反用户自己定的“禁止关闭温控”，已告知用户。
    - **新证据（DeepSeek 在手机上读到的，2026-12-28）**：`/data/adb/service.d` 的 `91` 脚本每 60 秒写 `policy8 scaling_max=3878400`、`top-app uclamp.min=20`，亮屏时把 L3 锁在 1593600000。**3878400 正是 v76–v79 日志里 cpu8 的上限之一**，所以超大核的上限至少有一部分是这个脚本写的；cpu4 的 2544000 是否也来自用户脚本，还要看原文。
    - **手机端由 DeepSeek 执行**：任务单在 [`tools/xring-ksu-module/DEVICE_TASKS.md`](./tools/xring-ksu-module/DEVICE_TASKS.md)。她的报告（第三方，不入库）中“重启后先进小米”被当成缺陷，**那是有意的设计**（用户要求硬重启能恢复），不要加开机自动打开 iDroid 的脚本。她指出的“划掉任务会重启 iOS”已修：设为默认桌面后忽略“划掉即停止”，随下一版发布。
    - **已查清（2026-12-28 真机）**：cpu0/cpu4 的 2745600/2544000 在 powermod 启动前就存在，用户的脚本都不写它们，来源是小米系统；写入 `cpuinfo_max_freq` 后 cpu4 立刻被压回 2544000–2668800。cpu8 由 powermod 写回的 3148800 和 `91` 脚本的 3878400 交替。
    - **温控仍是停的**：`mi_thermald=stopped`，任务结束时又恢复成了停止状态。三簇的 `scaling_min` 也比任务前高（1065600/1142400），待复查。
    - **DeepSeek 的下一份任务**：[`DEVICE_TASKS.md`](./tools/xring-ksu-module/DEVICE_TASKS.md)。
    - **`dshperf` 对 iDroid 的“游戏满血”实际不生效**：`dev.idroid.panel` 虽在 `games.list`，但脚本只识别 `dsh_app` 在前台，且已不再写 uclamp。它也不负责降频，可排除。
    - **以后的专用模块不能与它同时管同一批节点**，否则会互相覆盖。
  - **顺序**：先由 v81 确认流畅度，再一次只读记录“美化模块全开”与“全关”两种状态的内存和处理器占用，最后才写功能。不要先许诺能省多少。
  - **边界不变**：不锁频、不关温控、不用 `uclamp.min`、运行期不 `drop_caches`，改动退出即还原、重启即失效。
- **v81：iOS 作为默认桌面（第一步已写，真机 `尚未验证`）**：过程见 [开发日志 5.68](./DEVELOPMENT_LOG.md)。
  - **用户 2026-12-28 的决定**：桌面直接做；必须有随时回小米的入口；**iOS 锁屏不做了**（不要再打开 `LockScreen.LOCK_PREF`）。这台手机是用户的测试机，不是主力机。
  - **开关**：设置 → 导航与操作 →“把 iOS 设为手机桌面”。打开后启用 `HomeActivity`、安装“返回安卓”图标、跳到系统的默认桌面选择页，由用户选 iDroid。关闭即停用入口，系统恢复原桌面。
  - **规则（`AndroidHomeState`）**：主页键回到**上次用的**桌面。用过 iOS 且没有退回小米，就进 iOS；在 iOS 画面上按主页键则回小米；手机重启后先进小米；连续两次打开后没站稳也进小米。
  - **v81 真机结果**：开关、图标安装、从其他应用按主页键回 iOS 都成功；**退回小米全部失败**。HyperOS 桌面发现默认桌面不是自己就立即退出（日志 `desired home has started, only kill self`），系统又拉起默认桌面，形成死循环。
  - **v82 的改法**：退回时先停用 `HomeActivity`，系统自动把默认桌面还给小米，再启动小米桌面；进入 iOS 时重新启用，并经 Shizuku 或 Root 把默认桌面要回来（`HostPrivilege.run`）。没有这两种权限时，主页键留在小米，直到用户重新选择。**“要回来”的命令在 HyperOS 上未验证**。
  - **四种退回方式**：iOS 里的“返回安卓”图标、安卓的回桌面手势、快捷操作里的“返回安卓桌面”、重启手机。
  - **图标怎么通信**：往 `Media/iDroidShare` 移入 `home-<uuid>` 空文件，`GuestShare` 监听后回调 `MainActivity.leaveToAndroid()`。面板不在前台时不响应，启动前留下的旧请求直接删除。
  - **没做**：暂停安卓后台（仍要先测占用）。半折、帐篷仍待用户描述现象。
- **已批准的计划：iOS 专用模式（用户 2026-12-27 同意，排在 v57 之后，排在 4 屏之后；尚未写代码，`尚未验证`）**：
  - **用户的条件**：手机只有临时 Root，没有永久解锁引导锁。用户看重“出问题硬重启就恢复”，所以**这是设计要求**。
  - **硬重启能恢复与不能恢复的**：临时 Root、运行中的进程、内存里的冻结会消失；**默认桌面设置、`pm disable`/`pm suspend`、写入 `/data` 的文件和分区改动不会恢复**。因此禁止用 `pm disable`/`suspend`、禁止改系统设置来暂停应用，更不写分区。
  - **第一步（不需要 Root，可行性高）**：新增独立的桌面入口，默认停用，由设置开关启用，再由用户在系统里选它为默认桌面。不要把 `category.HOME` 直接加到 `MainActivity`。入口只做转发：模式开启时进 iOS，否则打开小米桌面。
  - **重启即退出**：记录本次开机的标识；开机标识变了，入口就转去小米桌面，模式自动关闭。这样默认桌面设置虽然还在，手机也能正常用。代价是**不会开机直达 iOS**，要用户点一次；这是有意的取舍，以后要改须先问用户。
  - **防死循环**：iOS 短时间内连续启动失败两次，也转去小米桌面。另在快捷操作里放“退回小米桌面”。
  - **第二步（用 Root，先量后做）**：先只读测量安卓后台在滑动时占多少处理器和内存，占比很小就不做。要做则只用重启即失效的方式，退出时立即解除；电话、短信、闹钟、输入法、蓝牙、用户选定的聊天软件不得暂停。`idroid-boostd` 已有一次性的后台清理（`am kill-all` / `am kill`），不要重复叠加。
  - **已有基础**：`HostPrivilege`（Root / Shizuku）、屏幕固定、`BackgroundService`。
  - **待真机确认**：HyperOS 是否允许选它、第三方桌面下全面屏手势是否可用（旧版小米系统有此限制，新版未查到说明）、折叠展开时是否会跳回、最近任务是否正常。锁屏密码仍由安卓负责，不绕过。
  - **用户 2026-12-28 追加的需求（只做了代码核对，尚未写代码）**：① 说明内存和显存怎么分配；② 锁屏也用 iOS 的；③ 帐篷、悬停等半折姿态。
    - **锁屏**：安卓不允许普通应用替换系统锁屏，也不绕过小米密码。可做的是过了小米锁屏后先进 iOS 锁屏，`LockScreen.LOCK_PREF` 与 `lockReceiver` 已有。`MainActivity.lockScreen()` 要求 `phone`，设置项也只在普通 iPhone 分支里，**已核对 Duo 两处都走不到**，所以功能现成但被藏了起来。计划 v81 对 Duo 打开（默认关闭），需真机验证内外屏息屏、亮屏。
    - **半折姿态**：铰链角度已实时传给 iOS，状态分三档（<30、30–150、≥150 度，`kernel/iokit.cpp`）。半折时 `hinged=-1`，由 iOS 决定亮哪块屏。没有专门适配，也没有真机记录，`尚未验证`；先让用户半折各停几秒并导出日志，再决定改什么。
  - **临时 Root 对“更底层”的影响**：Root 不等于解锁引导锁。真双系统仍要能启动自制镜像；`xnulinux` 的内存预留要改开机参数，临时 Root 做不到。原判断不变。
- **2↔3 长停顿的主因：小组件页（1 屏）每次滑出就全拆、滑回就全建（v56 修复已验证，部分有效）**：过程见 [开发日志 5.36](./DEVELOPMENT_LOG.md)。
  - 证据（v53 的 `idroid-wait.xz`，2↔3）：每来回一次，`-[SBFolderView updateIconListIndexAndVisibility:]` 先拆掉小组件页的全部图标（约 8 ms），滑回时 `-[SBHTodayViewController setContentVisibility:]` 在**同一帧里**全部重建（40–75 ms，约 1.4 亿周期）。它单独占长停顿（>40 ms）的约 42%–52%；资源库同样被拆建，另占约 7.5%。
  - 原因：iOS 有“屏幕外额外保留多宽”的规则（`additionalScrollWidthToKeepVisibleInBothDirections`），没有任何地方给它设值，所以是 0。
  - 修法（`tools/fwprep/cache.go`，`0x1C4E26E34`，`duo-12`）：只在有“图标页之前的页面”的视图（也就是桌面，不含文件夹）里，两侧各保留一屏宽；内屏是两页，外屏是一页。
  - 装回旧 APK **不会**撤销它（写在系统文件里）；撤销用 `tools/xring-ksu-module/undo_v56_pages.py`，先关 iDroid。`redo` 可重新打开。
  - 要留意：桌面多留约两页视图，可能略增内存；屏幕外的小组件可能被当作可见而多更新。看 v56 的功耗与 Jetsam。
- **滑动途中桌面被自己的内核停住 70–77 ms（v55 已修，但不是主要原因）**：过程见 [开发日志 5.35](./DEVELOPMENT_LOG.md)。
  - **v54 真机结果**：用户说“34 确实顺一点了，23 反而很卡”。5 秒窗口帧数：3↔4 从约 71 升到 **97–106**，2↔3 从约 78–93 升到 **89–96**。v54 有效，保留。2↔3 平均帧数没有变差，但每个窗口都有 **76–87 ms** 的长停顿，3↔4 多为 37–60 ms，所以 2↔3 现在更显卡。
  - 原因一（v55 修）：ikernel 的共享内存块积累到阈值时，由“恰好来申请的程序”当场读遍所有进程的 `/proc/PID/maps` 做回收，每次停 70–77 ms，滑动时正好是桌面主线程。改由第一个进程里的后台线程回收。
  - 原因二（未修）：翻过半页时，iOS 会把将要露出的整页小组件重新建一遍，主线程连续算约 2.5 亿周期、40–95 ms。用户指出“滑 2↔3 时会带出 1 和 4”，与调用栈一致。
  - **判读**：日志应有 `memory entries: collection N beside the programs took ... ms`；2↔3 的 `swap rhythm ... longest` 中 70 ms 以上的应减少，**40–60 ms 的停顿预计仍在**（原因二）。
  - **回退**：`files/duo/ikernel.args` 加一行 `--no-collector`。
- **iOS 主动把滚动降到 80 帧，与固定 120 Hz 的屏对不上（v53 检测，v54 修复，真机有效）**：过程见 [开发日志 5.34](./DEVELOPMENT_LOG.md)。
  - 3↔4 屏的帧间隔集中在 8.3 与 **12.5 ms（80 帧）** 两个值，后者成串出现；桌面自己的滚动节拍（`CADisplayLink`）也一样，所以是 iOS 选的，不是没画完。2↔3 屏绝大多数是 8.3 ms。
  - 根因：QuartzCore 按机型认定 Duo 是自适应刷新屏，以半个刷新为一拍（v38 起心跳 240），允许 3 拍的画面。安卓屏固定 120 Hz，80 帧只能显示成“一拍、两拍”交替。
  - **v54**：给 Duo 的所有 iOS 程序设 QuartzCore 自带的 `CA_DISABLE_APT=1`，同时心跳回到刷新率（120）。**两者必须一起改**，只改一个会减半或加倍。此后要 80 得 120，要 60 仍是 60，与 iPhone14,7 走同一条路。
  - **判读**：日志应有 `display counts in whole refreshes, 120 a second`；`swap rhythm` 新增的 `N of them one and a half` 应从约四分之一降到接近 0，`1 beat` 占比上升。若最高只有 60 帧，说明两处没有同时生效。
  - **预期管理**：3↔4 每帧 GPU 约 9.2 ms，仍略超 8.33 ms，去掉 80 帧这一档后可能露出 GPU 上限，不保证满 120。帧数上升时耗电也可能上升，要看每帧耗电。
  - **回退**：在 `files/duo/ikernel.args` 加一行 `--half-refreshes` 后重启 iDroid，不必换安装包。
- **抬高顶层时钟无效（v53）**：过程见 [开发日志 5.33](./DEVELOPMENT_LOG.md)，证伪记录见 [#25](./FAILED_ATTEMPTS.md)。
  - 四段交替对照：71/71/72/73 帧，每帧 GPU 不变，耗电约 +19%，用户体感没有变化。**这条线结束。**
  - 3↔4 每帧 GPU 约 9.2 ms，若一直不停应有约 108 帧，实际 72 帧，GPU 约三分之一时间空闲。
  - 当时怀疑合成程序一帧中途在等待，已被 `probe_v68_wait.py` **推翻**：停顿都在两帧之间，见上一条。该手机的 `simpleperf` 不支持睡眠记录，只有运行采样。
- **顶层时钟的对比结果（v53，`idroid-gpuclock.txt`，“是瓶颈”的推断已被上一条证伪）**：过程见 [开发日志 5.32](./DEVELOPMENT_LOG.md)。
  - 同一次记录里，显卡忙时：iDroid 核心中位 652、**顶层 238（98% 的时间）**；滑小米桌面时核心固定 518、**顶层固定 748**。
  - 差别来自**下限**：小米桌面时 `gpufreq_top/min_freq` 被抬到 748.8 MHz，iDroid 时是 238.74；两者的核心下限都是 518.4。上限和 GPU 热限制都没有动作（`0/16`、`0/18`），不是降温造成的。
  - 控制者是玄戒自家的系统服务（进程名 `vendor.xring.ha…`）：一个进程持有两个时钟的 `min_freq/max_freq`，另一个持有 `userspace/set_freq` 与 `linked_freq_disable`。系统里有 `vendor.xring.hardware.perfflinger`、`vendor.xiaomi.hardware.uniperf`。
  - Termux 忙时也出现 `576/238`，所以**很可能是小米桌面得到了特别照顾，而不是 iDroid 被单独压制**。还没有测普通第三方应用滑动。
  - **矛盾点**：`gpufreq_top/gpufreq_usage` 累计里 238 的份额极小，与采样不符，单位和统计口径不明，不要引用它下结论。
  - **下一步**：`probe_v68_topclock.py` 在同一次滑动里交替“平时 / 顶层下限 748.8”，每段 12 秒，比较帧数、每帧 GPU 和耗电。这是**唯一会临时改频率下限的诊断**，已向用户说明，由用户自己决定是否运行；**不代表放开“禁止锁频”，产品代码仍不得写频率节点。**
    - 抬高后每帧 GPU 明显下降：顶层就是资源库的瓶颈，再找正常接口（例如 API 36 的图形管线提示会话）去请求。
    - 没有变化：放弃这条线，直接减少绘制量。
- **GPU 的“顶层”时钟在 iDroid 前台时一直停在最低（v53，2026-12-27 14:56）**：过程见 [开发日志 5.31](./DEVELOPMENT_LOG.md)。
  - O3 的 GPU 有两个时钟：`gpufreq_core`（着色核心）和 `gpufreq_top`（按名称推测是给核心供数据的公共部分，**用途未经厂商资料证实**），两者上限都是 1593.6 MHz。
  - v52、v53 两次检测中，从 iDroid 第一帧到最后一帧，`gpufreq_top` 共 611 次采样**全部是最低的 238.74 MHz**，同时核心为 518–749。离开 iDroid 后数秒内出现 `748/748`、`979/979`。
  - 核心从 518 升到 749、内存从 1672 变到 10667 时，资源库最贵的几步（2048×2880 RGBA16F、256×360、288×384）**没有变快**；小尺寸 BGRA8 通道则随核心变快。与“被顶层时钟限制”相符，但还没有直接的对照。
  - **尚不知道是谁压住的**。候选：小米按应用的策略、我们自己的 ADPF 会话、热限制、只有系统动画才会请求提升。独享模式模块不碰 GPU，已核对脚本，可排除。
  - **下一步**：用户运行只读脚本 `probe_v68_gpuclock.py`，看小米桌面滑动时顶层是否升高，以及谁持有这两个时钟。**在此之前不要改代码；不锁频。**
  - 用户说明：测试时一直用散热背夹、没有开其他应用，所以这些功耗和温度读数**不能代表日常使用**，不要拿来下发热结论。
- **按页检测的结论（v52，2026-12-27 14:39）**：过程见 [开发日志 5.30](./DEVELOPMENT_LOG.md)。记录开关打开时测得，只能三段互相比较，或与同样开着记录的 v53 比较。

  | 滑动 | 平均帧数 | 迟到帧 | 每帧 GPU | GPU 频率中位 |
  |---|---|---|---|---|
  | 2↔3（App 页） | 68 | 24% | 6.9 ms | 518 MHz |
  | 1↔2（小组件） | 74 | 29% | 6.5 ms | 518 MHz |
  | 3↔4（资源库） | 68 | **49%** | **9.9 ms** | 576 MHz |

  - **3↔4 确认为 GPU 画不完**：120 Hz 一拍 8.3 ms，这一段平均就超了，同时桌面和合成线程的 CPU 反而最低。用户的判断正确。
  - **GPU 频率远没有用满**：`gpufreq_core` 上限 1593.6 MHz，滑动时多在 518–653，最高只见过 979。
  - **原因（代码层面确定，效果 `尚未验证`）**：`frame_hint` 只向安卓报“交画面到上屏”约 4 ms，低于目标 6.25 ms，等于告诉系统“很轻松”。GPU 在此之前的绘制没有计入。
  - **v53 判读**：`gpu-host.log` 应有 `gpu work: N frames, X ms of the GPU's a frame, … reported apart`；`reported apart` 接近 N 说明新接口被接受。再用 `probe_v68_pages.py` 重测，比较三段的 GPU 频率、每帧 GPU 和迟到帧，**同时比较功耗**。若频率不变，说明小米的电源服务不理会这个数据，**不要**改成锁频，转而减少资源库的绘制量。
  - **减少绘制的候选**（v53 之后再动）：每帧约 7 次 2007×2853 全屏通道（合计约 4.1 ms）；`2048×2880 RGBA16F` 约 1.5 ms；`288×384 RGBA16F` 单次约 4 ms，尺寸很小却很慢，值得先查。
  - 1↔2 和 2↔3 仍有 24–29% 迟到帧和 60–170 ms 的停顿，平均 GPU 不超一拍，**另有原因**，不要指望 v53 全部解决。
- **v52 实测：不是抢不到处理器（2026-12-27 14:11–14:15）**：过程见 [开发日志 5.29](./DEVELOPMENT_LOG.md)。
  - **用户按页面描述的卡顿**（桌面 1 小组件、2 和 3 是 App 页、4 资源库）：2↔3 最顺；2→1 会卡一下；**3→4 和从 4 往回最卡**。用户怀疑与液态玻璃有关。
  - **平稳段**：371–475 帧/5 秒。迟到帧平均约 18–22 ms，其中合成线程运行约 5 ms、等处理器约 0.4 ms；桌面主线程运行约 9–13 ms、等处理器约 0.4 ms。准时帧（约 8.4 ms）为 4.3 和 4.2 ms。
  - **能确定的**：平稳段几乎不等处理器，**不要**再去改大核绑定、优先级或 cpuset。例外是切到内屏后的头两段（等 5–15 ms），那是启动后台任务的竞争。
  - **不能确定的**：桌面在迟到帧里运行得更久，但时长也更长，按比例约 50%，与准时帧一样，所以**还不能说桌面主线程是原因**。合成线程大部分时间在睡，说明它在等别的东西。
  - **首要怀疑：GPU 画不完较重的页面**，`尚未验证`。活跃一分钟平均每帧 GPU 约 7.0–7.7 ms、34 个渲染通道，而 120 Hz 一拍只有 8.3 ms；这是各页平均，资源库的模糊很可能超过一拍。
  - **下一步**：`tools/xring-ksu-module/probe_v68_pages.py`（不用新包）。分三段滑动，记录每帧等 GPU 的时间、每个渲染通道的耗时、GPU 频率和各线程 CPU，再按页对比。它临时改 `gpu-host.args`，第二次运行时自动还原。
- **禁用 XGesture 后的实测（v51，2026-12-27 13:58–14:01）**：过程见 [开发日志 5.28](./DEVELOPMENT_LOG.md)。
  - **整屏重画：已证实并去掉。** 用户在 XGesture“按应用禁用”加入 iDroid 后，两次采样里 iDroid 两层和导航栏全部由 `FORCED CLIENT` 变 `free DEVICE`，`XG:side` 两层消失。142 像素圆角没有妨碍硬件合成，这条不用再查。
  - **帧数基本没变。** 平稳滑动的 7 段为 417–447 帧/5 秒（约 83–89 fps）；禁用前 v51 为 390–414，更早的 v49 为 407–451。所以重画**不是卡顿主因**，与 5.27 的预期管理一致。用户体感：“稍微顺滑一点点，真的就一点点”，与数据相符。X手势里的禁用建议保留。
  - **剩下的差距**：120 Hz 下每 5 秒约有 65–80 帧迟到一拍、15–25 帧迟到两拍，最长停顿 65–99 ms；开头三段只有 123–273 帧。`libgpuhost` 从收到画面到显示中位约 4–8 ms，没有明显堵在安卓侧。
  - **下一步：v52 的 `swap timing`**。判读：迟到帧的合成线程或桌面“ran”接近整帧时长 = 计算量太大；“stood ready”大 = 抢不到处理器，查调度和后台负载；两者都小 = 在等 GPU 或别的线程，查 `gpu-host`。`known` 为 0 表示读不到数据，不能下结论。
- **v51 实测与整屏重画的元凶**：过程见 [开发日志 5.27](./DEVELOPMENT_LOG.md)。
  - **朗读：已解决，条件是打开 iDroid 麦克风。** 日志有 `microphone: iOS has an audio input` 和 `speaker: sound begins (the app listens)`，`561145203` 不再出现。麦克风关闭时仍会无声，**不要**回头去查语音包或 `modelcatalogd`。
  - **整屏重画：已找到带模糊的图层**，是 `XG:side-LEFT-FrameLayout` 与 `XG:side-RIGHT-FrameLayout`（各有 2 块模糊区）。它们属于用户装的侧边手势 App **XGesture**（`com.slideindex.app`），窗口名与其公开源码 `SideOverlayWindowManager.kt` 一致。两次采样里 iDroid、导航栏等 7 层全部被强制。用户怀疑的 `miDuo_Next` 模块（`dev.dualpanel.tools`）里没有找到这个窗口名，不是这两层的来源。
  - **下一步（`尚未验证`）**：让用户在 XGesture 的“按应用禁用”里加入 iDroid，再跑 `probe_v68_layers.py`。预期这两层消失、iDroid 由 `CLIENT` 变 `DEVICE`。**这是手机侧设置，不需要新包。** 若仍为 `CLIENT`，再查 142 像素圆角的归属。
  - 若证实有效，可考虑在 iDroid 加一个开关，用 `Window.setHideOverlayWindows`（Android 12+）在前台隐藏第三方悬浮窗。它也会让用户的侧边手势在 iDroid 内失效，且对无障碍类悬浮窗可能无效，所以**先问用户，不要默认打开**。
  - **原彩**：过滤修好后，v51 仍只有 `Modules not ready: Caching …`（约 40 行），没有搭建阶段的行。不能确定是没执行，还是该级别日志没有输出；下一步先确认 CoreBrightness 普通级日志能否被看到。
  - 本次功耗面板里 28–31 W 出现在 iOS 尚未运行的 13:36–13:38，电流约 6–7 A，**很可能是充电读数**，不要当成耗电。
- **整屏重画的来源（v49 第二次检测，2026-12-27 13:29，最新）**：同一份状态里，iDroid 两层、`NavigationBar0` 和另外 4 个图层**都**是 `forceClientComposition=true`；停用叠加层的开关为 0（没有停用）。所以来源在 iDroid 之外。按 AOSP `Output::findLayerRequestingBackgroundComposition`，一个带背景模糊的可见图层会强制**它下面所有图层**走 GPU。**首要怀疑：有带模糊的系统或模块图层盖在 iDroid 上**（用户装有 `DUOAllStyle`，截图里有玻璃状状态栏胶囊），`尚未验证`。
  - 附近还记到 142 像素圆角 `roundedCorner{CornerRadius(…142…)}`，归属图层不明。圆角图层自身也会走 GPU，可能是第二个原因。
  - **下一步**：`tools/xring-ksu-module/probe_v68_layers.py`（只读，约 15 秒）按前后顺序列图层并点名带模糊、圆角的图层。拿到名字再决定：能关的让用户关，不能关的再研究 iDroid 侧。**不用为此构建新包。**
  - 滑动时多数 407–451 帧/5 秒，最后一段 531 帧/5 秒（约 106 fps）：硬件能接近满帧，但不稳定。
- **v49 实测**：排查过程见 [开发日志 5.25](./DEVELOPMENT_LOG.md)。
  - **朗读**：点喇叭时翻译 App 报 `Failed to change audio category … 561145203 "Session activation failed"`（四字码 `!res`，资源不可用）。iOS 里没有录音设备：麦克风默认关闭，而 **Duo 的设置页根本不显示这个开关**（`SettingsActivity` 只给 `Device.PHONE`，用户截图证实）。**怀疑**翻译按“边录边放”申请音频，缺录音设备而失败，`尚未验证`。需要 v51：打开“设置 → 硬件与权限 → 麦克风”，重启 iOS 后再试；日志应有 `microphone: iOS has an audio input`。
  - **流畅度**：全场 `colour plain`，内屏层仍为 `forceClientComposition=true`，所以强制者**不是**我们的调色圆角。滑动较好时 405–447 帧/5 秒（约 81–89 fps），后段 268–304 帧/5 秒（约 54–61 fps），与 v47 同一水平。不要再改颜色矩阵来求流畅。
  - **下一步**：`probe_v68_frames.py` 已加强，会列出哪些图层被强制或带模糊、iDroid 图层完整状态、“停用硬件叠加层”开关。可在 v49 或 v51 上跑，**拿到结果前不要再猜着改显示路径**。
  - **原彩**：仍未见内屏模块的搭建日志。`said_enough` 会跳过每行前 60 字，短句因此全部被当成同一句，第 12 句之后丢弃；已修，随 v51 生效。所以“v49 没有这些行”**不能**当证据。
- **v49 判读**（含 v48 的全部改动，v48 未安装）：思路见 [开发日志 5.24](./DEVELOPMENT_LOG.md)。① 流畅度：`ikernel.log` 切到内屏后应有 `display 1 is shown with its colour plain`，之后 `swap rhythm` 写 `colour plain`；再看 `idroid-frames.txt` 的内屏 `iDroid panel` 层：`forceClientComposition` 应为 `false`，最好变 `DEVICE`。若已为 `false` 仍是 `CLIENT`，圆角假设只对了一半，接着查 `ROT_180` 与缩放。② 原彩：搜 `colour backboardd`，按顺序看 `displays:`、`Display ID: …, UseSyncBrightnessTransactionForDisplay`、`is available`、`addContainer`、`display service`、`create display`，**内屏（ID 与外屏不同的那块）停在哪一步，哪一步就是断点**。③ 朗读：点喇叭后找 `speaker: sound begins` 与 `speech Sequoia…`。有前者说明声音已送到喇叭通道，查 App 播放端；没有则断在合成或更前面。
- **v47 实测**（2026-12-27 12:24–12:31）：
  - 画面缓冲带上了 `COMPOSER_OVERLAY`（日志 `composer overlay buffers`，usage 2304），没有黑屏花屏。但内屏所有层仍为 `CLIENT`，`iDroid panel` 层 `forceClientComposition=true`、`ROT_180`。
  - 颜色矩阵只由外屏（`display 0`）发出，从 1.000 渐变到 0.992/0.986/0.975，外屏一熄灭就停住；内屏一条都没有。残留的 0.975 超过 `ColorTransform.java` 的 0.01 门槛，于是整场都带 1 像素圆角。
  - 滑动时较好的窗口 350–436 帧/5 秒，用翻译时 220–283；最长间隔 52–99 ms。待机 1.3–1.9 W，语言包下载解压 4.0–6.1 W，电池 30.6–34.8 °C。
  - `sirittsd` 仍报 `UnifiedAssetFramework 5000`，并有一行 `Task finished … error: success`。**更正：v45、v46 也各有一行，且出现在外屏熄灭之前的开机阶段，不是用户点喇叭时，不能说明朗读有进展。**
  - **用户反馈**：中译日、中译英点喇叭都**没有声音**，译文能正常出现；流畅度与 v46 **没有区别，仍很卡**。
  - **v47 的朗读日志有缺口（v48 相同，但未安装）**：`speech_daemon` 把程序名写成 `SequoiaTranslate`，实际为 `SequoiaTranslator`，翻译 App 的朗读记录从未开启。v49 已修正，并新增 `speaker: sound begins`。v47 日志里没有翻译 App 的朗读行，**不能当成“它没报错”**。
- **v47 判读（已完成，留作参考）**：① 画面缓冲：`gpu-host.log` 应有 `composer overlay buffers`；`probe_v68_frames.py` 的 `composition` 里 iDroid 层应从 `CLIENT` 变 `DEVICE`，若仍为 `CLIENT` 看同一层的 `forceClientComposition` 等字段（内屏有 180 度旋转和 2007→1672 缩放，硬件未必接）。**黑屏**时在 `gpu-host.args` 写一行 `--display-linear` 退回，不要重装。② 原彩：搜 `colour backboardd`，看 `harmony available/active` 与 `Calling brightness control with whitepoint` 停在哪一步；查明后删掉 `colour_daemon`。
- **v46 实测**（2026-12-27 11:54–11:59）：`probe_v68_frames.py` 显示 iDroid 两层与其余层全为 `CLIENT`，`usesClientComposition=true`；缓冲名 `u771` = CPU_READ_OFTEN+采样+帧缓冲，没有 `COMPOSER_OVERLAY`。SurfaceFlinger 主线程 12%、`RenderEngine` 8%、`mali-mem-purge` 7%、`kswapd0` 7%，每秒换出约 2600 页；CPU 排队时间占比小，内存停顿约 1%，**不是 CPU 不够**。来源是 `63fec0ae`（v5）排查黑屏时去掉的，而黑屏的根因后来在 `3f9ef5a4` 另行修好，所以这个限制在专有驱动上从未单独验证过。
- **原彩通道（静态核对）**：`CoreBrightness` → `CAWindowServerDisplay setWhitePoint:` → `IOMFBDisplay::update_color_matrix` → `SetMatrix(9)`（选择器 55）。另一条 ICC 通道只在偏好项打开时用。v46 只在开机时收到一次外屏中性矩阵，卡在更前面，原因未查明。
- **朗读现状（v46 真机，2026-12-27 用户确认）**：中文译日语，点喇叭，没有声音。排查思路见 [开发日志 5.23](./DEVELOPMENT_LOG.md)。
  - 恢复 `modelcatalogd` **有局部效果**：`sirittsd` 的 4099（连不上服务）在 v45 日志有 6 行，v46 为 0。但接着换成 `UnifiedAssetFramework 5000`（锁不住 `com.apple.modelcatalog` 资源集），朗读仍不响，所以它不是唯一原因。
  - 使用翻译的那段日志里没有新的 `sirittsd` 行。日志只收报错类内容，所以只能说“没看到它报错”，**不能断定请求没到它那里**。
  - 新线索（`尚未验证`）：同一时段 `translationd` 查 `GryphonVoice`、`VocalizerVoice` 语音反复 `failed: 2`，而同一进程把 `MAQueryResult 2` 写作 `catalog not downloaded`。若两个 2 含义相同，就是语音目录没下载，日语没有可用的声音。v43–v46 都有 `catalog not downloaded`。
  - `LTTranslationDaemonErrorDomain 19` / `TranslationErrorDomain 16` 说的是英语⇄西班牙语语音模型不完整，用户用的是中译日，**不要再当朗读线索**。
- **更正（2026-12-27）**：此前写过“v46 的 4099 仍在”和“v46 滑动 400–436 帧/5 秒”，都是误读了日志包里的 `ikernel.previous.log`（上一次开机，即 v45）。v46 实际为 0 次 4099、121–385 帧/5 秒。**日志包里 `ikernel.log` 才是本次开机**，引用前先核对文件名。
- **v46 判读**：① 原彩：`light sensor` 应在内屏使用期间一直保持非 0；`ambient light` 的 x/y 不应再恒为 0.3127/0.3291；`display colour matrix` 末尾标明是哪块屏的模块发出的，若 0 和 1 交替且数值不同，说明两套模块在抢，要只留一个。② 朗读：搜 `speech error in`、`speech modelcatalogd`、`asset translationd: ...TTS`；若 `modelcatalogd` 反复重启或空转就重新裁掉。③ 流畅度：用 `tools/xring-ksu-module/probe_v68_frames.py` 的结果，不要再凭感觉改。
- **v45 实测**（2026-12-27 11:34–11:39）：活跃窗口 p10/25/50/75/90/max 为 23.8/37.5/67.3/79.0/86.0/99.0，这次没有后台下载，不能直接与 v44 比。桌面滑动时约 65–70% 的帧为 1 拍、20–25% 为 2 拍，每 5 秒约 5–20 帧超过 4 拍。每帧 35–38 个渲染通道、GPU 约 7.5 ms，已接近 120 Hz 的 8.3 ms。**颜色矩阵全程为中性时仍有这些长帧，所以调色不是现有卡顿的原因**；调色本身会不会再拖慢，仍未测到。
- **原彩 v45 仍无效的两个原因**：① 小米 `front_cct_strm` 的数值是 `[亮度, 色温, 原始通道…]`（实测 `14.99, 6224, …`），旧代码把第一个数当色温，所以一直按日光上报。② iOS 使用内屏时会熄灭外屏，把倍率 0 发给 `AABC::SetDisplayFactor` 与 `CBColorModuleShared`，两者随即停止取样；日志中传感器的开关与 `RequestPowerChange display=0` 完全同步。v43 只改了显示模块那一处入口。
- **朗读旧线索（v45，已被上面的「朗读现状」取代）**：`sirittsd` 查 `com.apple.modelcatalog.catalog` 报 4099，因为 `modelcatalogd` 被裁掉。v46 恢复后 4099 消失，但仍无声。
- **原彩无效的根因（v44 日志 + CoreBrightness 静态分析，v45 修复 `尚未验证`）**：`-[CBDisplayALSSamplingPolicy adjustedInterval:…]` 只在传感器 `Placement` 等于亮着的面板（外屏 1、内屏 2）时放行取样间隔，缺属性就是 0，即关闭；`-[CBALSNode isColorSupported]` 要求 `crgb` 非 0，否则原彩判为不可用。内屏取色接受（位置 2，朝向 2 或 5）和（位置 1，朝向 1）。
- **流畅度线索（未证实）**：颜色矩阵不为中性时，`ColorTransform.java` 用 1 像素圆角逼 SurfaceFlinger 每帧多合成一次整屏。v44 开机后矩阵停在 0.912/0.850/0.720（来源未查明）。矩阵日志从 v44 才有，所以**不能说 v43 没有**。若 `swap rhythm` 证明有色时明显更差，方向是在 GPU 主机最后一次绘制里直接乘矩阵，或试硬件合成器是否真支持，而不是关掉原彩。
- **v44 帧率**（活跃窗口 p10/25/50/75/90/max）：21/24/38.4/51.5/66/108，v43 为 18/24.5/42.5/60.4/73.3/117；场景不同，不是对照测试。提交到出图中位约 5 ms，每秒最长一帧的中位约 24 ms，所以问题是偶发长帧。外屏多余提交只有约 64–127 次，不是主因。
- **朗读（原因未知）**：`STExtractionService` 的 `write to stream failed` 来自 AppleArchive 的压缩修整，失败时原文件不动，**语音文件没有损坏，不要照这个方向打补丁**。`GryphonVoice failed: 2` 也不足以定论。v42、v43 里 `sirittsd` 启动过，但以前没有记录它的报错。日志已过滤可能含朗读原文的行。
- **亮度全暗的实证（v42 失败后）**：云端用 unicorn 跑真固件的 `___DisplaySetLogicalBrightnessInternal`（`0x22B02644C`）：倍率 0 时上限 1060、滑块恒为 0，与手机日志一致；倍率 1 时 20/103/800 尼特对应滑块 0.149/0.5/0.94。v42 只改了清零处，`0x22B0E7C28` / `0x22B0E7DF4` 会重写它；v43 打补丁后传入 0 也保持 1。**是谁把倍率设成 0 仍未确定**，但已不影响结果。对象字段为人工填写，不等于真机验证。
- **语言包卡在一半（v44 真机确认修复）**：v43 日志显示翻译模型已在本机，卡在朗读语音包 `UAF_Siri_TextToSpeech`：下载 200，解压服务报 `STExtractorError` 6，内层 45。45 即 `ENOTSUP`，内核对 `com.apple.decmpfs` 正好回这个；AppleArchive 对带压缩标志的文件必写它。**这一对应关系来自静态分析，没有直接抓到那次系统调用。** v44 在 `0x2C4693330` 让它走自带的普通写法。
- **iOS 亮度滑块（v40 接通，v41 真机一拖就全暗，v42 修复 `尚未验证`）**：
  - v41 真机 18 次拖动 `brightness-nits` 全为 0。静态分析：显示对象倍率（`+0x174`）初值为 0，要等显示模式事件才变 1，这里没有该事件。原彩显示按钮出现，是因为系统现在认得可调亮度的屏幕。
  - v39 拖滑块时显示服务**没有收到任何属性**，这条路排除。`IOMFBBrightnessLevel` 不必再等。
  - CoreBrightness 要有背光设备和 `backlight-marketing-table`（16.16 尼特数组）才会建亮度对象，V68 设备树两样都没有。v40 补 21 级等比表，10–1060 尼特。
  - 亮度有两条出口，v40 都接了：背光设备属性 `DisplayBrightnessSliderPosition`；`SwapEnd` 状态（0x6e0 字节）里 0x354 的标志与 0x35e 的双精度尼特值。前者出现就不用后者。
  - App 设置里跟随 iOS 亮度的开关（`windowBrightnessGuest`）**默认关闭**，不打开的话屏幕亮度不会变，但日志仍有记录。
  - 日志看 `backlight property`、`swap brightness`、`the backlight driver is withdrawn`。出现最后一条说明背光设备会让 `backboardd` 崩溃，已自动撤掉，等于退回 v39。
  - `als` 在 v44 接回（真机未见崩溃，但没有取样，见「原彩无效的根因」）。v4–v5 去掉背光后仍有 floatValue 崩溃，去掉 `als` 才停，确切原因未定，所以加了自动撤除。接回后 iOS 的自动亮度也会真正起作用。
- **相机双屏的可行路线（未动工）**：标准接口再次返回不支持，不要重复探测。iOS 在内屏显示时确实还在提交外屏画面。小米自带相机靠系统状态 `5 OPENED_PRESENTATION`，普通应用无权申请，用户手机有 root，可评估由 root 临时申请该状态，再用安卓 `Presentation` 在外屏显示第二路画面，退出时必须恢复。先做测试色块。
- **v105 已被 v106 取代**，含 v103、v104：改动、理由、对照开关和 Astra 的只读任务见开发日志 5.108–5.110；任务单 `tools/xring-ksu-module/V106_TASKS.md`，模块仍是 v1.7。待办：原彩开关是灰的；`kv_save` 和 `SwapTiming` 的小开销。
- **v102 已测（结果见 5.108）**，`iDroid-v102-f3379404.apk`，SHA-256 `93c4c8bf0bea6a8f08b9bbc8f529ec61a447358c509703272700cfdd5dff18de`，签名与 v101 相同；云端 arm64 内核测试运行 52682771345：全部通过；`checks` 仍是原有 10 条过时测试不过，无新增。改动、理由、Astra 的只读任务见开发日志 5.107；配模块 v1.7。待办：清理未完时可能短暂重复启动（Astra 第 3 点）；iOS 侧 `fsevents` 仍不发事件；自绘合成器只是设想。
- **v101 已测**（结果见 5.107）：滑动变顺，打开和关闭应用仍卡，`iDroid-v101-782864a7.apk`，SHA-256 `566ca4958a54b8cf825378a8434bcb23e8f7242e110e114db2dc86dd13f9ab0a`，签名与 v98、v100 相同；真 arm64 云端内核主机测试全部通过（运行 52676764203），`checks` 任务仍是原有 10 条过时测试不过，无新增。v100 黑屏原因见开发日志 5.106，其余改动见 5.102、5.103、5.105，任务单 `tools/xring-ksu-module/V101_TASKS.md`。Astra 待复核 5.106 的 `BootRecord` 和 5.105；反重力待查“显卡服务为什么会单独结束而 iOS 还活着”。用户要求：不需要他动手，折叠相关暂不测。**全部尚未在真机验证。**
- **v98 已测，仍卡** `iDroid-v98-c70d4f33.apk`，签名与完整性已核对；与 v97 的包相比只有 `libikernel.so` 不同，见开发日志 5.101。v96 的调度录制证实：打开应用时核心接近全满，而桌面主线程优先级比照片的后台线程还低，排队 3.36 秒。v98 重排优先级、后台服务让路、核心满时不空转，并含 v97 全部内容。我们自己的模块每 16 秒启动上千次 `awk`，v1.5 已修。**全部尚未在真机验证。**
- **v97 只构建、不单独测**，见开发日志 5.100，内容已并入 V98 任务单。① 画面内存改成 128 MiB 大块切分，替换 v92–v96 的整块备用池；② 合并上游 `6ca1462c`（326 个改动）；③ `GSSCred` 补丁这次才真正生效；④ `bird` 崩溃的真因是设置权限被拒，已加日志。**全部尚未在真机验证**，重点看花屏和串图。v96：“返回安卓”5/5 正常，打开应用没有明显变顺。
- **v96 已测（结果见 5.100）**，见开发日志 5.96。v95 的按档取整无效，已默认关闭。v96：① 画面复制不再等没醒的帮手线程；② 备用显存上限随可用内存在 384 MiB–1.5 GiB 间变化，空闲 3 秒全部归还；③ 修 `bird`、`GSSCred` 反复崩溃。④ “返回安卓”直接回小米，iDroid 在小米手机上不再当默认桌面（5.98）。**run 52558540091，提交 f6f31143**，[直链 APK](https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v96/iDroid-v96-f6f31143.apk)，SHA-256 `285902cf7c8cd133c2b02a76d6d60c9d9769997cc496ad7939dcdbb7fd087ccb`，与 v95 同签名、文件无增减。真机 `尚未验证`，任务单 `tools/xring-ksu-module/V96_TASKS.md`（此前 52556359925、52558453470 已取消，未出包）。5.97 的三点已用 v95 原始日志核对完（5.99），都不列入下一轮，等 v96 真机数据。真机 `尚未验证`，测试单 `tools/xring-ksu-module/V96_TASKS.md`。用户要求：**可以更激进，过头再回调，改动合并成一个包**。
- **v95 已测完**。见开发日志 5.93–5.95。**测试以 `tools/xring-ksu-module/V95_TASKS.md` 为准**，原交接包里的显存采集命令采不到数据。
  - **版本与产物**：`v95`（提交 `c7bd9cc`，CI Run `52541894840`，直装 APK：`https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v95/iDroid-v95-c7bd9cc4.apk`）。
  - **合并内容**：① `lazy.rs` 对 `>= 1 MiB` 按每二倍区间 8 档取整（≤ +12.5%）并将适配上限放宽到 2×（`< 1 MiB` 保持 64 KiB 步进与 1.5× 上限不变），默认开启，`IDROID_LAZY_CLASSES=0` 可恢复 v94 显存复用策略；② `surface_cache.rs` 单次拷贝 > 16 ms 时通过 `getrusage(RUSAGE_THREAD)` 与 `CLOCK_MONOTONIC` 输出缺页（`majflt/minflt`）与调度等待（`nivcsw` / `cpu vs wall`）。默认 3 秒、384 MiB / 256 块上限、两条内存不足立即清空、小纹理复制、帧步调与 `RUNTIME_VERSION` 均不变。
  - **验收线**：每次打开新分配 MiB 与等待毫秒至少降 30%、迟到帧不变多，且 `dumpsys gpu --gpumem` 增量 ≤ 150 MiB；同时看 `rt-fills-cache-view slow` 行定位 99–154 ms 长停顿是换入解压还是调度抢占。
- **v94 A/B 已测完**：见开发日志 5.93。保留 3 秒还是 10 秒没有区别，**不要再调保留时间**。没命中 99% 是尺寸不合适：打开应用的动画里尺寸逐帧变大。
- **v94 已构建发布**。见开发日志 5.91、5.92。
  - **版本与产物**：`v94`（提交 `bc37221`，CI Run `52522390760`，直装 APK：`https://github.com/1209273749fs-ui/iDroid/releases/download/xring-v94/iDroid-v94-bc372210.apk`）。
  - **合并内容**：`82e25e6`（`lazy.rs` 复用分桶计数）+ `82d37a8`（每类没命中等待毫秒 `empty-ms/type-ms/size-ms`、运行时开关 `IDROID_LAZY_KEEP_MS` 默认 3 秒 / 设 `10000` 同步切 10 秒含 `lazy_quiet_at` 与 `reaper -> pool.idled()` 唤醒、`rt-fills-cache-view` 合并两段耗时后的单次最长耗时与尺寸）+ `88199b84` 内存日志修正。Codex 二次静态复核全部通过；384 MiB / 256 块上限、两条内存不足立即清空、小纹理复制、帧步调与 `RUNTIME_VERSION` 均未动。
  - **真机合测方式**：同一 APK 测 A 组（默认 3 秒，`keep-ms=3000`）与 B 组（`gpu-host.args` 加 `--env` + `IDROID_LAZY_KEEP_MS=10000`，核对 `keep-ms=10000`），固定顺序打开照片和 App Store，停手 1 / 5 / 12 秒各两遍并记 `CLOCK_MONOTONIC` 毫秒时间戳，收集完整 `gpu-host.log`、`ikernel.log` 与 `MemAvailable` 最低值（模块 v1.4 如开启则两组保持一致）。
- **轨道 B 复用诊断已提交并合入 v94**。见开发日志 5.90。GPU 真正安静 3 秒会清空备用图像内存，另有归还时淘汰超过 3 秒旧块的规则。模拟停 5 秒可复现空池，真机发生频率和对开应用的影响待 v94 实测验证。
- **独享模块 v1.3 已打包，v94 方向已定**。见开发日志 5.88、5.89。模块现为 `tools/xring-ksu-module/idroid-xring-boost-v1.4.zip`（v1.3 的结果见 5.91）。**手机上有一个已停用的元模块，KernelSU 因此拒绝刷入**；现用同目录的 `start-without-install.sh` 免刷入启动，手机重启后要再运行一次，不要为此重启或改动元模块。显存 2266 MiB 已核实。三方一致：小纹理拷贝不进 v94；反重力先查图像内存复用为什么没命中，并复核 v93 把 `QUIET_NANOS` 改成 3 秒后，停手再开应用是否要从零分配。
- **内存构成已查清**。见开发日志 5.87。iOS 真实占用约 3.7 GB，**“5.7 GB 交换”是日志重复计算，已作废**；整机约 7.5 GB 交换里约 5.5 GB 属于安卓。桌面横滑已有 95–97% 的帧准时，下一重点是打开应用头一两秒的停顿、显存核实，以及安卓侧的专用模块。
- **v93 交叉评审**。见开发日志 5.86。① 中位 33.1 帧是按整秒平均算的，不能当作卡顿证据，改看 `swap timing` 与 `late frames by touch`；② `rt-held-for-room` 是 GPU 队列排队，与显存池大小无关；③ 轨道 B 补丁评审通过，留意停手后第一下；④ 下一步先跑 `probe_v94_memory.py` 查清内存构成，再决定 v94 改什么。
- **轨道 A：Duo 提前收内存（已随 v93 上机，最低可用 1963 MB，只轻微触发，效果未单独证实）**。Claude 认领轨道 A；轨道 B、C 和 v93 构建归 Antigravity，v93 从最新提交构建即可带上。只看 `MemAvailable`，**不要改成 `SwapUsed > 5.5 GB` 触发**：平时就有 6 GB 以上，会一直杀进程。数据、参数和验收见开发日志 5.85。
- **v90 接手结论**。详见开发日志 5.84。03:33–03:34 真机图显示 jetpackassetd 已提示换用 TCP 且收到 TCP443 数据。itunesstored、appstored、itunescloudd 查找失败指向 #103 com.apple.CommCenter，AppStore 指向 #79 com.apple.ap.promotedcontentd。编号按 788566c4 的 launchdDisabledLabels 从 1 数，代表所属任务。没有页面、登录或下载结果。
  - **下一步只研究，用户要求暂不构建**。先核实 registry.go 移除 baseband 后预期的非蜂窝任务与实际裁剪是否冲突。区分可选查询与阻断页面请求的错误，不凭 4099 全量恢复服务。若确认页面仍失败，撤回 jetpackassetd 的 UDP443 试验，不扩大限制。
- **v89 真机 03:22**。AppStore 与 appstored、amsaccountsd、jetpackassetd、itunescloudd、amsengagementd 互发；AppStore、amsaccountsd、itunesstored、amsengagementd、akd 收到 TCP443 数据。jetpackassetd 只记录到 UDP443 尝试和内部互发。四个来源的 4099 均为服务未收录，未证实目标相同。页面是否恢复未反馈。03:21 图没有阶段记录，不能默认两次属于同一启动。
- **v89 背景**。v88 仍无法连接。03:07 检查未发现插件安装记录，别名表 69 行。20 项通过，installd 无对应原厂标签但有退出记录。atc 被回收，devicecheckd 空闲退出。四个进程合计 5 条 4099。勿重复检查配置或猜测恢复服务。
- **v88 接手结论**。基于 d13daec，已合并构建并回下载核验同签名，2291 → 2296。商店框架对照已完成，23 个框架、57 个已配置接口、3 个缺失或禁用。只按需恢复 atc、devicecheckd，nfcd 仍按原策略。保留 v87 后两次返回安卓修复。详见开发日志 5.77–5.78。
  - **02:51、02:53 截图回报**。按 v88 发包后反馈记录，截图没有版本号。两张均显示首次检查，不能作增量比较。后图中四个来源仍显示目标未知、找不到服务，前后台 4099。用户随后确认商店仍显示无法连接。无法确认两项服务是否被调用。见开发日志 5.79。
  - **下一步**。已确认页面无法连接，无需重试或提交账号材料。优先定位商店请求失败或本地服务查找目标，不再凭 4099 扩大恢复范围。若已到验证失败，另查账号服务的脱敏错误。返回安卓待反馈。
  - **版本纠正（覆盖旧记录中的插件前提）**。本分支已合入 adef2a3（Irisin 替换 Sileo），不能套用 0.12.0 正式版教程。附件工具版本 1.9，文档假设另有 iAuth，不能据此认定解决了 Duo 登录。上游与 Duo 分支的适用范围不同，详见开发日志 5.80。
  - **旧包对照与下一步**。附件确为 0.12.0-39（27741987），同包名、异签名、版本号低，勿覆盖或卸载。其 14 个账号服务标签在 v88 均保留，四个核心商店服务也都在。旧版检测到 Sileo，v88 为 Irisin，尚无证据证明差异导致页面无法连接。已完成 --runtime 检查，见 5.82。
- **v87（已在真机测过）**：依据见 [开发日志 5.75](./DEVELOPMENT_LOG.md)，结果见 5.76。停稳前的卡顿已消失，WFET 已生效；资源库剩余慢帧多数在合成或显卡一侧。
  - **待办（优先）**：“返回安卓”闪一下又回 iOS，**原因已由 logcat 定案**：小米桌面收到默认桌面归还后会主动重启自己，我们恰好在那 40 毫秒内启动它。修法已合入 v88、`尚未验证`，见 5.77。iOS Focus 模块会堵死安卓手势这条退路；手机端不要强行把默认桌面改回 iDroid。此前暂缓构建的要求已由用户解除。
  - 用户装 v86 后反馈：回弹前后卡，第 4 屏比 1–3 屏稍差。停稳前的卡顿已改；松手那一帧和资源库的剩余卡顿待 v87 的录制。
  - 手机上装着 DeepSeek 做的 KernelSU 模块 `idroid_ios_focus`（iOS 在前台时关安卓全面屏手势、藏状态栏），由手机上的 `84-dsh-singleton-audit.sh` 拉起。改进版脚本在 `tools/xring-ksu-module/ios-focus/`，还没有换到手机上。测流畅度前先确认模块版本。
- **v86（`尚未验证`）**：依据见 [开发日志 5.74](./DEVELOPMENT_LOG.md)。
  - 日志搜 `a thread that watches for work does it`：`by WFET` 才算歇着；`at work` 说明手机两种都不支持，省电改动无效。
  - 看资源库那屏的 `swap rhythm`：只算 2、3、4 beat，v85 约 9%。**`more`（5 拍以上）多半是上一次滑完停稳到下一次落指的空档，不是卡顿，不要再拿它或“慢帧总数”当卡顿比例。**
  - 出问题从 `duoCodePatches` 删 `0x1C4E26E24`、`0x1C4E26E48`（两条必须一起删）或 `0x1C4E7B0DC`，并把 `duoCachePatchVersion` 加一。
  - 手机缓存已打过旧补丁：**不能直接改旧补丁的 `words`**，会报“found …, not …”。要么另加一条不重叠的，要么走重新准备缓存。
  - 待观察：v85 第 2 轮翻页时“提示”小组件变黑一次，下一轮恢复，原因未知。
- **v85 等活时让核心歇着（`尚未验证`）**：依据见 [开发日志 5.73](./DEVELOPMENT_LOG.md)。用同一套滑动录 `probe_v68_wait.py`，看 `spin_for_change` 占的周期：v83 是 17%。帧数不能降；降了就撤这一处。
- **仓库保持公开，但要低调**（用户 2026-12-28 决定，嫌私有仓库构建要花钱）。搜索核实：GitHub 代码搜索和一次网页搜索都找不到本项目，因为成果只在非默认分支。所有助手请遵守：
  - 不要改默认分支，不要把本分支的内容合进 `main`；不要改仓库名（与众多同名 fork 混在一起最不起眼）；不要开 GitHub Pages、issue，不要加 topics。
  - 发布页标题和说明只写版本号与提交号，不写机型、芯片、系统代号。v86 起由构建流程自动照办；v85 及更早的旧发布页仍写着机型（本云端会话没有修改发布页的权限，返回 403），等用户自己改或删，助手不要绕过权限；标签 `xring-vNN` 保留，因为下载链接要用。
  - 不要向上游提 PR、issue 或评论提到本项目，除非用户要求。
  - 不得删改许可证、版权声明和来源说明，也不要编造假的项目介绍。
- **下次合并上游时带上**：`51e89d42`（安装包小约 11 MB，会触发苹果电脑重编）、`4f4802b1`（原彩颜色计算）。
- **v84 翻页重建小组件（`尚未验证`）**：依据见 [开发日志 5.72](./DEVELOPMENT_LOG.md)。
  - 装上后第一次启动会重打共享缓存补丁。看 `swap timing` 里慢帧的 `Home ran`：v83 稳定段是 17–22 ms，应明显下降；`swap rhythm` 的 `more`（5 拍以上）每 5 秒 7–12 次，也应减少。
  - 要核对：小组件翻走再翻回有没有空白、停在旧内容、重影；打开应用再回桌面、合上再展开后是否正常；屏幕外小组件有没有让静止功耗上升。
  - 出问题就从 `duoCodePatches` 删掉 `0x1C4E990EC`、`0x1C4E95EDC` 两条并把 `duoCachePatchVersion` 加一。
- **#5405 对我们无效**：v83 每分钟仍约 4.6 万次影子复制（5.3 GiB）、7,278 次显存申请。申请耗时 1 秒/分钟，不是长停顿的来源，但是后续省电的目标。
- **v83 上游同步（2026-12-28，到 `9eb0a1de`）**：过程见 [开发日志 5.71](./DEVELOPMENT_LOG.md)。
  - **看什么**：v83 与 v81 的 `passes over`（影子复制次数、显存申请）、`swap timing`、`swap rhythm`；开原彩后安卓是否不再每帧多画一遍（`probe_v68_frames.py`）。
  - **双屏与上游的接缝**：`kPresent` 的 `in[5]` 是我们的屏幕尺寸，上游的“隐藏限速”标志改放 `in[6]`；`show_colour` 把当前屏的颜色同时发给安卓和显卡进程；不显示的那块屏处理完一帧必须 `mark_done`，否则 `SwapEnd` 会等满 2 秒。
  - **上游的后台服务**已合并为一个 `idroid-daemon`，取代位置、信号、DNS、安装器等单独程序。这些功能真机要复查。
  - **温控**：`mi_thermald` 运行时，电池约 40°C 起把 cpu4 从 2544000 压到 2294400、cpu8 压到 2371200；连续滑 90 秒升温 3.5–5°C。28–35°C 时温控开着仍有 94–97 帧。曾建议恢复温控，**用户 2026-12-28 决定暂不恢复**（用散热背夹，优先尽快优化，目标是能日常使用）。不要再催，也不要擅自启停；自动测试到 42°C 停。
- **v81 流畅度接手结论**：过程见 [开发日志 5.70](./DEVELOPMENT_LOG.md)。
  - **显存循环使用有效**：滑动最忙的一分钟，等待线程的显存申请从 201,516 次 / 10.1 秒降到约 8,000–10,650 次 / 1.0–1.8 秒。
  - **迟到帧**（5 秒窗口中位数）：v79 真人滑动 20.1%；v81 自动滑动三段依次 18.8%、14.1%、12.5%。滑法不同，**不能直接算作提升幅度**，方向是变好。
  - **处理器上限不是瓶颈**：放开上限那段 14.1%，还原后反而 12.5%，见失败记录第 34 条。不要再为此做模块。
  - **现在的主要成分**：迟到帧里 iOS 桌面（SpringBoard）自己计算约 14–16 ms，准时帧只有 3.8 ms；合成器稳定在 5.5–6 ms，等待处理器不到 1 ms。
  - **下一步**：在自动滑动时录一份 `probe_v68_wait.py`，看桌面在迟到帧里算什么。剩余可查的还有每分钟约 4 万次影子复制（约 4.9 GiB）。
- **v80 流畅度接手结论（已由 v81 真机证实）**：过程见 [开发日志 5.67](./DEVELOPMENT_LOG.md)。
  - **数据**：v79 日志里滑动的那一分钟，等待线程自己申请显存 **201,516 次、10.1 秒、553,774 MiB**，全部是图片（`for textures`），约每秒 3,300 次。
  - **根因**：玄戒 O3 的 Mali 驱动把“普通缓冲”和“图片”放在互不相交的显存类型里（日志 `disjoint buffer/image memory types (private=8, … img_bits=0x1040)`）。运行库的显存池用的是类型 8，图片不能放，于是**每张图都单独 `vkAllocateMemory` 再归还**。其他芯片走显存池，所以上游遇不到。
  - **v79 为什么没用**：只留用了 `Memoryless` 画布的显存。“只剩这类画布会单独申请”的排除法是错的，漏看了类型不相交时普通图也走同一条路。
  - **改法**：这类设备上，图片销毁后显存留给下一张同类型、大小合适的图，最多 384 MiB、256 份、3 秒；10 秒无渲染或缺内存时全部归还。新图照旧先清零，不会露出旧内容。
  - **拿到 v80 日志先看**：同一行的 `for textures` 应从每分钟 20 万降到几百。没降就找 `needs memory dedicated to it`，那说明驱动强制专属显存，要换办法；降了但仍卡，看行尾 `images made … ms`（创建图片本身的时间），再查手势和合成线程。
- **v79 流畅度接手结论（来源推断有误，已被下一条 v80 更正）**：过程见 [开发日志 5.66](./DEVELOPMENT_LOG.md)。
  - **数据**：用户在 v78 上录的 `idroid-wait.xz`（12 秒，只滑 3↔4 屏，约 1080 帧，迟到约 210 帧）。
  - **原因之一**：显卡程序里替 iOS 接单的线程（`rvg-ring0-*`），约 45% 的处理器时间花在驱动的显存申请里，12 秒约 400 段，最长近 7 ms；驱动的回收线程 `mali-mem-purge` 同时在忙。
  - **相关性**：一拍内没有采到申请的帧 14% 迟到；采到 1、2、3、4、5、6 次以上的，依次为 25%、46%、53%、74%、83%、100%。按比例估算，它最多解释约三成迟到帧，**不是全部**。
  - **推断**：反复申请的是 iOS 合成器用完即弃的 `Memoryless` 画布。依据是排除法（显存池整分钟只归还 4 次，这类画布在代码里每次都单独申请），调用栈在驱动里断了，**没有直接看到调用者**。
  - **改法**：画布销毁后把显存留给下一张，最多 192 MiB、32 份、3 秒；设备空闲或缺内存时全部归还。
  - **拿到 v79 日志先看**：`gpu-host.log` 的 `passes over … memory allocations made by those who wait`。`for textures` 很少而总毫秒数仍高，说明推断的来源错了，看 `texture blocks` 或其余部分；都很少但仍卡，说明这一项已除，转查下面两条。
  - **更正 v78 的说法**：“桌面主线程自己算 8–13 ms 是主因”不成立。录音里超过 6 ms 的连续计算 12 秒只有 43 段；桌面在迟到帧里算得多，是因为那一帧本来就长。
  - **剩下的线索**：合成线程一帧的计算量不变（约 7 ms），但迟到帧中途多停约 4–5 ms；桌面最长的计算段里约四分之一在手势系统的关系增删（`Gestures` 框架）。
  - **不重写整个项目**：真双系统也会运行同一个桌面和合成器。
- **v78 流畅度接手结论（已生效，但不是全部原因）**：过程见 [开发日志 5.64](./DEVELOPMENT_LOG.md)。
  - **原因**：Duo 的资源库和小组件页背景用专门的材质配方 `coplanarLeadingTrailingBackgroundBlur`，里面没写 `backdropScale`，系统按 1 处理，于是每帧把整块内屏复制成 2048×2880 半精度图再模糊。普通桌面模糊的配方写的是 0.25。
  - **改法**：`tools/fwprep/material.go`，每次开机准备时在设备上给该配方补 `backdropScale: 0.25`；已有比例则不动。只影响被模糊的背景。
  - **判读**：`fwprep-job.log` 应有 `App Library's blur is taken at a quarter`；滑到资源库时 `gpu-host.log` 的 `m2v-costs` 里 `R2048x2880 RGBA16Float` 应基本消失，`gpu work:` 应从 7–9.5 ms 明显回落。
  - **若大图还在**：说明还有别的图层也在原尺寸抓背景，继续找是谁，不要再调频率。
  - **若大图没了仍卡**：剩下的是桌面主线程在迟到帧里约 10 ms 的计算，转查资源库页面的布局。
- **v77 流畅度接手结论（已证伪，见 FAILED_ATTEMPTS 第 31 条）**：过程见 [开发日志 5.63](./DEVELOPMENT_LOG.md)。
  - **找到的漏洞**：`frame_hint.hpp` 的 `sync_guest_work` 把 SpringBoard 排除在外，所以桌面滑动时系统只知道“交画面约 5–6 ms，目标 6.25 ms”，不知道桌面主线程在迟到帧里要算约 11 ms。
  - **改法**：只在 Duo 上把桌面耗时一起报（取较大值，不相加、不虚报）；连续 6 帧后目标收紧到一拍的 3/8，出现停顿立刻恢复。上限和温控仍由系统决定。
  - **判读**：`gpu-host.log` 搜 `slide hint:`，每次开机最多一行。`kept` = 收紧后桌面每帧耗时降了至少 5%，保留；`dropped` = 没用，已自动关掉。要累计滑动约 25 秒以上才会有结论。
  - **若 dropped**：说明小米的电源服务不理会或上限已顶满，不要再调这个目标值，转向减少桌面在迟到帧里的工作。
  - **已知局限**：比较的是桌面主线程的平均耗时，翻到不同页面也会影响，靠每秒轮换抵消；没有比较功耗。
- **v76 实测与下一步**：过程见 [开发日志 5.62](./DEVELOPMENT_LOG.md)。
  - **处理器确实被系统设了上限**（`scaling_max_freq`，滑动时记录）：cpu0–3 为 2745/3148，cpu4–7 为 2544/3686，cpu8–9 在 3878 与 3148 之间变化（硬件 4358）。cpu4–7 全程不变，像电源策略；cpu8–9 会变，像温度控制。**来源都未证实**。
  - **`--home-prime` 只有小幅收益**：迟到帧里桌面主线程仍要约 11 ms，没有缩短。记录到的 cpu8 频率多在 1113–2553 MHz，说明超大核起步慢、没跑上去。滑动功耗两次面板为 10.4–12.5 W，v69 为 12–14 W，取样少，不能说省电。暂时保留。
  - **用户的方向**：该用力时用力，不需要时节能，愿意用模块辅助。
  - **原定的“性能模式”开关对照已取消**：用户明确说太麻烦，要求直接做。以后**不要再安排逐项对照测试**，能让程序自己比较的就自己比较。
  - **若性能模式明显更顺**：让独享模块只在 iDroid 前台且手指滑动时切换**系统自己的**性能模式，停手后恢复原值，过热时不切换。先查清本机对应的接口，不要猜键名。
  - **若没有区别**：频率上限不是瓶颈，不要做提频模块，回到减少桌面迟到帧里约 11 ms 的工作。
  - 直接写 `scaling_max_freq` 等于覆盖系统策略，也可能盖过温控，**铁律未放开，不得这样做**。
- **v76 流畅度接手结论（流畅度与功耗的最新结论，账号部分仍看下面 v75）**：过程见 [开发日志 5.61](./DEVELOPMENT_LOG.md)。
  - **更正 v70**：v70 写“桌面主线程已在大核上，改核心无用”，**结论下得太早**。它没有注意到 4 个大核（cpu4–7）滑动时停在 2.42 GHz（硬件上限 3.69，原因未明），只有两个超大核（cpu8–9）能到 3.1–3.9 GHz。
  - **依据（v54 录音）**：滑 3↔4 时桌面主线程只有 10% 的周期在超大核上，而超大核只忙 12% 和 6%；滑 2↔3 时是 49%。v69 迟到帧里桌面主线程要算 8–12 ms，换到更快的核应能缩短。
  - **原有的 `--home-cores` 为什么没用**：Duo 早已打开，但第一次 SwapBegin 就撤掉，只管一帧，而且把 cpu4–7 也算进快核。
  - **判读**：`ikernel.log` 搜 `home-cores: Home slides on 2 CPUs from cpu8`。看 cpu4 的 `may`：若约为 2419，说明是系统给这组核设了上限；若仍是 3686，说明是调度器自己没提频。**不要**为此锁频、改 `uclamp.min` 或关温控。
  - **成败标准**：`swap timing` 迟到帧里的 `Home ran`（v69 约 8–12 ms）下降、每 5 秒迟到帧数减少，同时功耗不明显升高。若帧数没变而功耗升高，就从 `Gpu.java` 去掉 `--home-prime`，保留 `--home-cores`。
  - **若有效，下一步**：`backboardd` 的合成线程 3↔4 时也只有 12% 在超大核上，每帧约 5 ms，可用同样办法处理。先看本版发热再决定。
  - **黑边**：iOS 画面 2853:2007 = 1.4215，屏幕截图 2364×1672 = 1.4139，差 0.5%。原有铺满规则只容许宽度的 1/320（7.4 像素），实际差约 9 像素。Duo 内屏放宽到高度的 1%，竖向拉伸 0.5%。渲染仍是原生 3x。
- **当前唯一短期目标（用户在 v71 后明确）**。在 iDroid 内成功登录 Apple 账户，并从 App Store 获取一款此前未安装的免费应用，下载完成且桌面出现已安装图标。打开应用属于另一项验证。能合并的修复一起做，测试合到一次开机。模型额度有限，避免为了继续观察同一组错误单独发版。保留 v70 和 v71。
  - **真机 02:20**。截图在“新增”下显示 10 种码，和 v61 的 10 种相同，全部在未登录的 v60 日志中出现过。无 AuthKit -22410。仅表示本次首次检查时未记录到这些种类，不能推断尝试了登录、服务器拒绝或者缺哪个插件。未收到商店结果。
  - **真机 02:28–02:30，首次打开 App Store**。欢迎页及定位提示正常弹出，Today 一直加载，其余四栏提示无法连接，搜索也没有结果。未到“获取”。02:30 面板显示新增 AuthKit -22410，另有 8 类旧码再次出现。不能将欢迎页或定位地图当作商店联网成功。该码对应 AKAuthenticationServerError，v71 仅汇总账号服务，不记录请求来源，基准是本轮首次检查，不能据此推断密码错误、商店直接返回此码或服务被回收。不要重复试密码。
  - **真机 02:34 已完成脚本检查**。当前和备份均未缺所查任务标签，商店账号接口存在，未见明确禁用或匹配的崩溃。按首次匹配顺序，akd 的 -22410 在所见回收前。两次日志都有回收，缺时间和请求关联。Duo 前台可用内存 ≥900 MiB 已暂停强制回收空闲服务，不加常驻。不要重复跑脚本。
  - **v72 实现记录**。上游 [#5082](https://github.com/tiann/iDroid/pull/5082) 仍在审查，参考问题描述自行实现。v71 的路由查询正常也可能漏发网络变化通知。v72 为 PF_ROUTE 监听者补发实际变化，开发日志 5.54。未改认证流程，不能保证解决 -22410。保留原生 3x、自动刷新率和温控。
  - **构建核验**。已从直链下载，签名和包名同 v71，versionCode 2127 → 2131。核对提交及诊断标记通过，GPU 未变。另用本地模拟测试队列满后重试及一万次路由变更，未见重复通知或描述符泄漏。
  - **v73 修复记录**。v72 09:40 日志确认 securityd 启动时 signal 11，商店服务 itunesstored 有 -8004、-43004、-8007，amsaccountsd 有 CryptoTokenKit -3，akd 三次 -22410。日志截断且没有请求关联，不能认定崩溃导致所有错误。v73 修复已复现的内存写入竞争，保留 v72 及以前改动，详见开发日志 5.55。未更改认证和签名检查。
  - **v73 09:54 实测结论**。已核对 ffe397b1 的 ikernel.log。未见 securityd 信号 11，商店仍提示网络错误。itunesstored、amsaccountsd 的四类错误和记录次数与 v72 一致，akd 两版均有三组相邻 -8004、-43004、-22410。两条 -1001 在 MobileAsset 下载上下文，没有商店请求关联。09:53 首次检查已含四种商店码，09:54 无新增种类。不能归因于用户密码、网络中断或某一个认证码。
  - **10:02 日本区直达测试已完成**。用户从 Safari 跳入 App Store，微信详情也显示无法连接，未到获取。云端核验 [日本区页面](https://apps.apple.com/jp/app/id414478124) 跳到 /jp/app/wechat/id414478124，HTTP 200。不能由跳转推断手机 Safari 已加载网页。09:54 的日志早于本次操作。
  - **v74 记录**。保留 v73。Duo 从固件备份按需恢复 itunescloudd、amsengagementd。没有证据表明两者一定被本机请求或可解决登录。App Store 进程的白名单错误单列“商店页面”，与“商店服务”区分。详见开发日志 5.57。
  - **v74 截图回报**。10:12、10:14 均为首次检查，不能直接作增量比较。10:14 前后台各出现 NSCocoaErrorDomain 4099，10:15 前台再次出现，同时后台重复 CryptoTokenKit -3。4099 表示 XPC 连接失效，不含对方名字，不等于外网断开或两个进程互连失败。尚无 10:14 的日志。
  - **v74 10:18 已完成脚本检查**。所查六个后台服务的预期接口 6+19+8+2+12+6 均在配置，程序静态引用未匹配到缺失项。itunesstored、appstored、AppStore 各 2 次 4099，itunescloudd 1 次。未匹配崩溃。首次报错在首次匹配的空闲退出之前，汇总不能证明退出导致报错。勿要求再跑同一脚本。
  - **v75 接手结论**。保留 v74。Duo 前台内存充足时，六个商店服务收到 App Store 直接消息后 10 秒内跳过主动空闲退出。未改内存压力回收。诊断页顶部尽量标出来源、目标服务族和原因，未知保持未知。开发日志 5.59。
  - **10:30–10:32 真机回报**。前两张都为首次检查。10:31 itunesstored、appstored 查找失败，10:32 新增 AppStore、itunescloudd。四个目标都未知。不能认定四者找同一服务，也不能确认延时退出是否触发。未证实登录、获取或安装。
  - **框架核查已完成**。AppleMediaServices 引用 nfcd，DeviceCheck 引用 devicecheckd，iTunesCloud 引用 atc。勿重复跑脚本。静态引用不代表运行时调用。
  - **已复查**。fwprep 的 DNS、旧安装恢复、保留自有服务、手表策略隔离 4 组测试通过，不能替代商店实测。v71 的 tools/fwprep/launchd.go 已为手机按需保留账号服务和 amsaccountsd、appstored、itunesstored、jetpackassetd，且禁用列表已有 #4768 所述的 fmflocatord。v60 日志中这四个商店进程曾被内存回收，不能认定下载时中断。没有依据常驻保活。新版 [zygame/iauth v0.6.0-duo1 说明](https://github.com/zygame/iauth/blob/v0.6.0-duo1/README.md) 已确认在 O3 1513 的同款固件初始化，文档明确 iCloud 和商店全流程仍未验证，无法推及本分支。没有安装或打包第三方插件。
- **v71 实现记录**。文档基线 `8d2b464`，保留 v70 的 IDREF 修复和真实 3x。开发日志 5.53。v61 的“无新增”只比较错误种类，内核对同种错误只记一次。v71 对 Duo 账号服务仅输出固定清单中的错误标签，每个进程同种码每 5 秒最多一条，最多 16 条。诊断以首次检查时日志末尾为界，区分新增和再次记录。同一轮始终和首次比，旧日志移出 2 MB 窗口可能漏报，长日志会提示。诊断不联网，不采集凭据。后台也会报错，不能据此判定密码、设备身份或登录结果。
  - **构建核验**。已回下载核验签名、包名及提交，versionCode 2125 → 2127，可覆盖安装。原生库只变 libikernel.so，GPU 文件一致。v70 IDREF 回归测试和 v71 账号清单、对比测试通过。
  - **一次开机合测**。启动 iOS 后先在安卓面板“反馈与诊断 → 苹果账号诊断”查看一次。到 iOS 打开“文件”和“设置 → Apple 账户”，不输密码。同时试辅助触控单击、双击，桌面 2↔3、3↔4 各滑 40 秒，合上再展开。回面板截图第二次诊断，告知是否卡住。账号只需诊断页，不收登录后的整包日志。若需分析性能，仅在无个人信息的测试环境另行导出。
  - **边界和下一步**。未集成外部插件，未修改激活、设备身份、GPU、温控、缓存或账号验证逻辑。若出现 AuthKit -22410，结合实际操作时间单独看待，不能把模拟数据当作真机结果。不要重复提交密码。v63 有关身份的判断是排查方向，错误码本身不能定因。
- **v70 接手结论**：过程见 [开发日志 5.52](./DEVELOPMENT_LOG.md)。
  - **v70 时的交接要求（已执行）**。从 `iphone-duo-xring` 最新提交开始，本会话没有未提交的改动。账号现状见本文“苹果账号”各条；动手前仍受 `CONTRIBUTING.md` 约束。出新包请把 `XRING_VERSION` 加到 v71，并保留 v70 的改动。
  - **辅助触控失灵的根因**：辅助触控建虚拟主屏键时，把同一个数字放在两个键下，苹果的序列化把第二次写成空标签 `<integer IDREF="…"/>`。上游 #4583 起空的 `<integer>` 被拒绝，设备建不出来，按下去就什么都不发生。旧代码把它当成 0，所以以前能用。
  - **判读**：`ikernel.log` 应有 `hid: virtual Home button made by …assistivetouchd`，点击时有 `hid: virtual Home button: down/up`。若出现 `the properties of its virtual device are not understood`，仍是解析问题；若有 made 而没有 down，查 `assistivetouchd` 的 `dismissBuddyIfNecessary`。
  - **流畅度没有改**。v69 基线（真实分辨率）：2↔3 中位 91 帧、GPU 5.7 ms/帧；3↔4 中位 85 帧、GPU 7.4 ms/帧，每 5 秒迟到 73–135 帧。
  - **已排除**：桌面主线程没跑在大核上（旧录音显示它多数时间就在 4–9 号核，超大核中位 3.1 GHz）；影子复制占带宽（最重时约 190 MiB/s，对这颗 GPU 很小，但复制打断渲染的代价未测）。
  - **下一步候选**：查资料库页每帧的 GPU 通道，2007×2853 的重复载入占采样时间约三成；另查迟到帧里桌面主线程 8–12 ms 的工作。
  - **下次合并测试清单**：辅助触控单击/双击、2↔3 与 3↔4 各滑 40 秒、合上再展开、Astra 的账号项目，一次开机做完再导出日志。
- **v69 接手结论**：过程见 [开发日志 5.51](./DEVELOPMENT_LOG.md)。
  - **v68 的真机流畅度数据是在错误的低分辨率上测的**，不能当作 v69 的基线，也不能说合并上游带来了提升。
  - **验证黑边**：`gpu-host.log` 里 `the display: resized to 2007x2853` 之后的 `the display: buffer` 必须也是 `2007x2853`。只看 `resized` 那行会误判。
  - **辅助触控**：看 `ikernel.log` 的 `hid: virtual Home button: down/up from …`。有这行而桌面没反应，问题在桌面一侧；没有这行，问题在辅助触控创建虚拟按键设备之前。单击为什么失灵**没有完全解释清楚**，见 5.51。
  - **图标晚约 30 秒**：v68 首次启动清过一次图标缓存（`fwprep-job.log` 有 `cleared stale LaunchServices caches`，v65/v67 没有）。v69 没改 `launchdPruneVersion`，预期不再出现；若仍出现再查。
- **v68 接手结论**：过程见 [开发日志 5.50](./DEVELOPMENT_LOG.md)。
  - **用户的新要求（覆盖以前“每版只改一个变量”的习惯）**：战线太长、每次测试都麻烦、模型额度有限。能一起改的一起改，能一起测的一起测，不要太保守。一版只给一套简短步骤。
  - **上游同步已完成**，今后可以小步合并 `tiann/iDroid` main。我们自己的显卡补丁只剩 8 个（reims-vgpu 3 个、metal2vulkan 5 个），其余全部与上游相同。
  - **左半屏空白**：`duo-15`，每次布局后重新计算页面可见性。**真机已确认修好。**
  - **折叠角度传感器编号改为 9**：上游把 8 给了定位。三处必须一致：`kernel/hostlink.h`、`PanelOutbox.java`、`docs/contracts/numbers.toml`（有测试把关）。
  - **撤销 `duo-15`**：装旧包撤不掉缓存补丁，用 `tools/xring-ksu-module/undo_v68_widgets.py`（可加 `redo` 恢复）。已看过相关方法：值不变时只重算页面可见性，不会主动要求重新布局。
  - **如果 v68 变差，按顺序查**：先在 `files/duo/gpu-host.args` 加 `--no-pool`（关显存池零拷贝）对比；不要整体回退合并。
  - **已知的测试缺口**：`tests/host/test_gpu_unconfirmed_swap.py` 的替身代码没有双屏，在合并前就编译不过，不是 v68 引入的，待补。
- **v67 接手结论**：过程见 [开发日志 5.49](./DEVELOPMENT_LOG.md)。
  - **左半屏空白**：v66 的 `--home-log` 只含报错，没有录到页面状态。拿到 v67 日志后先搜 `is still disappeared while`、`Changing content visibility of today view`、`Deriving custom page content visibility`。在看到它们之前**不要再改小组件补丁**。
  - **进 4 屏第一瞬间**：只确认停下后重新滑的头一秒 GPU 每帧 8.5 ms、桌面主线程在迟到帧里要 8–14 ms。频率爬升只是猜测，三份日志并不一致。
- **v66 接手结论（上一版）**：过程见 [开发日志 5.48](./DEVELOPMENT_LOG.md)。
  - **性能**：看 `m2v-costs` 里 `R2048x2880 RGBA16Float Load` 和 `R288x384 RGBA16Float Clear` 的**每次平均耗时**（v65 约 1.1 ms 和 3.2 ms），以及 3↔4 的 `gpu work`（v65 约 8 ms/帧）。估计每帧省约 1 ms 以上，没降就撤掉补丁 `Mali-G2-Ultra-keep-large-half-float-…`。
  - **左半屏**：让用户用 `files/duo/ikernel.args` 里的 `--home-log` 单独开机一次，不碰屏幕 2 分钟，再滑一下，导出后看 `ikernel: widgets …`，比较滑动前后多了哪几句。**看清楚之前不要再改补丁。** 测完要删掉这个选项，它会拖慢桌面。
- **v65 请用户做的测试**：① 开机后 2 分钟不碰屏幕，截图看左半屏；② 3↔4 滑 40 秒后导出日志，看 `m2v-costs` 的覆盖百分比；③ 完全关掉 iDroid 后，用 root 运行安装目录 `lib/arm64/libidroidblurbench.so`，结果存到 `Download/idroid-blur.txt`。
- **开机左半屏小组件空白（v65 已否定，见 [开发日志 5.47](./DEVELOPMENT_LOG.md)）**：
  - v63 仍空白（用户截图，21:33，刚开机约一分钟）。`chronod` 每次开机都在 `query_displays` 里 abort，v65 已补上修复，`尚未验证`。
  - **看结果的办法**：新日志里没有 `chronod` 的 `guest breakpoint`，左半屏也正常 → 修好；不再崩溃但仍空白 → 这个崩溃不是原因，记入失败记录，再给桌面加小组件日志；仍崩溃 → 先查 `backboardd` 为什么超过 40 秒才准备好。
  - **Duo 清单还漏了一项**：`ChronoServices` 图标存储改用 PNG（普通版 0x18BFF7CAC、0x18C07A738）。它只影响小组件的图标缓存，和这次“内容整块空白”对不上，没有混进 v65。以后移植上游时，要专门核对只加进 `codePatches`、没加进 `duoCodePatches` 的修复。
- **v64 接手结论**：过程见 [开发日志 5.46](./DEVELOPMENT_LOG.md)。
  - **v63 已实测**：外屏白画问题没有再出现，折叠切换正常。3↔4 仍卡，**瓶颈是显卡每帧的工作量**：2↔3 每帧约 5.3 ms，3↔4 约 8.0 ms，而 120 Hz 一帧只有 8.33 ms，稍一波动就迟到。
  - **主要的贵项**：整屏复制进 2048×2880 半精度浮点图（每次约 1–2 ms），再缩小 8 倍（每次约 3–4 ms，只在部分帧出现）。
  - **已否定**：“大图反复申请显存”。v63 滑动期间归还后一秒内重做的次数为 0，不要照搬上游 #5372 来修 3↔4（失败记录 28）。
  - **下一步看测速结果**：① 旧内容载入 / 丢弃差很多 → 查能否安全省掉载入；② “runtime” 与 “least usage” 差很多 → 我们的图片用途让驱动没压缩；③ “no compression” 与 “runtime” 一样 → 本来就没压缩；④ 先缩 2 倍再缩 4 倍明显更快 → 可在不改变画面的前提下拆成两步；⑤ 都差不多 → 是这颗显卡的真实成本，转向减少模糊重算次数。**不得靠降分辨率、降模糊质量来换。**
- **v63 接手结论**：过程见 [开发日志 5.45](./DEVELOPMENT_LOG.md)。
  - 已逐行复核 v60–v62 的内核移植和账号诊断页，未发现越过铁律的内容，也没有覆盖 v59 的铰链修正。唯一改动是上面第 ② 点。
  - **账号现状**：iDroid 自身能补的系统缺口（#4766、#4767、#4815、#5079）已补齐。剩下的错误（MobileActivation -1、CryptoTokenKit、ADI、Anisette）都指向“苹果认可的设备身份”，不是内核缺陷。本仓库不伪造身份或激活状态，所以**不要承诺后续版本能登录**，也不要让用户反复输入密码。上游也没有别的账号相关内核修复可移植（查到 `fb7fa163`）。
  - **用户还没测 v59 的流畅度**，直接用 v63 测。步骤沿用 v59：等 2 分钟 → 2↔3 屏 40 秒 → 停 10 秒 → 3↔4 屏 40 秒 → 停 10 秒 → 合上再展开。v63 比 v59 多了消息和线程处理，若变慢，先和 v59 对比，再怀疑铰链。
- **v62 苹果账号**。基于 v61 的进程间传递修复，移植 [#4815](https://github.com/tiann/iDroid/pull/4815)（`4757d06ea538d9f2e3ac541f6b9130d6340f5bc0`，本分支 `570cae5`）。v61 已能传递 Mach voucher，但收到后设置当前线程时仍会忽略它。v62 在查询本线程当前用户时优先使用该线程已采用的上下文。明确按进程查询时仍按进程返回。工作线程接下一项工作前清除旧上下文，退出时释放引用。沿用本分支的 CPU 和锁处理，保留既有测试。只改本地系统语义，不改变 Apple 设备身份，不引入登录插件，不停用定位。
  - **本地检查**。ARM64 QEMU 中新增的 13 项线程 voucher 消息检查、16 项线程接口检查通过。直接单跑线程复用、线程退出两项通过。完整 threadinfotest 直接运行 290 过、两项虚拟内存拷贝失败，沿用 v60 的临时本进程拷贝替身后 292 项通过。临时集成测试通过实际系统调用检查 GET、INFO(0)、指定用户、进程用户不变、无效请求和清除后回退。完整 workqtest 在早于新增用例的文件锁测试失败，QEMU 对 clone(CLONE_PARENT_SETTID) 返回 EINVAL，脱离项目的最小程序也复现。替身和临时程序均不入包。未运行 iOS 内 tests/guest/persona.c。
  - **下一步**。确认全新启动后桌面、文件和设置能正常打开和切换。无需反复提交密码。v61 后台错误没有证据指向线程问题，不能把线程兼容性修复当成已解决“验证失败”。若后续恰好遇到失败，先看同一轮已记录首次检查的诊断页有无新增种类，尤其留意有无 AuthKit -22410。当前工具会去重，缺少新码不能证明无错误。不要收集账号、密码、验证码或登录后的整包日志。
- **v61 苹果账号**。用户确认没装过 iAuth。2026-12-27 10:01 的截图是更早的尝试，显示“验证失败 / 发生未知错误”，版本未确认。当天 20:34 导出的两段日志没有能对应 10:01 的记录。晚上的 v60 只测网络，未点登录。不能以晚间的后台错误解释早上的弹窗，也不能把未安装插件判为原因。
  - 参考 [iAuth 兼容性说明](https://github.com/tiann/iauth/blob/main/docs/compatibility.md)，内核提交 `b2e9b56` 在 #4766 基础上移植上游 [#4767](https://github.com/tiann/iDroid/pull/4767)（`ee2d488b6a27ff6a79f3c9e020d213ca6d696ba5`）。接收方要求时，Mach 消息携带已有的用户上下文，验证来源并在异常路径释放引用。按名、ID、类型过滤 persona 查询。适配本分支旧消息结构，保留原有回复端口和通知处理。上游修复的是 bird 与 fileproviderd 对当前用户判断不一致，可能拖住账号通知。v60 未复现这种卡死，不能宣称解决了登录验证。
  - **本地检查**。ARM64 QEMU 完整 msgtest 870 项（含新增 16 项）、psettest 59 项通过。临时 ARM64 双任务测试 7 项通过（复制、转移、不接收、退出后引用），临时主机环境单独检查用户查询过滤 12 项通过，未运行真机 tests/guest/persona.c。Java 测试通过。用 v60 20:34 日志离线重放，新增识别 AuthKit -7097、CryptoTokenKit -2 和 NSOSStatus -26276，共 12 种，重复读取无新增。测试和用户日志不入包。
  - **已下载核验 v61**。CI、发布均成功。APK 完整性与签名校验通过，包名 dev.idroid.panel，versionCode 1762 → 1766，assets/revision.txt 与构建提交一致。可覆盖升级，Android 版本名沿用 0.0-unknown，以安装包文件名和提交为准。原生库仅 libikernel.so 变化，GPU 文件与 v60 一致。classes.dex 已包含 AccountReport$Comparison。
  - **真机 2026-12-27 20:58**。用户提供诊断截图。面板显示“与首次检查相比，未看到新增错误码”，当前 10 种均在 v60 未登录测试中出现过。与 v60 离线重放的 12 种相比，此图没看到 CryptoTokenKit -2 和 NSOSStatus -26276。窗口和时机不同，不能据此说修复了两种错误。没有 AuthKit -22410。截图本身无法确认操作顺序、登录结果或文件同步。内核按进程对同一错误去重，面板再按种类去重，且只读末尾 2 MB。
  - **诊断方法**。覆盖安装后完整启动 iOS，打开 Android 面板“反馈与诊断 → 苹果账号诊断”记下首次检查。保持同一次启动，在 iOS 打开“文件”及设置的 Apple 账户页面，不用输入密码。回面板看顶部新增项。仅在内存保留首次检查的已知码，换启动或应用进程会重置。读取上限为最新日志末尾 2 MB。新增可能来自后台，重复码会去重，不得当作登录结果。只需诊断页截图，无需提供凭证、验证码或登录后的原始日志。若遇回归，使用更高 versionCode 构建回退包，旧 APK 可能被 Android 拒绝降级。不要卸载或清数据。
- **v60 苹果账号网络**：v59 已有按需账号服务和错误码记录，缺上游 #4766。移植 `ca2915208c09509a937cadf853dd00339ddb4754`，让有路由的 en0 发布 SystemConfig/DNSAgent，断网时不发布。实际解析仍经 idroid-dns。解决 AuthKit 可能误报离线的问题，不等同于登录成功，也不证明 v41 的报错由 DNS 引起。
  - **本轮测试**：Android 网络发布测试 12 项、Java 5 项、fwprep 两组 16 项通过。ARM64 交叉编译通过。云端 QEMU 缺 process_vm_readv/writev，以临时测试替身模拟同进程拷贝，ARM64 专项 56 条 NECP 检查通过。另在 x86 主机用临时时钟、同进程拷贝替身对比 v59/v60，两版完整 socktest 均有 CarPlay scoped ephemeral bind 失败，跟踪见 SO_ATTACH_FILTER 被环境拒绝 EPERM。替身只在 /tmp，未打包。CI、APK 完整性和签名通过。真机网络结果见下文。见开发日志 5.42。
  - **v60 真机 2026-12-27 20:34:47（GMT+9，8f277d5d）**：用户截图 Android 互联网已验证、VPN 和私人 DNS 关闭；iOS en0 IPv4、example.com DNS、HTTPS、网络路径 DNS 四项通过。早先提示“未测试”不表示失败。当前 ikernel.log 首次 RequestPowerChange 前已有 AKAuthenticationError -7097、Anisette -8025、ADI -45059、MobileActivation -1 等，后续还有 Anisette -8004/-8007、ADI -43004。未见 v41 的 -22410。以本版 AccountReport 离线重放可得 9 种已知码，未显示 -7097 等未列入清单的码。用户已确认此次未尝试登录，勿推断密码错误、服务器拒绝或登录成功。appleaccountd 被回收一次，bird 正常空闲退出，未见 fmflocatord 风暴。
  - **下一步**：保留本次后台错误作为基线。先区分启动即有的错误与交互后新增的错误。同次启动同进程重复码会去重，单凭缺少新码不能判断成功。不收账号、验证码、凭证或登录后的完整日志，不要求重复提交密码。尚无依据因本次结果停用后台定位。
  - **v60 其他观察**：平放 177–179° 均报 180°，外屏开/关各 1 次，未显示的外屏绘制两次记录共 6 帧，没复现 v57 的大量重绘。未确认折叠切换。chronod 断点 1 次，vkCreateGraphicsPipelines signal 11 共 6 次，无 VK_ERROR_DEVICE_LOST。25 个活跃窗口峰值 98.02 fps，第二段 62 秒呈现计数未增加，不能据此评估持续滑动表现。
  - **官网复核**：[iAuth 中文站](https://iauth.cc/zh/) 指向 tiann/iauth，页面版本 0.6.0，提示依赖三项修复。[故障说明](https://iauth.cc/zh/troubleshooting/#sign-out) 明确指向 #4766。另据 [兼容性文档](https://github.com/tiann/iauth/blob/main/docs/compatibility.md) 可查 #4767、#4768。官网列出的 iOS 27.2.1 不能当作 iPhone19,4 / 24B91034 实测，第三方宣称的登录效果及隐私未经本项目独立验证。
  - **后续依赖**：v61 已移植 #4767，v62 已移植 #4815。#4768 对应的 fmflocatord 禁用项在后续同步后已存在，见 v71 复核。不要扩大禁用范围。本版未引入第三方登录插件，不修改激活或设备身份。
- **苹果账号登录（v41 有设备身份相关错误，根因未确认，本仓库内不做绕过；外部独立插件见下一条）**：`akd` 报 `MobileActivation -1`、`CryptoTokenKit -3`、`NSOSStatus -25300/-26275`、`AKUnderlyingADIErrors -45059/-43004`、`AKAnisetteError -8001/-8004/-8007/-8025`，随后 `AKAuthenticationServerError -22410`。错误域提示设备激活或身份服务异常，不能据此单独定因，未见苹果说明。以下是更早的记录：v39 截图显示输入账号密码点“继续”后，弹出“验证失败 / 发生未知错误”。日志里没有原因。v40 起搜 `account error in`，只有错误域和错误码。可能是本地服务问题，也可能是苹果服务器不认没有真实硬件身份的设备；若是后者，本项目不做（`CONTRIBUTING.md` 禁止绕过激活等保护，也不得伪造设备身份）。不得索取密码或验证码。
- **苹果账号外部参考（用户 2026-12-27 提供，请 Astra、反重力独立判断）**：
  - 用户原意：这两个项目不是被禁止的，希望参考；用户的目标仍是能登录苹果账号。
  - [`tiann/iauth`](https://github.com/tiann/iauth)（看到的提交 `81cda95892`，GPL-3.0，教程 <https://iauth.cc/zh/>）：上游 iDroid 作者仓库下的独立 Sileo 插件包 `dev.idroid.ext.appleauth`，不在 iDroid 主仓库。README 称支持设置内登录苹果账号与 iCloud（含双重认证）、App Store 浏览下载；不自带苹果程序，首次登录从苹果 CDN 下载约 55 MB。README 要求 `iPhone14,7` / `24B156`，并打开“Sileo 与 rootless”和“插件注入”两个开关（默认关闭），建议用比 0.12.0 新的 iDroid（退出登录依赖 [tiann/iDroid#4766](https://github.com/tiann/iDroid/pull/4766)）。
  - [`zygame/iauth`](https://github.com/zygame/iauth/tree/v0.4.5-duo1) 的 `v0.4.5-duo1`（`eab4db1fe7`）README 明写 O3 / Duo **实验部署**，运行兼容性未验证。主线 `8d97c3c9e9` 标注 0.6.0-duo1，部署和包信息适配不能证明能登录。本分支包名 dev.idroid.panel，勿套用 O3 部署参数。
  - [`GIT-LINCC/nx789j-hakios-ios26`](https://github.com/GIT-LINCC/nx789j-hakios-ios26)（`ddd2fa240e`，多种许可证，见其 `NOTICE`）：红魔 10 Pro（骁龙 8 Elite / Adreno 830）刷机双系统跑 iOS 26.6.2，不是 iDroid 应用。账号说明在 `docs/icloud_apns_guide.md`、`docs/fairplay_appstore_guide.md`；另有图形、存储、相机文档。它自己注明文档由 AI 协助、表述可能偏乐观。
  - 已核实：Duo 的 `Device.phone()` 为真，所以设置里有 Sileo 一项。**未核实**：插件能否在 Duo 的 `24B91034` 上运行；账号是否有被苹果限制的风险（只是担心，没有证据）。
  - 待判断：① `CONTRIBUTING.md`「Nothing of Apple's」禁止**提交**绕过保护（含激活）的内容；用户自行安装独立插件是否受此限制，规则没有写明。② 若可行，是只保证 Sileo 与插件注入在 Duo 上可用，还是另做适配。③ 图形、存储经验哪些可借鉴，需逐项看，芯片不同不等于都没用。
  - Claude Code 的立场：没有移植或编写设备身份、激活相关代码，也没有合并这些仓库的任何内容；未在真机试过插件。这是它的选择，不是技术上做不到的证明。
  - 用户 2026-12-27 补充：只供自己使用，风险自担，希望知道是做得到还是物理上做不到。现有答案：按 iAuth 的 README，**不是物理上做不到**；Duo 上没有验证过。
  - 任何助手都不得索取用户的苹果密码、验证码或凭证文件。
- **用户的硬性前提（v38 反馈）**：不接受用降帧换省电，帧率和功耗要一起优化。不要再建议手选 60 Hz 省电。
- **云端分析固件的方法**：用 `ipsw`（须 v3.x，旧版读不了）从苹果 CDN 局部提取 24B91034 的共享缓存与系统卷，`ipsw dyld a2s/disass/symaddr` 反查，再用 `fwprep cache -patch-only DIR` 试打补丁。需环境放行 `updates.cdn-apple.com`、`wkms-public.apple.com`、`fcs-keys-pub-prod.cdn-apple.com`。固件内容严禁提交。
- **构建派发返回 422 “Actions has been disabled”**：让用户在仓库 Settings → Actions → General 选第一项 **Allow all actions and reusable workflows** 并保存。选“只允许本账号”不行，`apk.yml` 要用 `actions/checkout` 等官方组件。
- **下一步待办**：
- **首要：看 v56 的 2↔3 最长一帧是否从 75–99 ms 降到 50 ms 以下，以及新的 `N stalls over 100 ms`。若仍长，先看是不是小组件的 `setVisibility`（FBScene 更新，约占长停顿 13%）；若无变化，先核对 `cache-patches.version` 是否为 `duo-12`，不要直接换方向。**
- **v56 之后：先做“只让最后睡下的线程盯”（v57 单变量），再单独做上游同步。理由见“全面体检与上游对比”。**
- **顺序：v59 铰链与外屏 → 4 屏（App 资源库）的 GPU 开销 → iOS 专用模式第一步 → 上游同步 → 相机变焦。每版只改一件事。**
  - 手记不必再跑 `probe_v68_journal.py`，云端已用真固件回答了它要查的问题。若仍闪退，看崩溃日志里的 `Journal: P3 patch=` 一行。测距仪仍待实际移动测出读数。
  - **相机与外屏**：两项 WindowArea 状态 0 只说明本次标准接口报告不支持，无法确定是权限还是系统实现。不要继续重复相同探测。相机 3 倍未下传已复现，v36 起 guest/camera 源码改动会进包，可以动手接变焦倍率。
  1. **【蓝牙已通过本轮复测】保留回归依据**：
     - `v30` 中 `seq=1..43` 已全部通过，`seq=48..75` 的 **21 条剩余指令**已由 `probe_v68_bt_seq2.py` 完全拆解完毕：
       - **16 条共用状态回调 `CB 0x1002a29e0`（`BT_VSC_COMPLETE_CB`，回 `status=0` + 0 字节额外负载，仅 Duo 且长度匹配）**：
         - `0xff41` (len=4, `_ACI_LEMetaEnableFeatures`)
         - `0xfd46` (len=1, `_ACI_OlympicWriteLeNumOfCompletedPackets`)
         - `0xffde` (len=1, `_ACI_OlympicSetMinAFHLeChannels`)
         - `0xfdac` (len=4, `_ACI_ConfigureCreateConnection`)
         - `0xfdc0` (len=6, `_ACI_EnableExtendedDuplicateFilter`)
         - `0xfe93` (len=4, `_ACI_AntennaAndPowerDiversityPolicy`)
         - `0xffbd` (len=1, `_ACI_SetDefaultLoggingOptions`)
         - `0xff80` (len=202, `_ACI_HRBSetAFHHostChannelClassification`)
         - `0xfe79` (len=6, `_ACI_SPMICoexType53Config`)
         - `0xff77` (len=1, `_ACI_SCOBufferSizeControl`)
         - `0xff79` (len=1, `_ACI_HRBControl`)
         - `0xff7a` (len=1, `_ACI_HRBAllowedBands`)
         - `0xfe72` (len=2, `_ACI_PHYPowerLevelLoadV3`)
         - `0xfe19` (len=31)
         - `0xfdbd` (len=16, `_ACI_LEMetaEnableFilteringFeatures`)
         - **`0xff1e` (len=42, `_ACI_LeSetScanEnableWithParameters` — 每次重启前的最后一条指令！v31 先回成功并记录 p0、scanning、discovering。)**
       - **4 条带 `ByteStream` 解析器（慎回长度，先保持 `status=1` 或仅按实证反汇编确认后回准确字节数，切忌盲回 0 字节！）**：
         - `0xfe9e` (len=0, `CB 0x1002cb88c`, `_ACI_FastLeConnectionReadLocalCachedInfoEventParser`)
         - `0xfe3b` (len=4 on Duo vs len=1 on D27, `CB 0x1002cc3b0`, `_ACI_ReadEnhancedPowerStatsPerCore`) — 当前 `case 0xfe3b:` 返回 `status=18` (`0x12`)
         - `0xfdf6` (len=32 & len=4, `CB 0x1002cb0c4`, `_ACI_AdvBufExtFilterConfigEventParser`) — 注意检查 `sub-opcode` 回显
         - `0xfe8c` (len=29, `CB 0x1002a5138`, `_ACI_U8EventParser`, reads `>= 1` byte)
       - **1 条工厂校准读取**：`0xfd20` (len=1, `cb=none`, `_ACI_ReadFactoryCalTable`) — 建议先保持 `status=1`。
     - v31 单测覆盖 16 条成功应答、长短错误、非 Duo 拒绝和上述 5 条保留行为。真机打开设置蓝牙页，开关一次并停留，核对 `0xff1e` 的 status、后续指令（含 seq=76+）、会话结束与重启次数，检查能否发现设备。先对照开关两种操作的 `bt Duo scan` 日志，再决定是否按 p0 联动扫描。
     - 上游 `#4968` 修复安卓 Classic 发现时缺 RSSI 或名称晚到丢设备，独立于 HCI 初始化，本版暂不合入。
  2. **【P1】原生 `3x` 内屏桌面卡顿深度优化（保持 `3x`，严禁改 `2x`！）**：
     - 重点盯 `v30/gpu-host.log` 的 3 个实测数据：
       - **`rt-attachment-read-copies: 88,666` (`12.67 GB`)** 与 **`rt-shared-flushed-bytes: 39.08 GB`**（Liquid Glass 任意 UV 模糊在 Mali-G2 无 `feedback_loop` 下仍整张拷贝）；
       - **5 次 `vkCreateGraphicsPipelines signal 11`**（导致 `pipeline-finish-failed` 与瞬时卡顿，本分支已有驱动异常保护和永久失败缓存，需从同次日志核对相邻 `pipeline not made` 的模块、格式、采样数与输入，区分重复失败与不同变体。v31 未改 GPU 或 RUNTIME_VERSION）；
       - **`live refresh 120.0 Hz` vs 内屏实际 `32–55 fps`**：检查 `SpringBoard` 与 `backboardd` 帧步调/大核调度及 `v30` 中 `0xff1e` 蓝牙重启风暴消除后的整体流畅度对比。
  3. **【P2】展开态刚进桌面左半屏 Today View 4 个小组件主体空白**（首滑才刷出；v57 补丁 `duo-13` 真机无效，见 FAILED_ATTEMPTS #27）。
  4. **【P3】其他**：动态默认壁纸（参考 `zygame/iDroid_o3` `ProgramScopeResource` 补丁）。Apple ID 已升为 P1，见上文（已核对参考项目文档，硬件及系统方案不同）。
  5. 展开态内屏相机右上角“Duo 双屏预览 / 看看镜头”已确认原厂相机能双屏并发。iDroid 的权限及独立输出尚未验证，当前 shows() 只选择一路显示。

---

## 5. 开发、测试与 CI 铁律（接手 AI 必读）

1. **禁止重复踩坑**：任何优化前先读 [`FAILED_ATTEMPTS.md`](./FAILED_ATTEMPTS.md)（禁 PanVK、禁运行期 `drop_caches`、禁 `uclamp.min`/锁频/关温控、禁篡改 `soc-generation="H10"`、禁把 `COLOR_ATTACHMENT` 放到线性主机导入内存、禁单独修改 `identity.go` `panels2`、禁对 Duo 蓝牙未知厂商指令盲回 `status=0` 0 字节、禁再启用 Duo `2x` 降分辨率）。
2. **GPU 补丁导出铁律**：改 `/tmp/gpu-src/metal2vulkan` 或 `reims-vgpu` 后，**必须**用 `IDROID_GPU_SRC=/tmp/gpu-src scripts/gpu-sources.sh save <repo>` 导出补丁，并用 `IDROID_GPU_SRC=/tmp/gpu-src scripts/gpu-sources.sh <repo>` 确认输出 `matches`，**严禁**手工 `git format-patch`。
3. **Go 单元测试**：在 `tools/fwprep` 目录下必须运行 `./with-apfs.sh test ...`（直接 `go test` 会缺 `apfs.Xattr`）。
4. **真机 Termux 诊断脚本铁律**：
   - 脚本放 `tools/xring-ksu-module/*.py`，推送前必须本地 `python3 -m py_compile` 验过语法，并用**精确 Commit SHA** 拼 `raw.githubusercontent.com` 链接；
   - **严禁**在 `su -c` 内调用 `curl`（Android `/system/bin/sh` 无 `curl`）；先在 Termux 用户态 `curl -o ~/xxx.py`，再用 `su -mm -c 'LD_LIBRARY_PATH=/data/data/com.termux/files/usr/lib /data/data/com.termux/files/usr/bin/python3 /data/data/com.termux/files/home/xxx.py'` 执行；
   - 访问 `/data/user/0/dev.idroid.panel` **必须**用 `su -mm -c`（mount namespace 隔离）。
5. **CI 构建与版本命名**：
   - 推送前先递增根目录 [`XRING_VERSION`](./XRING_VERSION)（当前为 `v90`）；
   - 通过 `gh workflow run apk.yml -R 1209273749fs-ui/iDroid --ref iphone-duo-xring` 触发构建（`v36` 起 `ios` job 在 `macos-26-intel` + Xcode 26.6 上从源码编译小组件，实测约 2 分钟，之后有缓存。`xcode-27` 与 ARM 版 `macos-26` 在 2026-12-26 都排队 15 分钟后被 GitHub 取消，`cancelled` 表示没分到机器，不是代码报错）；
   - **严禁**使用 `gh run watch`（4 分钟会 401 断连），改用单次 `gh run view <ID>` 轮询；
   - 任何未真机实测的改动必须显式标注 **`尚未验证`**。



