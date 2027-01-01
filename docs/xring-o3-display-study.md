# 玄戒 O3 显示研究与 v2.3.0 复核合并清单

2027-01-01，Astra。以 iDroid feffab73 为代码基线，手机仍为 v2.2.6、模块 v1.28。以下是研究结果和建议，尚未改动待复核代码。HakiOS 只读参考，未执行其代码或移植补丁。上游 tiann/iDroid 仍为 bf683c6f。

## 结论与优先级

1. **先校验帧同步**。多层输出已接安卓显示回执，但跳过了现有显示调度的部分步骤。先补对照证据，再决定是否启用多层定时。启动不固定刷新率，不用猜测的屏幕中断时间。
2. **重点减少生产纹理往返主存**。保留现有 RGBA 硬件缓冲输出和安卓合成器。在 reims 的 Vulkan 最后一遍绘制中直接使用合格的显卡纹理。先做双 RGB 层、一个可回退开关，验证后再扩大。不要把 BGRA 强行当成 RGBA 交给显示芯片。
3. **Memoryless 只补缺口**。驱动确实能分配临时附件，翻译层也已有相关优化。先找实际发生的不必要读写。不要按格式、面积或同一个 IOSurface 名字猜内容没变。不能承诺这三项能解决所有卡顿。

## 一、零拷贝到底省哪一次

HakiOS [0219](https://github.com/soundmidsummer-cloud/haotian-hakios/blob/f02aac2eab07ed48d4e23c961eff23000add9e3d/patches/kernel-0219-sm8750-dpu-smmu-probe-and-direct-scanout.patch) 的直接显示入口对来源、格式、完整源矩形、全屏目标有严格限制，失败退出直接模式。显示控制器、地址映射、面板时钟都是其平台特有。能借鉴的是准入条件、持有和回退。它也没有给出本机通用多层直扫的证据。

本机旧路线和新路线有不同的开销。失败清单第 40 条要省的是原单层最后约 0.36 ms 的拷贝。新多层路径中，kernel/iokit.cpp 汇总变化，kernel/gpu.cpp 发 kCompose，gpu/host/gpu-host.cpp 按修改位调用 surface_lock，需要时等待并下载 Vulkan 结果，plane_renderer.hpp 的 bind_layer 再从 RAM 用 glTexSubImage2D 上传。输出本身已是 AHardwareBuffer。优先省掉的是中间的回读和重新上传。未测到每帧都触发 Vulkan 下载，不能把所有变化量乘二当实测带宽。

**v2.2.6 证据**。按 test-data-v2.2.6 的 1928767 对应本地样本，取 m4r、z4r、b4r 的 .planes 非整帧状态快照，分别 4、5、5 份。14 份都是更新掩码 7、清除掩码 4，13 份有 15c 值 1。28 条层描述全部是 BGRA，哔哩哔哩 5 份底层是 1128×2007。音游底层 1920×1080，目标 (139,0,1604,2853)，上层 2007×2853。两层全传的有效像素为 31,198,284 字节左右，约 29.75 MiB 每帧，120 次每秒约 3.49 GiB/s，未含对齐、回读和输出。快照是稀疏抽样，不说明每帧都如此。哔哩哔哩不能只盯视频色彩转换。

**独立真机对照**。非 root，系统 Vulkan 1.4，Mali-G2-Ultra-NX MC16。临时副本取 tests/host/planeandroid.cpp 的 bench，输出 2007×2853，底层目标改为上面的实测矩形，保留预乘半透明常色上层。每轮 512 次，头 32 次热身。第一帧上传两层，此后按 0,1,3,2,1,2,0,3,2,3,1,0,3,0,2,1 循环。每次等待本次输出栅栏，排序取 120 个样本的第 60、114、119 个。两轮数值用斜线分开，单位毫秒。

|更新位|P50|P95|P99|
|---|---|---|---|
|0 只重画已驻留纹理|0.606 / 0.613|2.641 / 2.469|2.871 / 3.437|
|1 只传底层|2.644 / 2.739|4.611 / 4.960|5.288 / 5.999|
|2 只传上层|4.500 / 5.050|7.430 / 7.985|11.067 / 10.083|
|3 两层都传|5.644 / 5.914|8.897 / 8.980|10.432 / 10.718|

0 是有意构造的成本对照，正常没有更新的请求可能直接跳过。3 的 P95 在这个测试中已超过 120 Hz 单周期 8.33 ms。没有真实内容变化、生产事件、Vulkan 下载、跨进程传递、SurfaceFlinger 或扫描显示。常色可能利于压缩，串行等待不同于在途流水。不能把 P50 差额直接报为游戏收益。

**建议实现点**。按 gpu/README.md 和 scripts/gpu-sources.sh 准备本分支补丁后的 reims-vgpu，查看 crates/reims-vgpu/src/graphics.rs 的 present_surface、surface_present、presented.hold、fill_presented、copy_shown，graphics/present.rs 的在途读取保护，graphics/rt_window.rs 的 draw_begun、encode_with、encode_ready，graphics/sink.rs 的 ScanoutDraw 和预乘混合，以及 crates/reims-vgpu-vulkan/src/rt_platform/ahb_swapchain.rs。不要只改 C++ 把 RAM 地址当纹理，也不能直接跨进程传 Vulkan 句柄。

- 第一阶段只计数。记录每层是否命中可采样纹理、CPU 写入代次、实际下载字节、实际上传字节、等待耗时及拒绝原因。记录每个 swap 的最慢层，区别未命中与同步失败。只开诊断时输出汇总。
- 若命中率足够，由同一 Vulkan 设备读取已等齐的源纹理，在现有最后一遍输出里按层画。先限定两层均为已知 BGRA/RGBA、正常裁剪、已验证旋转和预乘透明度。整组验证后再提交。保留背景清空，不能漏画底层未铺满的黑边。色彩矩阵只应用一次。暂不跨 API 导出每张输入。
- 核心难点是保留上一层。引用计数只能保证对象还活着，不能保证内容不被生产者改写。后续可被复用且需要保留的层，必须在释放前取得 GPU 私有快照或等价的不可变版本。无此保证就回旧路径。确认写者不会等自己的释放信号，不在 present_lock 下等生产者。所有层要么同帧成功，要么维持上一张。不能因一半成功而再次读取已释放输入。
- 先验证 GPU 内部复制保留版，再试安全直读版。把设备内复制、主存往返、直扫分别计数。只有新旧两条路径在切换时共享同一代缓存，或已取得完整刷新时，才允许无缝切换。第三方改动只走 gpu-sources.sh save。

## 二、显示同步与闪烁

参考 [0204](https://github.com/soundmidsummer-cloud/haotian-hakios/blob/f02aac2eab07ed48d4e23c961eff23000add9e3d/patches/kernel-0204-sm8750-latched-present-and-frameinfo.patch)、0212、0218 和 [验收方法](https://github.com/soundmidsummer-cloud/haotian-hakios/blob/f02aac2eab07ed48d4e23c961eff23000add9e3d/docs/O2_ACCEPTANCE.md)。借鉴按帧核对请求、提交、接收、释放、超时的方法，不照搬 TE、DPU 寄存器或提前量。

- 已确认差异。kernel/iokit.cpp:3839 在 composed 时不算 asked_ns，3937 附近不给多层积压判断传刷新周期。kernel/display_planes.h 的 Frame 不携带 not_before_ns。原路径 gpu-host.cpp:5052 以时间和颜色状态调用 note_presented，多层 plane_renderer.hpp:302 使用默认参数。现在不能断定它导致旧版卡顿。多层属于新代码。
- note_drawn 用于归属匹配，不能当上屏时间。DisplayOut 会经 swap_images.hpp 按时间关联图像，只有归属确定才传部分定时信息。app/jni/display.c 的 on_complete 取得 present fence，等信号后用 kDisplayOnGlass 回传；释放输入、归还 AHB、显示回执是三件事。多层不走原 Vulkan 调色，不能只把 applied 改成 true。检查原生色温、夜览、切换时颜色是否跳变。
- 建议加按屏幕、会话代次、swap ID 和提交序号关联的轻量计数。终态分为已上屏、已放弃、回执未知，统计未闭合、错序、重复归还和延迟分布。显卡提交成功、没收到回执、时钟为零都不能记成已显示。busy 只保留增量时不能记上屏。旧单层异步迟到与新多层同步交付交错，专测错配。
- 先做只记录的影子计算，再给多层单独开关接入现有 frame pace。只用同一单调时钟和有效且明确归属的回执。对照早交、迟交、接收队列深度和上屏间隔。先排除重复等一帧和队列饿死，再考虑改提前量。不要让同步、渲染优化同时上线而分不清原因。

## 三、Memoryless 在本机的意义

[Annibale 0005～0007](https://github.com/soundmidsummer-cloud/haotian-hakios/tree/f02aac2eab07ed48d4e23c961eff23000add9e3d/patches/annibale) 分开处理未使用的附件、起始不读和最终不写。高通 GMEM 分块与波前设置不移植。对方还为中途拆段留有物理存储，不能把 Memoryless 理解为永远不用内存。

本机用 NDK r29 临时程序独立测量。Vulkan 查询外部 AHB，最优平铺、颜色附件加采样用途，RGBA8 和 RGBA16F 返回成功、特性位 7，BGRA8 返回 -11。SYNC_FD 信号量特性 3。普通临时附件及加 INPUT_ATTACHMENT 两种组合，RGBA8、BGRA8、RGBA16F 各 1× 和 4×，256×256 图像共 12 组都能创建并绑定惰性内存，交集掩码 0x40000。两类查询约束不同。没有验证整屏分配、实际 tile 驻留、全套反馈循环、导入每种真实缓冲或省电效果。驱动还列出 load_store_op_none 与 dynamic_rendering_local_read，应用是否启用需另查。参见 [Vulkan 附件说明](https://docs.vulkan.org/samples/latest/samples/performance/render_passes/README.html) 和 [Android 硬件缓冲扩展](https://docs.vulkan.org/refpages/latest/refpages/source/VK_ANDROID_external_memory_android_hardware_buffer.html)。

iDroid 自有 gpu/patches/metal2vulkan 已含 Runtime-prune-unused-trailing-Memoryless、Runtime-allow-transient-Memoryless、Omit-final-stores、动态渲染和 MSAA 相关补丁。需先看当前有效开关与命中率。保持已有 Mali BGRA 压缩和大半浮点画布例外。失败清单第 33 条已排除只做显存池复用。

复算 v2.2.6 五组 cc*.gpu 的 22 条 m2v-costs，分母取 sampled 后的总毫秒，分子只累计方括号中已列出的类别。合计 3145.4 ms。2007×2853 BGRA8Unorm Load fetched 1654.7 ms，Clear fetched 456.2 ms，合计 67.1%。列出的所有 RGBA16Float 主目标合计 116.8 ms。fetched 是用途标记，不能推断一定读了显存。日志按主目标列重项，看不到同一段的第二附件，116.8 ms 也不能作为 Memoryless 优化的收益上限。

建议按附件记录申请、裁掉、需要输入、真实写掩码、清零、最终存储、拆段保留、解析目标和回退原因。只有确认整个渲染段无读取、写入、混合依赖或后续消费的尾部附件才裁掉。临时且结束后不再读才考虑丢弃最终存储。中断恢复、后改 store action、局部覆盖、别名、MSAA 解析和跨命令缓冲区要保留正确内容。不要把持续保留的多层底图、AHB 输出或跨帧模糊图改为临时附件。

## 四、收到云端意见后的合并顺序

先修确认的正确性和生命周期问题，再依次对照同步、Vulkan 内合成、临时附件。现有 --planes 1 保留为最外层回退。以同版本同场景比较，温度、电源、背夹和日志量尽量一致。至少覆盖 1000 次提交、10 轮整帧与增量切换、隐藏重进、折叠、暂停拖动、全屏视频、两类游戏、控制中心第 3～10 次及桌面旋转。记录 P50/P95/P99、掉帧与重复、CPU/GPU 时间、每帧上传下载字节、内存峰值及无详细跟踪时的功耗。画面方向、色彩、触摸、保留层或释放时序有任何回归就先关闭新路径。不能把本机离屏结果当成发布结论。
