# 天门接手说明

请先用简体中文和用户沟通。用户希望 Claude 在天门能操作真实 iOS 后接手优化。先查看当前手机和 Git 状态。不要把独立测试图、Activity 启动成功、系统加载动画当成 iOS 桌面可用的证据。

## 先看实机结论

2027-01-02 实机 lhasa，安卓保留两个包，无重启、卸载、清数据或迁移。核对 CI 构建提交、制品摘要、V3 证书以及覆盖安装后设备 APK 的 SHA256。tm1 的私有虚拟屏启动被安卓拒绝。tm2 改为 SurfaceControlViewHost。dev10 有真画面但外层窗口先收触摸，dev11 改成 setZOrderOnTop(true) 并使用透明 Surface。输入顺序从外层 13、内层 14 变为内层 13、外层 17。已合入远端审查说明 cfedc7685，旧方案不再使用。

- 原宿主更新时系统自动重启应用。tm2 的 home-ready 出现约 25 秒，不能当作天门冷启动时间。dev11 从 DeskTrial 验收，物理窗口 2364×1672，SurfaceFlinger 父子链为天门 SurfaceView、SurfaceControlViewHost、宿主 PanelView 对应 Surface 和 iDroid panel。输入记录 first touch。内屏桌面翻到第二页，点实用工具、打开 iOS 计算器，不改已有计算；上划回文件夹，点空白收起，反滑回首页。返回第二页和首页对各自参考的 40×28 网格平均差均约 0.02，阈值外格数均为 0。仅在已确认界面操作。
- 安卓返回后服务记录归零。从正常天门图标进入 Gate、点击主按钮，再次收到 connected 和 panel connected。普通 Desk 受安全窗口保护，验的是绑定、图层、输入顺序和进程，不截取安全窗口。宿主 PID 6420 和 home-ready 1798881241 均未变。末次温度 25.9℃，可用约 3.0 GiB，PSI full 0.01，apsd 启动 1、传输 0，无新增 GL 故障。现场实验排除 1798878514–1798878553、1798880647–1798880755、1798880960–1798880995、1798881215–1798881588。天门正常入口仍在前台。Astra 的周期任务已暂停，用户指定接下来由 Claude 接手。

## 首要限制与后续建议

1. 仅验证展开内屏的基础操作和已运行会话重连。宿主完全退出后只从天门冷启动已通过（5.381，26 秒）。旋转已通过模拟（5.382）。还没测真折叠、锁屏恢复、多指、键盘、麦克风、相机、手柄、音频、系统返回映射及长期稳定。原版启用锁屏偏好时桥接会拒绝连接，不要绕过。宿主桥没有照搬原 Activity 全部外设初始化和首次引导，需逐项补测。
2. **内存保护和限速已修（dev12，5.380）**。天门前台时宿主跟着进 top-app，模块照常工作，退出会还原。手机的 `/data/adb/idroid-keep.txt` 保留天门不被模块停掉，别删，除非已装上带仓库改动的新模块。原监测脚本按原宿主前台统计的 shown、可见状态、后台时间仍不等于天门的实际状态。
3. tm1 首次更新后，六个图标从目录外变为注册表布局统计中缺失，实际总数从 68 到 62。tm2 最后仍为 62，已有其他 8 项在文件夹内。未检查这六个包的实际文件，未证明数据丢失。已知旧问题，不为此重启或清理。
4. dev8 中断实验曾看到 FD 增长，dev12 真实桌面连续进出 6 次句柄不涨，dev8 的独立实验没有重测。后续需验证会话互斥、延迟回调和意外断连。独立 Vulkan 多层尚未替换真实 iOS 显示路径。
5. 用户建议尽量用足一轮的测试，不为纯诊断打包。用户出门后立即停止手机访问，明确返家前只做电脑离线工作。严禁并行安装、动账号、看聊天，勿恢复已停止的压力回放。优先保留 iOS 前台。不向外部服务上传真实画面或日志。

## 等用户

自动推进到 2027-01-03 16:00。下面的不要自己做，攒着一起问：

- 同意更新宿主包（会重启 iOS，未保存内容会丢）：装上新桥后转屏不再断 0.67 秒，外屏方向锁也在里面。攒多几项再问。宿主要从 `tianmen-session-241` 构建，先把 `TianmenBridge.java` 搬过去并核对它依赖的 `DuoOrientationLock` 等在那条分支上存在。
- 真合上、展开一次：看外屏 iOS 是否换成外屏布局。
- 锁屏再解锁：看天门是否自动接回。
- 结束宿主进程，验证自动重试（可能影响正在运行的 iOS）。
- 控制中心和打歌的手感，不插电的发热。

## 代码和安装包

- 主工作区 `E:\idroid\iDroid`，分支 `iphone-duo-xring`。宿主视图接口提交 `ab8a3f07a`，客户端 dev11（813ff9d4d）。先读本页，再读 CODEX_HANDOFF.md、HANDOFF.md、DEVELOPMENT_LOG.md 最新段落。上游 tiann/iDroid 已到 257f93b24，暂停时钟的客体组件在本分支缺失，不能直接摘。
- 配套宿主单独从手机实际安装的 v2.4.0（c4ea001a）切出 `tianmen-session-241`，本地工作树 `E:\idroid\work\session241`。只叠加会话服务、清单和版本标记。这样不把主分支未随 v2.4.0 验收的内核或图标管理实验一并带入。主分支已经有同一份服务代码，无须反向合并整条发布分支。
- 天门包名 `dev.tianmen.duo.lab`，原应用 `dev.idroid.panel`。系统卷、应用数据、启动、翻译、GPU 服务与设备桥仍由原 UID 负责。严禁把两套内核同时指向同一份数据，不迁移用户目录。当前阶段仍需要安装两个应用。
- 天门 `tianmen/Field.java` 的主按钮打开 `Desk`，备用按钮保留原来的 MainActivity。独立 Lab 里的 16 帧渐变、Vulkan 和四层全屏仅供实验。真实桌面使用宿主的 PanelView 和 PanelLink，保留单层安全默认。不要拿 Lab 或离屏数字宣传真实桌面性能。

## 真实会话

天门 Desk 持有物理窗口和 SurfaceView，将窗口令牌、宽高交给签名限定的宿主服务 `app/src/dev/idroid/panel/TianmenBridge.java`。服务核对调用者 UID 与证书。在同一物理显示上用 SurfaceControlViewHost 挂载真实 PanelView，调用 Kernel.boot 复用或启动原 iOS，连接 PanelLink、HomeReady、AudioLink、MotionLink。客户端用 setChildSurfacePackage 接收交互式视图。系统负责传递触摸。无共享用户目录、无全局输入注入。切出后解绑并回收。旧 dev9 和 tm1 启动虚拟屏 Activity 被安卓拒绝，已移除，勿恢复。

- 正常入口从天门图标点主按钮。验收用 DUMP 权限别名 `adb -t <当前传输号> shell am start -W -n dev.tianmen.duo.lab/.DeskTrial -f 0x14000000`。仅验收入口允许桌面粗网格检查，普通入口启用安全窗口。先用 adb devices -l 核实只有指定测试机 lhasa，不能照搬历史传输号。
- 核对物理显示前台、TianmenBridge 服务绑定、嵌入的 SurfaceView、iOS 就绪及真实触控结果。仅有 connected 只证明窗口交接。桌面未确认不做手势。授权只测试桌面、无隐私页面，不打开聊天，不发消息。系统加载期间保留现场，不能凭黑底或转圈回退。
- 退路保留天门主页「打开原版 iDroid」及原应用桌面入口。退出天门后确认嵌入界面和连接释放。若只需恢复原界面，启动原包的桌面 MAIN/LAUNCHER 任务，勿卸载、清数据或重启。遇电池 44℃、严重内存压力、前台被杀、显示故障或临时参数无法恢复，遵循交接中的停测条件。
- 升级前本机的旧 iOS 布局已有 68 项，目标六个图标齐全但已不在同一文件夹。之前的 652134 是历史基准。不要覆盖用户整理结果。用户关心启动转圈、重载图标、内屏右转、控制中心卡、相机底行、原生通知和后台存活，这些留待后续独立验收。

## 构建与核验

宿主使用 GitHub Actions 的 apk.yml 手动触发配套分支，核对提交、构建产物摘要、APK 签名、包名和版本号，只覆盖安装。天门用 scripts/build_tianmen.py，JDK 21、Android 37、NDK r29，工具在 E:\idroid\work\bin226。使用既有本机密钥和 DPAPI（在用户目录的 .android 下，tianmen-lab 开头），只在内存解密，禁止将凭据写入仓库或输出。天门签名 SHA256 为 f1497c79e951da95222672936eb060df5de6c76cbfc8d844eb2e5647c21f61d4，宿主为 de6b9aa2c43eb875d3d9a16031bdaa9a5dca43e3316d36a1e87bb9a1bca6c8e2。保留独立 Lab 需要传入现有 ikernel 和 reims-vgpu-c 头文件。无需重新打内存模块。


## 本次实际安装文件

- 宿主分支 tianmen-session-241，5e649a5af，[CI 53276386151](https://github.com/1209273749fs-ui/iDroid/actions/runs/53276386151)，versionCode 2818，系统显示的 versionName 是 0.0-unknown。文件 E:\idroid\result\tianmen-dev10\Tianmen-Host-v2.4.1-tm2.apk（路径中的 dev10 是构建时目录，最后配对的客户端是 dev11），SHA256 为 b2a4a61c19bb45f2dfe2a901ae8ef953d369e66b21fdb937daf444645875c3e6。
- **当前在机是 dev13**，E:\idroid\result\tianmen-dev13\Tianmen-dev13.apk，SHA256 b1c803002221412c389662e20236459c2923678c3a28e41bff447a2139cedd39，宿主仍是 tm2。dev12 在 result\tianmen-dev12，可作退路。
- 天门文件 E:\idroid\result\tianmen-dev11\Tianmen-dev11.apk，SHA256 为 27be9704c606e841b85599f4715ae145bac4cb373a79cca712cdf89e52cf7d7f。客户端和宿主服务已在主工作区合并，配套分支用 v2.4.0 基线。后续改动须明确选用哪一个分支构建。
- 可运行 `python tools/tianmen/session_check.py <传输号>`。只读检查窗口、服务、图层父子链，不做输入、不留截图。若系统输出格式变化，检查原始字段后再判断。脚本返回成功也不能单独证明 iOS 可操作。
