# 天门前期计划

与 v2.3.0 并行，分开提交、测试和发布。沿用 5.167 的决定，维护自己的安卓入口和玄戒 O3 适配，保留 ikernel、gpu-host 和翻译层的上游更新能力。黑底竖光向两边展开。发布前按仓库许可及 TRADEMARKS.md 检查名称、图标、包名、署名和源码。新包名未定。

## 第一个可验证目标

两个应用能同时安装，天门用空白测试目录启动，旧应用仍能独立使用。两个实例不同时写入同一份 iOS 数据。先完成离线检查，实机安装与迁移另行安排。

- app/AndroidManifest.xml 有固定包名、watch 和 settings 任务归属，以及 watchsettings、logs、airdrop、privilege、shizuku、files 等提供方标识。逐一核对调用方、权限和外部链接。不要全局替换 Java 包名，另查 JNI 类路径和资源生成。
- tools/xring-ksu-module/bin/idroid-boostd.sh 的 PKG 和 v226.sh 的 P 当前固定为旧应用。新工具按明确选中的安装包解析 UID 和目录，目标不唯一或无法核实时不操作。旧版测试单仍指向旧应用。
- 检查启动准备、共享套接字、显示服务和退出清理。把互斥保护覆盖到修改数据之前，模拟两个入口同时打开、准备中断和异常退出。不得抢占已有会话。

## 数据往返验证

先用小型合成目录验证。分别测试普通文件、权限、链接、扩展属性、属主和安全标签，记录路径、大小、校验结果和每步完成状态。检查可用空间、挂载点、与应用身份绑定的密钥和授权。目录校验通过不等于登录状态可用。逐步注入中断，验证可继续或退回，旧应用和真实数据原样保留。未通过前不迁移真数据。

## 第一项真机适配

用外屏相机底行作为双屏坐标验证。记录内外屏各自的可视区域、留边、旋转、触摸落点和 iOS 预览区域，在同一镜头、同一比例下点九格。按触摸、iOS 对焦或测光、桥接裁剪、Camera2 结果分段判断。不要根据没有黄框直接改全局坐标。复用验证方法检查游戏上划和折叠切换，分开判断根因。独立入口本身不能证明相机、推送或性能问题已解决。

## 离线资源检查

运行 `python scripts/check_tianmen_resources.py <aapt2路径> <android.jar路径>`。在临时目录用原清单和试验清单分别链接，检查编译后的包名、六个提供方、任务归属和快捷入口，保留 Java 类及 R 的命名空间。test.tianmen.offline 只用于静态检查，正式包名未定。资源包随检查结束删除，不含 DEX 和运行核心，不安装，不接触用户数据。后续要核对运行时 URI、DEX、JNI、目录和会话隔离。

## 离线 DEX 和 JNI 检查

运行 `python scripts/check_tianmen_dex.py <JDK的bin目录> <aapt2> <android.jar> <d8.jar> <dexdump> <llvm-nm> <libidroidpanel.so>`。使用同版已核验的面板库。脚本在临时副本中只调整四个固定提供方标识和 MacDesktop 的安装包常量，不改 Java 类名。按现有脚本编译 Java 8、D8 最低 API 26，回读两个未签名 APK 中的 DEX 和面板库。检查类集合、原生方法声明与导出名称、四个固定提供方字符串及隐藏接口桩。未验证 JNI 调用约定、动态 URI 或服务间实际通信。样本不带 Guest 运行核心，不安装。

## 双进程准备阶段模拟

`tests/host/tianmenlocktest.cpp` 使用 kernel/one_system.h 的真实锁，准备逻辑仅是测试模型。先确认目标与预期目录的设备和 inode 一致，再按真实路径取锁。两条路径指向同一目录时，不能分别按字符串在旁边建锁。只有 kYes 才允许模型写入。两个不同目录可独立更新，准备中断保留原文件。这里假设测试目录和父级稳定可信，不代表已覆盖路径替换、绑定挂载、跨 UID、真实启动进程交接或 APK 共存。正式入口还需验证 UID、包名和根目录，并确保准备阶段到内核接手没有无锁窗口。

## 0.1.0-dev1 独立窗口

开发身份 dev.tianmen.duo.lab。独立源目录 tianmen，黑底竖光打开动画，硬件 Canvas 和 ANativeWindow 尺寸核对，无额外 Android 权限。仅使用 noBackupFilesDir/lab，目录锁仅供本入口自检，不可用于真实 iOS 数据交接。未包含固件、翻译层、ikernel 或原应用资源。旧的 test.tianmen.offline 继续只作离线替身。

用单独的实验密钥库，密码走环境变量 TIANMEN_STORE_PASS，禁止复用正式密钥。JDK 和 SDK 参数分别指向 JDK 的 bin 以及 Build Tools 目录。输出须为新路径。

```sh
python3 scripts/build_tianmen.py --jdk "$JAVA_HOME/bin" --bt "$BT" --jar "$ANDROID_JAR" --clang "$CLANG" --signer "$BT/lib/apksigner.jar" --key "$LAB_STORE" --output "$LAB_OUTPUT"
```

tests/host/tianmen/Gate.java 单独编译成测试 dex，用普通 Android shell 的 app_process 加载包内提取的 libtianmen.so。三个参数依次为库的绝对路径、临时私有空目录和指向它的软链接。不得把替身 Gate 编入 APK。这个测试只验证原生调用，后续检查真实 UID、应用私有目录、生命周期与后台回切。独立安装成功也不表示已能运行 iOS。

### 5.321 天门下一版目录互斥
- gate.cpp 改用 kernel/one_system.h 的 take，只接受 kYes，不抢锁。按目录 fd 解析路径，取锁前后核对设备与 inode。仅限可信空目录；没有解决跨进程移交或绑定挂载问题。候选测试新增两个旁路锁文件为软链接的拒绝与恢复。只在专用临时目录运行，收尾清理测试目录旁 .in-use、.in-use.turn。旧 dev1 的库没有这些功能。
- NDK r29 C++17 API29 未剥离与剥离版本均在手机普通 shell 临时目录通过 JNI 争用、软链接、恢复和四种尺寸测试。未打包，未重复申请安装。上游d7fa558f为macOS监听选项及旧iOS18.6.2扩展支持，未移植。

## 首轮共存验收

dev1 已在 lhasa 与原版并存，独立 UID、私有目录、原生窗口及切换已验证。此包使用目录 flock，下面的内核检查需要 f2328bd 之后的候选库，不能用 dev1 的库代替。

测试替身可选第 4 参数为已核对的 ikernel 可执行文件绝对路径。只在新建、可信的临时工作目录下使用，子目录 blank 为空、权限 0700，别名软链接指向 blank。先让候选 JNI 持锁，再启动独立 ikernel 进程，要求 12 秒内返回 3、输出明确的占用提示、目录仍空，随后释放再取锁。禁止传入真实系统目录。验证的是冲突拒绝。接下来在合成目录中验证父进程到子进程持续持锁、执行失败回退、父进程退出及最后一个持有者退出后的重开。

## dev2 实验内核握手

用独立 CMake 输出目录，沿用 scripts/build.sh 的 Android arm64 参数，附加 `-DTIANMEN_LAB=ON`。旧 iDroid 的构建目录保留默认 OFF。开发版构建脚本接收 `--lab-kernel <本地实验版ikernel>`，只用从可信工作树编译的文件。ELF 标识、架构和选项字符串检查只防误用，不能校验来源。实验内核按 API 33 编译，设备验收限 API 33 及以上。使用 `--check-only` 在临时目录检查，不需要密钥或发布文件。

天门 Gate 从 nativeLibraryDir 下的 libtmkernel.so 启动一次检查，目录为独立空目录 noBackupFilesDir/handoff。工作线程操作，锁副本经描述符 3 传入，标准输入输出共用一对本地套接字。接收端核对规范路径、属主、锁文件和已有占用，转存 fileport 私有描述符后回复 R。父端回 Q，子进程退出，父端持锁至测试结束。没有固件读取或启动。正式加载系统前还要覆盖跨进程故障、路径替换、父进程提前死亡与实际数据准备，不能仅凭 R 推断 iOS 已启动。

tests/host/tianmen/kernel_handoff.cpp 使用 -UNDEBUG 编译，在同一临时目录放入实验版 ikernel。测试会在收到 R 后关闭父端的锁，验证子进程能独自持有。Java 替身传五个参数时，前四个与真实内核拒绝测试一致，第五个为 lab，配套使用启用 TIANMEN_LAB 的 JNI 库。测试目录不可指向现有系统。

### 5.325 独立客体执行
- 用 tests/host/tianmen/guest_fixture.py 新目录 42 或 73 生成自写 arm64 Mach-O、读取初始栈并跳到程序入口的极小加载桩、单页空缓存。均为合成数据。首次缺缓存目录失败退出134，按加载器要求补一页只读空映射后通过。未改加载器。
- 复现仅用单独临时目录，放 hello 到 root/hello，dyld 到 root/usr/lib/dyld，cache 到 root/System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64e，另建空 scratch。普通 Android shell 运行实验 ikernel --root "$PWD/root" --scratch "$PWD/scratch" --log load /hello。真实内核分别报告客体退出0x2a00、0x4900，外层状态42、73。全部临时目录已清。原主进程仍前台。
- 这是独立测试程序走正常客体装载和退出路径，未使用苹果框架，不是iOS启动，也未经过安装版Activity。下一步把测试夹具放入隔离的开发构建内，由安卓入口拉起并检查退出结果，绝不指向用户系统目录。

### 5.326 开发入口加载两个合成客体
- 提供实验内核时，构建脚本加入自写合成夹具，API33以上入口在握手后从自身 APK 解出固定四个文件，临时子目录内走普通 --scratch /hello42、/hello73，分别要求42、73。没有动态指定程序或目录的入口。握手子进程先退出，两个单程序进程另起，尚非同一内核会话。
- 带实验内核、不带内核临时构建通过，拒绝普通内核。真机普通shell的 app_process 用 RunGuest 与实际 GuestTrial、实验内核，在独立临时目录测试正确、第二程序返回错误、缓存缺失三组，结果和清理均通过。没有在安装应用 UID 下验证，不能宣称 Activity 已经启动客体。未为测试单独出包。dev1 摘要未变，原系统前台，22.1℃，保护一致，未迁移。

### 5.331 逐帧提交与回读
- Gate 去掉整批回放，每次仅复制已核对的一张 32×8 Bitmap，由 Choreographer 送入窗口。尺寸一致且 unlockCanvasAndPost 返回后才回执，工作线程等待最多两秒。回执只证明提交，不能证明物理显示。暂停太久会令本轮失败，重建后重试。未安装 dev2。
- 真机 app_process 硬件 Canvas 经 ImageReader 核对 16 帧并输出通过后，退出时 libhwui CommonWorkerThread 在已销毁的互斥锁处 SIGABRT，本组判失败。仅发生在独立测试进程。停止该路径。RunGuest 改用软件 Canvas，16 帧逐像素回读，旧号、半写、不发帧和恢复通过，两段串联退出 0。Activity 的硬件画布另验。
- 离线新增消费端拒绝时不归还，九组协议及 20 轮生命周期过，临时构建两种通过，普通内核拒绝。iDroid 前台 PID 不变，21.7℃，PSI full 0，推送 transport 0。下一步合并验收实际应用的内核执行、前后台中断和窗口，避免单为自检发包。

### 5.332 天门 dev2 应用内合并验收
- 在 b89c6867 上增加完成后轻触重测，忙时忽略。重查生命周期、构建正反例、独立包名和证书后，使用 ../work/ik324/ikernel 合并签名。E:/idroid/result/tianmen-dev2/Tianmen-dev2.apk，SHA256 7b29cf0274afde84213d93b5a68729a045710e8eac1cdf9ea304b3122bfe561c，v3 同 dev1 证书，adb install -r 成功，在机一致。无模块变更。
- lhasa 真正应用 UID 目录锁、三个合成程序及窗口成功。首次 am TotalTime 128ms（非客体耗时），posted=16，2364×1672。截图末帧色板左中右红通道 58/128/211、蓝 232–234，只证实末帧可见，不算逐帧上屏或真实 iOS。普通 shell tap 被拒，未改安全设置，轻触重试待测。改用标准 Activity 启动覆盖重建、启动立即切回，实时日志抓到中断 false/0，重建后 true/16，未见独立 shell HWUI 退出问题。临时 guest 目录计数0。
- 原 iDroid PID 24474 未变，后台三级保护归零，回前台恢复一致，21.7–21.8℃，apsd 1、transport 0。不要重复为合成测试出包。后续重点接入真实显示服务接口，保留新旧目录隔离。

### 5.333 真实 DisplayOut 发送端
- tests/host/tianmen/display_link.cpp 仅编译为独立设备测试。NDK r29 clang++ --target=aarch64-linux-android33 -std=c++17 -UNDEBUG -O2 -static-libstdc++ -I<reims-vgpu/crates/reims-vgpu-c/include> -Ikernel -Igpu/host tests/host/tianmen/display_link.cpp -landroid -lmediandk -lnativewindow -ldl。使用真实头文件，未调用 Vulkan 换窗，换窗替身被调用则失败。两端限定父子 PID 和同 UID，测试专名不连旧应用。
- 真机普通 shell 直接路径通过，再以测试进程环境 IDROID_VULKAN_DRIVER_NAME=libvulkan_panfrost.so 选择异步发送分支通过，未加载该驱动。每组两个 AHB 只注册一次，64 帧各 64×32 逐像素校验，未知号、延迟20ms、重复、乱序归还后每槽独立恢复。CPU 填充及读取，无实际 acquire/release fence。不能据此推断 Vulkan、SurfaceFlinger 或整机帧率。下一步覆盖带同步栅栏的交接与断线。未发包，旧 iDroid 前台 PID 不变，21.7℃，full 0，transport 0。

### 5.334 真实同步栅栏和断线重连
- 5.333 编译命令再链接 -lEGL -lGLESv2。两端分别生成 EGL_ANDROID_native_fence_sync，来自独立离屏 GL 清空操作，未与 CPU 写图绑定。直接路径接收 acquire，异步路径发送端先等。每帧回传 release，子进程等到信号再复用。第32帧已归还后注入缺描述符回包，确认断线、同一父子重新连接、重新注册两块 AHB。真机各64帧像素、重复/乱序释放、退出均通过。未覆盖仍在扫描时断线、真实换窗。未换包，iDroid 前台，21.8℃，PSI full 0。

### 5.335 玄戒实机 GPU 写入与未归还帧断线
- display_link.cpp 改为 GLES 着色器直接写 AHB，acquire 覆盖实际写入。另一进程缓存导入，每帧 glReadPixels 核对。5.334 命令另加 TM_GPU_ONLY=1 测不申请 CPU 读取的分配。首次把线性步长检查套到纯 GPU 缓冲导致测试断言退出，改为只在 CPU 映射前要求。纯 GPU 两路 stride=0 仍正确，CPU 可读组 stride=64。不能拿 GPU 步长推算内存大小。
- 直接与异步各跑两类分配，每组64帧均过。第32帧错误回包重连，第48帧故意保留两张未归还图并断线。真实 DisplayOut 退役、替换 ImageReader，Vulkan 重新绑定由替身确认，新环继续交付，旧两帧到最后逐像素不变。每组正常归还62、废弃2。驱动有忽略编译选项警告。仍含测试读回，释放栅栏不代表真实扫描结束，不能推断整机性能。旧 iDroid PID 24474 前台，21.8℃、full 0、transport 0。下一步把接收端接进实际合成路径。

### 5.336 真机四层合成接真实发送端
- 5.334 命令设置 TM_COMPOSE=1，真实 PlaneRenderer 与 DisplayOut 连用。四层合成，底图逐帧换方向、两块实色控件和一块半透明蓝色控件。序号从0开始，16至31冻结底图只改单个控件，故意覆黑已归还的输入。通过独立管道每两帧限制测试节奏，管道不参与显示协议释放。接收端对合成后 64×32 像素逐一比较。
- lhasa 直接/异步各64帧通过，含缺描述符、断线时持有两帧、重新连接、核对旧图和末尾隐藏。非合成 GPU 模式另两组各64帧通过。NDK -Wall -Wextra 无警告。未接真实 iOS 输入、Vulkan 换窗、显示扫描，不能当游戏或控制中心通过。无 APK 变更，PID 24474 前台，21.8℃、full 0、transport 0。下一步应把图层输入从 CPU 上传改为可选的硬件缓冲导入，对比同一画面的真实代价和释放时序。

### 5.337 不可变 GPU 底图导入
- 仅 tests/host/tianmen/display_link.cpp 定义 TIANMEN_LAB_INPUT。沿用5.336命令，增加 TM_IMPORT=1，底图用另一 GLES 上下文写独立 RGBA AHB，等真实写入栅栏，原 RAM 置黑，渲染器用 EGLImage 直接采样。静止帧沿用纹理，输入转 RAM 时强制重定义，避免写回旧共享图。限制首层、已更新、尺寸格式一致、非受保护，拒绝三种错误参数。
- lhasa 导入和 RAM 对照各跑直接及异步，每组64帧，逐像素通过，含暂停和断线。序号32转33同尺寸回 RAM，旧图抽样保持。常规未开宏 planeandroid 334帧通过。NDK 严格警告通过。未检测到 iDroid 重启，21.8℃，full 0，transport 0。
- 当前每张新底图独立分配，不允许生产者复写，另三层仍走 RAM。未接可复用 Vulkan 图像，未证明省电提速。下一步需要有界租用和最后一次采样完成的回执，避免逐帧分配。未发包。

### 5.338 底图复用与双向 GPU 等待
- 5.337 命令加 TM_POOL=1。两种尺寸各两槽，避开仍作为静态层的当前图。每次合成连同只动控件均更新最后采样栅栏，底图被替换后才允许复用。写入者和合成者在各自 EGL 上下文用 eglWaitSyncKHR 排队等对方，输入栅栏按次复制，调用者保留原件到返回。只在 TIANMEN_LAB_INPUT 下启用。失败或上下文重建时尚不能以此推断可复用，试验要求无重置、失败即停。
- 玄戒直接及异步各64帧，每组47次底图导入，分配4次、复用43次，63个采样栅栏、43次复写等待，含静止底图16帧、同尺寸切回RAM、断线恢复。非池导入两组对照同过；常规未开宏334帧过。NDK严格警告通过。旧 iDroid 前台，21.8℃，full 0，transport 0。只证明合成小图分配次数下降，未测整机性能，未发包。下一步需验证大图、失败回收和真实生产者是否能交出兼容 AHB。

### 5.339 大图实测与输入租用反例
- 快进 3dbd6194。5.338 编译加 -DTM_LARGE，1920×1080。输入回执核对池、连接代、提交序号、槽地址；重连时同槽同序旧代、同代旧序、错槽、重复回执均拒绝。输出已归还或退役时仍禁止写当前底图。未确认的提交阻断写入，不扩池。仅同进程同步回调和注入的过期凭据，未验证真实上下文丢失，不是跨进程租用。
- lhasa 直接 RAM→池、异步池→RAM，四组各64帧逐像素通过。去掉前4帧、静止16帧、强制回 RAM 1帧，各43次 render 调用含忙重试，中位/P95/最大微秒依次为直接 RAM 1805/5519/9004、池 942/1548/3038，异步 RAM 1915/4747/7198、池 888/1136/4726。小图两路复核通过。仅调用耗时，不含输入生成、GPU 完成、回读和上屏，不能当总收益。需要继续验证真实 Vulkan 输入获取成本。
- 原 iDroid 前台 PID 24474，21.7～21.8℃，full 0，transport 0，前后采样电流不可归因。未换包。

### 5.340 Vulkan 设备缓冲到 GLES 四层合成
- 5.339 编译增加 -lvulkan，TM_COMPOSE=1 TM_IMPORT=1 TM_POOL=1 TM_VULKAN=1。独立 NDK 测试生产者用系统 Vulkan 1.1，专用内存导入 AHB，VK_QUEUE_FAMILY_FOREIGN_EXT 交接，导出 SYNC_FD 供 EGL 等写入，临时导入最后采样栅栏供 Vulkan 复写等待。每槽另有设备本地缓冲，行尾多16像素，vkCmdFillBuffer 生成带方向条纹和帧号的图，vkCmdCopyBufferToImage 拷入 AHB。底图无 CPU 映射，有一次 GPU 复制。
- lhasa 1080p 和小图各两路各64帧共256帧逐像素通过，含方向、暂停、断线、池复用和转 RAM。小图 GLES 另128帧回归通过。1080p 每组43次 render 提交中位/P95/最大微秒直接 988/2013/7021，异步1074/2149/5090。未计 Vulkan 上游准备及异步完成，不能宣称端到端提速。PID 24474 前台，21.8℃，full 0，transport 0。
- 仍是独立 Vulkan 设备，不可把生产环境的设备对象直接交给它。gpu-host 的 lock_planes 现走 surface_lock，需在 reims 持有设备的层内处理可导出表面及队列依赖，保留不同步时的原路径。无产品改动。

### 5.341 纹理与缓冲交替、安卓核心构建
- 核对 reims 的 graphics/decode/surface_cache.rs，底层 P::Buffer 和更新的 ShapeTable<P::Texture> 可并存，不能一律读取旧缓冲。5.340 加 TM_TEXTURE=1，测试替身选择来源，纹理更新后将原缓冲覆盖成洋红，vkCmdCopyImage 到 AHB。玄戒1080p直接、异步各64帧逐像素过，每组31次纹理、16次缓冲。未接真实 shape 判定。前台 PID 24474，21.7℃，full 0，transport 0。
- 新建 ../work/src341，reims-vgpu 从本机 src230b 69866b6 克隆。metal2vulkan 用固定9d1c797，首次 CRLF 导致第9补丁冲突，独立克隆设置 core.autocrlf=false 后脚本138项应用成功。../work/rust341 下隔离 RUSTUP_HOME=rt、CARGO_HOME=cargo、CARGO_TARGET_DIR=target，固定 nightly-2026-11-03-x86_64-pc-windows-gnu 及安卓目标。cargo check -p reims-vgpu --target aarch64-linux-android --locked 通过，window 有73条警告；reims-vgpu-c 在 tikv-jemalloc-sys 调 sh 失败，后续补 Git Bash、make 和 NDK 交叉配置。未装包。

### 5.342 上游节电与 Rust C 接口
- 上游 e02e8ba0 是关于页链接。e689ddd8 包含多个节电改动，19文件中9个上下文不同；本次仅移植 kevent.cpp 和对应两组测试。NDK r29 独立编译，lhasa 普通 shell keventactive 全过，keventidle 首次17秒超时，改90秒上限后约20秒全过。30秒计时器在2.2秒内无周期唤醒，短定时能打断，合并、紧急与后台标志通过。不能推断整机续航。原 iDroid PID 24474 前台，21.8℃，full 0，transport 0。下一批单独核 IPC 定时、ADPF 隐藏、交换基线和自旋，保留本地 Duo 压力保护。
- 在隔离 rust341 用 Git Bash sh 配置 tikv-jemalloc-sys，NDK 压缩包提取 make.exe，强制重建 lib/libjemalloc.a，CC=clang.exe --target=aarch64-linux-android33，DUMP_SYMS=llvm-nm.exe -a，SHELL=C:/Progra~1/Git/usr/bin/sh.exe。核对私有符号头和 _rjem_malloc。JEMALLOC_OVERRIDE 指向 rust341/libjemalloc.a，目标 CC 与 linker 均为 NDK aarch64-linux-android33-clang.cmd，cargo check -p reims-vgpu-c --target aarch64-linux-android --locked 通过。window 仍73条警告。仅开发检查，未正式链接或替换手机库。

## dev3 外出试用

入口保留 .Gate。进入 iOS 使用原 iDroid 的桌面启动参数，交给已有任务。仅限本机使用的已核对签名。天门不接管原数据。独立内核自检仍在自己的沙箱运行。

本次外出单次监测脚本为 tools/tianmen/field_once.sh，手机专用目录 /data/adb/tm-field 为 root 0700。约每十秒一次，不保活屏幕。上限十四小时或 5040 点，到 44℃、电量不高于 10%、收到停止标记、重启时停止。安卓仍可能提前结束它。无开机项。按钮在应用自身 no_backup 写 stop-field，下一次检查结束。仪表盘在前台时只收最近一段的帧数、丢帧、最长耗时和秒数，广播限本包、动态接收、要求发送方 DUMP。标记只含时间与 lag 或 display。

用户确认已经回来后，核对设备，再取 current 所指的 field-数字.csv（本次 field-1798869220.csv，勿混入试跑）和可选的 /data/data/dev.tianmen.duo.lab/no_backup/marks.csv。只读取这些数字记录，保存在仓库外，执行 python tools/tianmen/report.py 文件.csv，可选 --marks marks.csv。忽略不完整尾行，明确列出间隔缺失和截断。关联标记前 90 秒。单个采样区间的最慢一帧与逐帧统计有别，长帧窗口次数不能当作卡帧总数。adj=0 与有帧作为活跃的近似，手机放电功率为全机瞬时估算。没有来自具体应用的操作轨迹。日志跨行拆分可能漏计，传输计数不说明通知送达。收尾不自动重装或启动采集。

## dev6 独立客体上屏

从天门选择「独立内核与四层显示」。系统版本 36 以上使用 libtmpanel，低版本和未携带该库时保留兼容显示。开发机也可用具备 DUMP 权限的 shell 通过 `am start -W -n dev.tianmen.duo.lab/.DisplayTrial -f 0x14000000` 重建此页。此别名不接收自定义路径。日常「进入 iOS」仍由已验签的 iDroid 承载。

构建时在原隔离构建参数上加 `--lab-kernel <TIANMEN_LAB 内核> --gpu-include <准备好的 reims-vgpu/crates/reims-vgpu-c/include>`。NDK r29 用 API 33 链接，运行时检查 API 36 的带归还回调接口。开发 APK 只使用 reims 的缓冲接口定义，未装入实验用 Rust 库。

独立 Darwin 程序向共享页写 32×8 的双缓冲图和三个固定色块。Java 核对每帧内容并保留兼容显示所需数据。GLES 从已通知的槽直接上传，首帧全量、后续只上传更新层，输出 512×160 硬件缓冲。原生事务完成且有正的 latch 时间后，工作线程才请求发下一帧，等待上限 150 毫秒。单独的归还回调与释放栅栏决定何时能复用输出。当前末帧留在窗口中，稳定时 16 次提交和接收、15 次归还。150 毫秒等待只用于按帧确认的小型独立客体，不能照搬到交互式系统。

前后台切换只释放预览目录锁，实际运行目录锁一直保持至子进程回收。页面重建取消排队任务，旧画面回调按窗口和批次隔离。独立四层显示仍需验证外屏、真实 iOS 帧和 Vulkan 输入。

## 独立 Vulkan 后端候选

单独复制已按 gpu/sources.lock 和项目补丁准备的 reims-vgpu 与 metal2vulkan 两个干净仓库。运行 `python scripts/prepare_tianmen_gpu.py <副本父目录>` 检查，加 `--apply` 才写副本。不与 tests/host/tianmen 的计时及故障补丁叠用。只编译这个独立目录的 reims-vgpu-c，使用独立 CARGO_TARGET_DIR。此步骤不会更改常规 iDroid 构建或 dev6 的 GLES 显示入口。

候选四槽固定。每块 AHB 首次交接确认内部完成栅栏，复用时只在外部已就绪或没有待等信号时确认。首等 2 ms，超时再等 12 ms。失败不移交 fd，保留未完成工作到退役时排空。退役仍有无期限等待，不保证硬件挂死后能恢复。


## dev7 真机四层输入

选择「Vulkan 四层显示实验」或给 DisplayTrial 加 `--ez vk true`。默认 GLES。独立 Darwin 测试程序每帧产生 32×8 RGBA，仍复制 1 KiB，Vulkan 更新硬件缓冲后用同步文件交给 GLES，合成输出交安卓。四个槽位按回调同步复用，失败隔离至进程退出。未接完整 iOS 桌面，未嵌入 Rust 库。

## dev8 全屏四层实验

入口「全屏四层实验」或 DisplayTrial 加 `--ez full true`。轻点重播，返回退出。Vulkan 输入仍为客体 32×8 渐变图，GPU 放大至当前窗口，底部三层显示进度。此入口不接完整 iOS，也未集成离屏双进程测试程序。

## dev11 真实 iOS 会话

5.377–5.379 天门 dev11 + 宿主 tm2 真机桌面翻页、计算器、返回及重进通过。优先读 CLAUDE_HANDOFF.md。Astra 自动任务已暂停。 真实入口与 Lab 实验各自独立，保留宿主数据和内核。见 [Claude 交接](../CLAUDE_HANDOFF.md)。
