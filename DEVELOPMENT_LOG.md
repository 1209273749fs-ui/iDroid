# iDroid × 小米 18 Fold（玄戒 O3 / iPhone Duo）开发与性能追踪日志

> 本文件作为项目根目录下的单一事实来源（Single Source of Truth），用于记录每一次底层适配与性能优化的目标、实测证据、修改内容、Git Commit、测试条件与量化结果，防止重复造轮子、防止脱离实测盲目改代码。
> 配套避坑文档见 [`FAILED_ATTEMPTS.md`](./FAILED_ATTEMPTS.md)。

---

## 1. 目标设备与硬件指纹（已实测确认）

| 项目 | 实测值 |
| :--- | :--- |
| 宿主机型 / 代号 | 小米 18 Fold / `lhasa` |
| 宿主系统 / 内核 | Android 17 (SDK 37) / HyperOS `OS4.0` / Linux `6.18.21-android17-5` (`aarch64`, 4K 页) |
| SoC / CPU 拓扑 | **玄戒 O3**（10 核：`0-3` 4×3.15 GHz 小核，`4-7` 4×3.69 GHz 大核，`8-9` 2×4.36 GHz 超大核；支持 `SVE2`/`SME`/`SME2`/`PAuth`/`BTI`，**无硬件 `FEAT_CSSC` / `FEAT_PAuth_LR` / `FEAT_CPA`**） |
| GPU / Vulkan 驱动 | **Mali-G2-Ultra-NX MC16**，`v1.r56p0-15bet0.62068c9e2b6dab93feff4ddf773d9a12`，`drvVer=0xe000000`，`drvID=9` (`VK_DRIVER_ID_ARM_PROPRIETARY`) |
| GPU 内存与扩展实测 | `heap0=15104 MiB`, `heap1=1432 MiB`; `Private=mt8`, `Shared=mt14(HOST_CACHED)`, `img_linear=0x1040`; `VK_EXT_external_memory_host=true` (`align=4096`, `offered=0x2`), `VK_KHR_dynamic_rendering_local_read=true`, `VK_EXT_shader_tile_image=true`, `VK_EXT_rasterization_order_attachment_access=true`, `VK_EXT_attachment_feedback_loop_layout=false` |
| 宿主内存 / Root | 16 GB RAM（`MemTotal=15.00 GB`）+ 16 GB ZRAM；临时 KernelSU Root + Termux |
| 目标 Guest 固件 | **iPhone Duo**（`iPhone19,4` / `V68AP` / iOS 27.2.1 `24B91034`，外屏 `1398×2034`，内屏 `2007×2853`） |
| 代码分支 | `1209273749fs-ui/iDroid` 分支 `iphone-duo-xring` |

---

## 2. 严格开发管理机制（执行准则）

1. **先查记录再提方案**：每次提出优化前，必须先查阅本文件、`FAILED_ATTEMPTS.md` 及 `git log`，核对是否与历史方案重复或冲突。
2. **无新证据不重复**：若方案与历史失败尝试相似，必须给出新的实测数据或底层硬件证据，否则禁止重复实施。
3. **先立假设再改代码**：每次修改前写明“可验证的性能假设”与“预期变化的客观指标”（如 `rt-imports-refused` 降为 0、CPU 功耗瓦数下降、帧时间 p50/p90 下降等）。
4. **单变量性能隔离**：**性能与温控类优化严格每次只改 1 个独立瓶颈**，避免多个性能改动混在一起导致无法归因；若存在完全正交的功能修复（如相机 plist）需合并以减少用户装包次数，须提前说明并分别对应独立指标。
5. **可恢复 Git 基线**：每次改动前明确当前稳定基线 Commit；未经用户明确确认，不进行大规模架构重写、不删除历史记录、不强制覆盖稳定历史。
6. **只认实测数据，不认“感觉”**：编译通过、单元测试通过、代码更简洁、主观感觉流畅，**均不算性能优化成功**。无法取得真机数据时，一律显式标注 **`尚未验证`**，严禁编造或推测结果。
7. **前后对照与条件标注**：每次性能汇报必须提供修改前 vs 修改后的量化数据，并明确测试条件是否一致（是否带散热背夹、运行时长、屏幕状态、Boost 守护版本）。
8. **三连无效即停机复盘**：若同一方向连续 3 次修改均无客观可测量改善，立即暂停该方向，重新审视性能瓶颈与架构上限。
9. **严禁作弊式优化**：禁止通过解除温控、锁定最高频率、抬高 `uclamp.min` 强制锁频或关闭系统安全机制来掩盖性能/发热问题。
10. **小白可读汇报**：每次任务结束后，用非程序员能看懂的语言总结：**做了什么 / 为什么做 / 有什么证据 / 结果如何 / 下一步是否值得继续**。

---

## 3. 标准化基准测试计划（Standard Benchmark Protocol）

为了保证后续每一轮优化的“修改前 vs 修改后”具备严格可比性，后续真机实测统一按以下标准执行：

### 3.1 固定测试条件（每次记录必须写明是否偏离）
- **散热条件**：优先 **裸机（不装散热背夹）** 测试；若装了散热背夹，必须在结果表中显式标注 `带散热背夹`，不得与裸机温度直接横向比较。
- **屏幕形态**：小米 18 Fold 展开内屏（`2007×2853`），起始环境为手机静置降温至待机温度（约 35–42°C）。
- **Root 辅助守护**：`idroid-boostd v1.1`（无 `drop_caches`、无 `uclamp.min` 锁频，仅负责开局一次性清后台空闲包 + 实时记录功耗瓦数/温度/Top-8 CPU 进程）。
- **固定操作序列（持续 3 分钟）**：
  1. 启动 iDroid 至桌面图标全部加载完成（记录冷启动耗时）。
  2. 桌面左右翻页 + 滑入 App 资源库 30 秒。
  3. 依次打开「设置（含二级菜单）」「天气」「日历」「时钟」「相机」并各停留 15–20 秒。
  4. 静置桌面 30 秒，观察空闲功耗与温度是否回落。

### 3.2 必须采集的 2 份客观数据
1. **iDroid 诊断日志包**（`idroid-logs-*.zip`），提取：
   - 渲染帧时间：`median_frame_ms`、`p90_frame_ms`、活跃窗口中位 FPS；
   - GPU 零拷贝与拷贝风暴指标：`rt-imports`、`rt-imports-refused`、`rt-copied-writable-compared-bytes`、`rt-copied-live-most-kib`、`rt-copied-base-most-kib`、`rt-over-copy-bytes-pitch`、`rt-surface-plane-copy-bytes`、`rt-refused-gap`、`command-buffers-failed-internal`；
   - 内核与内存指标：CSSC `SIGILL` 风暴次数、Jetsam 杀进程次数、`fwprep-camera.log`。
2. **Termux 功耗与热监测面板**（`su -c 'sh /data/adb/idroid-xring-boost/action.sh'`），提取：
   - 前台运行期 **电池实时功耗（W）** 与 **电池温度（°C）**；
   - 芯片温度：`cpu-8-1`、`cpu-8-2`、`gpu-ss-1`、`gpu-ss-2`；
   - 运行期 **Top-8 高占用 CPU% 进程**；
   - 内存：`MemAvailable` 与 `ZRAM 已用`。

---

## 4. 关键性能基线演进表（全部基于真实手机日志）

> **当前稳定基线 Commit**：`48a3d85`（已真机验证，Run `51694008177`，较 `b5eddc3` 实现 100% 零拷贝与 p90 降 8×）
> **上一稳定基线 Commit**：`b5eddc3`（Run `51608223803`）

| 批次 | Commit / CI Run | 测试条件 | `cmd_buf_fail` / `rt-refused-gap` | `median / p90` 帧时间 (活跃窗口) / 中位 FPS | `rt-imports-refused` | CPU 影子比对字节 (`compared-bytes`) | 影子峰值内存 (`live+base`) | `over-copy-pitch` / `surface-plane-copy` / `over-copy-image-memory` | 功耗与温度 / Jetsam | 验证状态 |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **v8** | `16338de` / `51591185312` | 裸机，~5 分钟，无 Boost | `5,549` / `13,911` | `12.55 / 25.40 ms` (`24.8 fps`) | `136 / 136` (100%) | `15.67 GB` | `40.9 MiB` | `8.88 MB` / `0` / — | 严重发热，左半屏 27% 闪烁，Jetsam 30 | 已真机验证 |
| **v9** | `b5eddc3` / `51608223803` | 裸机，~6 分钟，Boost v1.0 | **`0` / `0`** | `3.45 / 40.10 ms` (`27.6 fps`) | `373 / 373` (100%) | `66.85 GB` | `315.0 MiB` | `16.27 GB` / `13.35 GB` / — | 退出仍 `cpu8: 62°C, gpu: 63°C`（烫手） | 已真机验证 |
| **v10** | `b5eddc3` / `51608223803` | **带散热背夹**，~9 分钟，Boost v1.0 | **`0` / `0`** | `2.60 / 51.20 ms` (`26.2 fps`) | `1,173 / 1,172+` (100%) | **`194.31 GB`** | **`1,014.1 MiB`** | **`79.93 GB`** / **`64.95 GB`** / — | 带背夹仍 `48–49°C`；可用内存跌至 `719 MiB`，Jetsam `64` | 已真机验证 |
| **v11** | `48a3d85` / `51694008177` | **裸机**，~4.5 分钟（首启），Boost v1.1 | **`0` / `0`** | **`2.50 / 6.30 ms` (`40.2 fps`)** | **`0 / 252` (0%!!)** | **`0 B` (清零!!)** | **`0 MiB` (清零!!)** | **`6.39 MB`** / **`1.15 GB`** / **`19.05 GB`** | 启动峰 `8.5–11.5W / cpu8=82°C`；交互 `3.1–6.6W`；**静置 `1.4–2.0W / 47°C`**；**Jetsam `0`** | **已真机验证** |
| **v11b** | `48a3d85` / `51694008177` | **裸机**，~2.5 分钟（二次冷启），Boost v1.2 | **`0` / `0`** | **`2.30 / 10.00 ms` (`24.5 fps`)** | **`0 / 100` (0%!!)** | **`0 B`** | **`0 MiB`** | `10.3 MB` / `0` / `4.56 GB` | 着色器编译从 `61s` 降至 `3.2s`；`libgpuhost.so` 降至 `6–27%`；但 **`iOS:trustd (84–102%)` / `mobileassetd (99%)` / `Books (102%)` / `SpringBoard (133%)` 飙至 `9.9–12.7W / cpu8=80°C`**；静置 `2.5W / 45°C` | **已真机验证** |
| **v12** | 待填 / 待跑 | 待测（裸机 3 分钟，Boost v1.2） | 预期 `0` / `0` | 预期稳定 | 预期 `0` | 预期 `0 B` | 预期 `0 MiB` | 同基线 | **单变量假设**：`iOS:trustd` 降至 `<20%`，启停/开 App 峰值功耗从 `10–12.7W` 显著下降 | **尚未验证** |

---

## 5. 迭代开发记录（按时间顺序）

### 阶段 A：让玄戒 O3 + iPhone Duo 从“无法启动/黑屏”走到“可进入桌面与打开应用”
- **核心 Commit**：`a849e6e` → `bc26783` → `c1b1cb7` → `6c8920d` → `f26f48e` → `42b1079` → `9da94e4` → `e66f73e` → `3f9ef5a` → `0594be4` → `ffa0f2d` → `8b80186` → `99534d9` → `b2d104c`
- **解决的关键问题**：
  1. 注册 iPhone Duo (`24B91034`) 共享缓存 UUID 与代码补丁，支持 `dyld_shared_cache_arm64e_x1` 与 `.idroid-islands`。
  2. 为玄戒 O3 缺失的 `FEAT_PAuth_LR` (`PACIBSPPC`)、`FEAT_CPA`、`FEAT_CSSC` 指令建立内核级重写与模拟，解决启动崩溃与高频 `SIGILL`。
  3. 适配 iPhone Duo 内外屏分辨率（外屏 `1398×2034`，内屏 `2007×2853`）、双屏切换、触摸路由与 `grade_cputype` 应用启动拦截。
- **验证结果**：已成功进入 iPhone Duo 桌面，应用可正常打开，屏幕比例与触控正常（`v6`/`v7` 日志验证）。

### 阶段 B：修复 Mali-G2 渲染完整性、液态玻璃与 `corecrypto` CSSC 陷阱风暴（v8）
- **Commit / CI**：`307b3b7`、`16338de`（Run `51591185312`）
- **目标**：消除桌面/小组件黑框与资源库黑背景，修复 Duo 返回桌面手势，消除 `corecrypto` 内 10k–100k 次 CSSC `SIGILL` 陷阱风暴。
- **修改内容**：
  - 适配 Mali-G2-Ultra-NX 分离式 buffer/image 内存类型（`private=8`, `shared=14`, `img_bits=0x1040`）与双平面 `RGB10A8_2P_XR10` (`550`) GPU 驻留。
  - 开启 GPU RenderBox 与液态玻璃渲染；修复 Duo 上滑回桌面手势与 QuickActions FIFO 路径。
  - 在 `kernel/isa_compat.cpp` 补齐 `corecrypto` CSSC COW 页修补。
- **真机结果（v8）**：液态玻璃与 App 资源库背景恢复正常；CSSC 10k/100k 陷阱风暴归 `0`；但暴露出左半屏 27% 闪烁与严重发热。

### 阶段 C：修复双平面 XR10 左半屏闪烁与命令缓冲失败风暴（v9 / v10）
- **Commit / CI**：`58191a2`、`b5eddc3`（Run `51608223803`）
- **证据**：`v8/gpu-host.log` 出现 `command-buffers-failed-internal = 5,549`、`rt-refused-gap = 13,911`，左半屏仅绘制 `772/2853` 行（27.06%）。
- **修改内容**：
  - 修复 `reims-vgpu` 中 `shapes::texel_bytes(550, info)` 将 16-bit 平面误算为 4 字节（应为 2 字节）的 Bug。
  - 调整 Duo Jetsam 水位（`kernel/proc.cpp`）并增加 V68 相机配置扫描与 `fwprep-camera.log` 导出。
- **真机结果（v9 / v10）**：
  - 左半屏闪烁彻底消失，`command-buffers-failed-internal` 与 `rt-refused-gap` 双双归 **`0`**；
  - 活跃窗口中位帧时间从 `12.55 ms` 降至 **`2.60–3.45 ms`**（提速 3.6×–4.8×）；
  - 但长时运行依然极烫（v9 裸机 `62–63°C`，v10 带背夹仍 `48–49°C` 且后期 p90 帧时间恶化至 `51.2 ms`），且相机因 `Front Camera has no D27 session presets` 未生效。

### 阶段 D：Root 侧内存腾空与实时热功耗监控守护（`idroid-boostd v1.1`）
- **Commit**：`104bdf1` → `58c166a` → `60fb8bb`（已在手机端实装运行，PID `8279`）
- **证据**：宿主开机时 `MemAvailable` 常仅 `3.5 GB`，v1.0 中运行期 `drop_caches` 导致呼出控制中心卡死 9 秒。
- **修改内容**：
  - v1.1 彻底移除运行期 `drop_caches` 与 `uclamp.min=15` 抬频，仅保留“首次启动该 PID 时一次性清理安卓后台空闲包”，增加退出 6 秒防抖，并加入前台采样的功耗（W）/温度/Top-8 CPU% 性能剖析器（`/data/local/tmp/idroid-thermal.log`）。
- **真机结果（随 v11 验证）**：成功捕获全时段真实功耗（W）、电池/芯片温度与 Top-8 进程；暴露一个小观测缺口——`ps -Ao pcpu,name` 对所有 iOS 子进程仅显示 `libikernel.so`，需改用 `/proc/<pid>/comm` 才能看清具体是哪几个 iOS 进程在刚启动前 2 分钟满载。

### 阶段 E：硬核探针定位 63°C 发热真凶并打通 Mali-G2 `mt=14` 零拷贝主机导入（v11 — 已真机验证成功！）
- **Commit / CI**：探针 `363e770`、`07ba136`、`22fad96`；修复 `48a3d85`（Run `51694008177`）
- **证据（真机硬件实测）**：
  - `v10/gpu-host.log` 显示 `rt-imports-refused = 1,173`（100% 拒收），迫使所有 Metal no-copy buffer 退化为影子拷贝：`194.31 GB` CPU `memcmp`（空烧 86.7 秒 CPU）+ 29.1 秒 CPU 合并 + `1.01 GiB` 重复影子内存。
  - 在小米 18 Fold 实机运行 `probe_mali_g2.py` 与 `probe_mali_bind.py` 证实 `mt=14 (HOST_CACHED)` 可完整通过 `vkAllocateMemory + vkCreateBuffer(0x201ff) + vkBindBufferMemory + BDA + vkMapMemory + vkFlushMappedMemoryRanges + GPU vkCmdCopyBuffer`。
  - `v9/v10` `fwprep-camera.log` 报错 `Front Camera has no D27 session presets`。
- **修改内容**：
  - `metal2vulkan-runtime/src/import.rs`：在 `host_type_for` 中为 Mali-G2 增加同堆 `HOST_CACHED`（`mt=14`）零拷贝回退路径。
  - `tools/fwprep/camera.go`：允许 `Front Camera` 继承后摄预设。
- **真机测试结果（v11 裸机 ~4.5 分钟 vs v9 裸机 / v10 带背夹，全部假设 100% 验证通过）**：
  1. **零拷贝导入成功率**：`0 / 1,173`（0%）→ **`252 / 252`（100% 成功，`rt-imports-refused = 0`）**；
  2. **CPU 影子比对风暴**：`194.31 GB`（v10）/ `66.85 GB`（v9）→ **`0 B`（彻底消除）**；
  3. **重复影子内存峰值**：`1,014 MiB`（v10）/ `315 MiB`（v9）→ **`0 MiB`（彻底消除，Jetsam 从 `64` 降至 `0`）**；
  4. **其他拷贝大幅联动下降**：`rt-over-copy-bytes-pitch` 从 `79.93 GB` 降至 **`6.39 MB`**（降 12,500×）；`rt-surface-plane-copy-bytes` 从 `64.95 GB` 降至 **`1.15 GB`**（降 56.7×）；
  5. **帧率与长尾卡顿暴涨**：活跃窗口 `p90_frame_ms` 从 `40.1–51.2 ms` 暴降至 **`6.30 ms`**（提速 **6.4×–8.1×**），活跃中位 FPS 从 `26.2–27.6 fps` 跃升至 **`40.2 fps`**；
  6. **功耗与温控（首次真实测得瓦数）**：
     - 刚进入前 2 分钟（`18:27:23–18:28:43`）：出现 **`8.5–11.5W` / `cpu8=81–82°C`** 高峰（主因：4 个 `libikernel.so` iOS 子进程合计占 `230–260% CPU` + 覆盖装包后首启编译 `3,584` 个着色器/`3,967` 条管线耗时 `61 CPU-s`）；
     - 正常活跃交互期（`18:29:11–18:30:08`）：功耗稳定在 **`3.1–6.6W`**，`cpu8=56–61°C`，`gpu=55–61°C`；
     - **桌面静置期（`18:30:34–18:31:00`）**：功耗顺利回落至 **`1.4–2.0W (363–493mA)`**，`cpu8=47°C`，`gpu=47°C`（裸机首次实现明显主动降温！）；
  7. **相机配置**：`fwprep-camera.log` 变为 **0 字节（零报错）**；实机画面与拍照体验待用户补充文字反馈。

---

## 6. 下一阶段候选瓶颈队列（严格单变量推进，基于 v11 实测数据排序）

1. **P0（首要发热源 — 前 2 分钟 `10.5–11.5W / cpu8=82°C`）**：
   - `v11` 功耗日志证明，启动前 2 分钟有 4 个 `libikernel.so`（iOS 子进程）持续占满 `102% + 61% + 56% + 35% CPU`，把 `cpu8` 烧到 `82°C`、把电池从 `38.1°C` 推到 `43°C`。
   - **第一步（零功能改动、纯观测升级）**：把 `idroid-boostd` 升级到 `v1.2`，将 `TOP` 采样从 `ps name` 改为读取 `/proc/<pid>/comm`，立即定位这 4 个持续吃满核心的 iOS 后台进程真名（如 `corespotlightd` / `photoanalysisd` / `mediaanalysisd` / `duetexpertd` 等），同时复测二次冷启动（跳过覆盖装包后的首次着色器编译高峰）时的真实功耗。
2. **P1（活跃滑动期最大 GPU 带宽开销 — `libgpuhost.so 48–75%` / `5.1–6.6W`）**：
   - `v11/gpu-host.log` 暴露出新的头号 GPU 拷贝源：**`rt-over-copies-image-memory = 227,037`（`19.05 GB` / 4.5 分钟）** + **`rt-shared-flushed-bytes = 101.65 GB`（`3.07 s`）**。
   - 根因：导入的 host 缓冲区在 `mt=14 (0x4000)`，而 Mali-G2 线性纹理报 `0x1040 (mt=6, mt=12)`，交集为空，导致所有基于导入缓冲区的纹理都被 `OverCause::ImageMemory` 拦下并退化为 GPU 拷贝。
   - **前置验证**：修改前必须先写一个小探针，在真机实测 Mali-G2 上 `VkImage(LINEAR)` 是否能通过 `VK_EXT_external_memory_host` / `DRM_FORMAT_MOD_LINEAR` 绑定到 `mt=14` 或 `mt=12`（零猜测、先测硬件）。
3. **P2（相机与墙纸实机体验确认）**：
   - `fwprep-camera.log` 已 0 报错，待用户反馈 v11 中相机预览/拍照、以及照片/纯色墙纸保存的实际表现。
4. **P3（架构限制项 — 暂不盲目折腾）**：
   - iOS 27 / iPhone Duo 内置动态默认墙纸仍受限于上游 `metal2vulkan` 暂未支持 `ArgumentBufferTextures (StaticAndHeap)` 与 `ProgramScopeResource`；未经用户明确确认不改动翻译器核心架构。
