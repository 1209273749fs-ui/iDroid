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

### 2.1 排查步骤：怎么怀疑、怎么测

用户要求（2026-12-27）：不只记结论，还要记**为什么这样怀疑、为什么用这个测试**。

1. **先把现象说准**：用户原话、操作步骤、版本、是哪一次开机的日志。日志包里 `ikernel.log` 是本次开机，`ikernel.previous.log` 是上一次，常常是旧版本。
2. **画出整条路，从中间切**：把功能拆成“谁发出 → 谁转交 → 谁执行”，先看哪一段有记录、哪一段没有，再决定查哪里。
3. **列出至少两个可能原因**，写明每个原因成立时日志会是什么样。两个原因预测相同的测试没有用，换一个能分开它们的。
4. **选最省事又能分开原因的测试**：先看已有日志，再对真固件静态分析或模拟执行，再加只读记录，最后才改行为。用户装一次包很费时，一次装包要尽量多带回证据。
5. **动手前写好判读表**：看到什么算对，看到什么算错，出问题怎么退回。
6. **性能一次只改一处**。只读记录可以一起带上，但要限制行数，免得记录本身拖慢系统。
7. **没有记录不等于没有发生**：先查这条日志有没有过滤、有没有上限。
8. **猜错也要写**：写清错在哪一步，并更新 `FAILED_ATTEMPTS.md`，删掉或标注旧结论。

每条排查按这个格式记：**现象 → 怀疑及理由 → 其他可能 → 测试及选它的理由 → 结果 → 结论（已证实 / 推断 / 未知）→ 下一步**。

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

> **当前稳定基线 Commit**：`56a3765`（已真机验证，Run `51783204100`：`Keep::Direct` 将 `rt-restoring-makes` `1,004` → **`0`**、`2.53 s` 同步卡死 → **`0 ns`**、导入贴图拷贝 `2,008` (`362.8 MiB`) → **`0`（真正 100% 零拷贝）**；`fps p10` 提升 **+19.3%** 至 `22.9 fps`；裸机静置 `1.5–1.7W / 42–44°C`）
> **上一稳定基线 Commit**：`b91c457`（Run `51776385749`）

| 批次 | Commit / CI Run | 测试条件 | `cmd_buf_fail` / `rt-refused-gap` | `median / p90` 帧时间 (活跃窗口) / 中位 FPS | `rt-imports-refused` | CPU 影子比对字节 (`compared-bytes`) | 影子峰值内存 (`live+base`) | `over-copy-pitch` / `surface-plane-copy` / `over-copy-image-memory` | 功耗与温度 / Jetsam | 验证状态 |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **v8** | `16338de` / `51591185312` | 裸机，~5 分钟，无 Boost | `5,549` / `13,911` | `12.55 / 25.40 ms` (`24.8 fps`) | `136 / 136` (100%) | `15.67 GB` | `40.9 MiB` | `8.88 MB` / `0` / — | 严重发热，左半屏 27% 闪烁，Jetsam 30 | 已真机验证 |
| **v9** | `b5eddc3` / `51608223803` | 裸机，~6 分钟，Boost v1.0 | **`0` / `0`** | `3.45 / 40.10 ms` (`27.6 fps`) | `373 / 373` (100%) | `66.85 GB` | `315.0 MiB` | `16.27 GB` / `13.35 GB` / — | 退出仍 `cpu8: 62°C, gpu: 63°C`（烫手） | 已真机验证 |
| **v10** | `b5eddc3` / `51608223803` | **带散热背夹**，~9 分钟，Boost v1.0 | **`0` / `0`** | `2.60 / 51.20 ms` (`26.2 fps`) | `1,173 / 1,172+` (100%) | **`194.31 GB`** | **`1,014.1 MiB`** | **`79.93 GB`** / **`64.95 GB`** / — | 带背夹仍 `48–49°C`；可用内存跌至 `719 MiB`，Jetsam `64` | 已真机验证 |
| **v11** | `48a3d85` / `51694008177` | **裸机**，~4.5 分钟（首启），Boost v1.1 | **`0` / `0`** | **`2.50 / 6.30 ms` (`40.2 fps`)** | **`0 / 252` (0%!!)** | **`0 B` (清零!!)** | **`0 MiB` (清零!!)** | **`6.39 MB`** / **`1.15 GB`** / **`19.05 GB`** | 启动峰 `8.5–11.5W / cpu8=82°C`；交互 `3.1–6.6W`；**静置 `1.4–2.0W / 47°C`**；**Jetsam `0`** | **已真机验证** |
| **v11b** | `48a3d85` / `51694008177` | **裸机**，~2.5 分钟（二次冷启），Boost v1.2 | **`0` / `0`** | **`2.30 / 10.00 ms` (`24.5 fps`)** | **`0 / 100` (0%!!)** | **`0 B`** | **`0 MiB`** | `10.3 MB` / `0` / `4.56 GB` | 着色器编译从 `61s` 降至 `3.2s`；`libgpuhost.so` 降至 `6–27%`；但 **`iOS:trustd (84–102%)` / `mobileassetd (99%)` / `Books (102%)` / `SpringBoard (133%)` 飙至 `9.9–12.7W / cpu8=80°C`**；静置 `2.5W / 45°C` | **已真机验证** |
| **v12** | `8e36266` / `51769537102` | **裸机**，~5 分钟（热缓存），Boost v1.2 | **`0` / `0`** | `2.90 / 5.20 ms` (`33.7 fps`, max `34.1 ms`) | **`0 / 329` (0%!!)** | **`0 B`** | **`0 MiB`** | `33.4 MB` / `1.02 GB` / `9.24 GB` | `iOS:trustd` 彻底消失（<2%）；常规 `2.5–4.5W`（均值 `4.44W`）；退出 `42–43°C`；重滑 `7.1–7.6W`；Jetsam `0` | **已真机验证** |
| **v13** | `b91c457` / `51776385749` | **裸机**，~4.5 分钟（装包首启重编缓存），Boost v1.2 | **`0` / `0`** | **`2.60 / 5.00 ms`**（热态中位 **`45.5 fps`**, `p90=57.0`, `p10=21.2`） | **`0 / 148` (0%!!)** | **`0 B`** | **`0 MiB`** | **`0 B`** / **`0 B`** / **`538.7 MiB`**（导入拷贝暴降 200×） | 首启前 90s 重建峰 `7.0–10.9W`；完成后静置 **`1.3–1.8W / 43–44°C`**；`kswapd0` 占 `43–53%`；Jetsam `0` | **已真机验证** |
| **v13b** | `b91c457` / `51776385749` | **裸机**，~4.5 分钟（二次冷启热缓存），Boost v1.2 | **`0` / `0`** | **`2.60 / 3.90 ms`**（**`44.6 fps`**, `p90=58.0`, `max=61.4`, `longest p90=46.8 ms`） | **`0 / 119` (0%!!)** | **`0 B`** | **`0 MiB`** | **`0 B`** / **`0 B`** / **`531.1 MiB`**（`151,551` 次绘制仅 `2,008` 次 restore = **98.7% 零拷贝**） | **历史突破：裸机日常 `1.4–2.1W`、`cpu8=39–44°C / gpu=39–44°C`**（设置滑动仅 `1.6W / 50°C`），电池 `32.3–36.9°C` 且运行中回落至 `35.0°C`；**`kswapd0` 0%**；Jetsam `0` | **已真机验证** |
| **v14** | `56a3765` / `51783204100` | **裸机**，~5 分钟（含 PosterBoard/Weather 重载），Boost v1.2 | **`0` / `0`** | `3.00 / 7.10 ms`（`p10=22.9` **+19.3%**, `p50=39.7`, `p90=56.9`, `longest p50=12.4 ms`） | **`0 / 132` (0%!!)** | **`0 B`** | **`0 MiB`** | `30.0 MB` / **`0 B`** / **`387.6 MiB`**（**`rt-restoring-makes=0`**, **`0 ns` 阻塞**, **导入拷贝 `0 B` = 100.0% 零拷贝**） | 重载期（PosterBoard+`22.7 GiB` 影子拷贝+`kswapd0 50%`）`6.7–10.2W`；稳定静置 **`1.5–1.7W / cpu8=42–44°C`**, 电池 `41.5°C -> 37.8°C`；Jetsam `0` | **已真机验证** |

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

### 阶段 D：Root 侧内存腾空与实时热功耗监控守护（`idroid-boostd v1.1 → v1.2`）
- **Commit**：`104bdf1` → `58c166a` → `60fb8bb` → `6bab96a`（已在手机端实装运行 v1.2）
- **修改内容**：v1.1 移除 `drop_caches` 与 `uclamp.min=15` 并加入实时瓦数/温度剖析；v1.2 解析 `/proc/<pid>/comm` 直接输出精确的 `iOS:<进程名>`。
- **真机结果（随 v11b 验证）**：成功定位 `iOS:trustd (84–102%)`、`iOS:mobileassetd (99%)`、`iOS:Books (102%)`、`iOS:SpringBoard (133%)` 为 12.7W 高温元凶。

### 阶段 E：硬核探针定位并打通 Mali-G2 `mt=14` 零拷贝主机导入（v11 / v11b — 已真机验证成功！）
- **Commit / CI**：探针 `363e770`、`07ba136`、`22fad96`；修复 `48a3d85`（Run `51694008177`）
- **真机测试结果**：`rt-imports-refused` 从 `1,173` 归 **`0`**，CPU 影子比对从 `194.31 GB` 归 **`0 B`**，重复影子内存从 `1,014 MiB` 归 **`0 MiB`**，`p90` 从 `51.20 ms` 降至 **`6.30 ms`**，Jetsam 归 `0`，`fwprep-camera.log` 归 `0` 报错。

### 阶段 F：单点消除 `libcorecrypto.dylib` `FEAT_PAuth_LR` / `FEAT_CPA` `SIGILL` 风暴（v12 — 已真机验证大捷！）
- **Commit / CI**：`8e36266`（Run `51769537102`，严格单变量修改，仅改 `kernel/isa_compat.cpp`）
- **真机测试结果**：`iOS:trustd` 与 `mobileassetd` 彻底从 Top-8 消失（`<2%`），常规功耗从 `9.9–12.7W` 暴降至 **`2.5–4.5W`**（均值 `4.44W`），裸机退出温度仅 **`42–43°C`**，电池 `30.9–37.7°C`，活跃 `p90=5.20 ms`。

### 阶段 G：Mali-G2 `mt=12` 零拷贝缓冲区+线性纹理直连 & V68 冗余 H16 相机进程裁剪（v13 / v13b — GPU 200× 与 39–44°C 温控大胜！）
- **Commit / CI**：探针 `82e0d56`、`70f471f`；修复 `b91c457`（Run `51776385749`）
- **真机结果（v13 / v13b）**：
  - 导入纹理拷贝暴降 **200×**；`v13b` 二次冷启裸机日常降至 **`1.4–2.1W`、`cpu8=39–44°C / gpu=39–44°C`**，活跃中位 **`44.6 fps`**（`p90=58.0`, `max=61.4`），全程 `kswapd0=0%`。

### 阶段 H：消除 Mali-G2 线性主机贴图 `Keep::Restore` 同步卡死（v14 — 已真机验证全部命中预期！）
- **Commit / CI**：探针 `8511125`；修复 `56a3765`（Run `51783204100`）
- **真机结果（v14 vs v13b）**：
  1. **全部预测指标精确归零**：`rt-restoring-makes` `1,004` → **`0`**，`rt-restoring-make-wait-ns` `2.53 s`（`1,970` 阻塞提交）→ **`0 ns`**，`rt-over-copies-imported` `2,008`（`362.8 MiB`）→ **`0`（`196,648` 次绘制 100.0% 零拷贝导入贴图）**；总 `rt-over-copies` 从 `3,130` 降至 **`880`**（-72%）；
  2. **管线编译与最低帧率改善**：`rt-pipeline-cache-misses` `54` → **`2`**（`1.03 s`），`fps p10` 从 `19.2` 升至 **`22.9 fps`（+19.3%）**，`longest_ms p50` `12.6` → `12.4 ms`；静置仍稳在 **`1.5–1.7W / cpu8=42–44°C`**，电池在运行中从 `41.5°C` 降至 `37.8°C`；
  3. **暴露出最后一块大骨头（`4.07 s / 27.48 GB` CPU `memcpy` + 双平面 `b3a8`）**：
     - `v14/ikernel.log` 实锤：iPhone Duo 尽管写入了 `CAEnableDeepFramebuffer=false` / `CADeviceUseCIF10=false`，**仍然全程以双平面 10-bit `b3a8` (`RGB10A8_2P_XR10`, `550`) 合成（`5,747 / 5,747` 帧）**！
     - 双平面 `b3a8` 导致 `rt-shape-in-place-refused-two-plane = 299`，迫使 `gpu-host` 做了 **`18.40 GB` (`3.01 s` CPU) `rt-fills-cache-view` + `9.08 GB` (`1.06 s` CPU) `rt-downloads-cache-view` = `27.48 GB` (`4.07 s` 纯 CPU 拷贝)**，且 PosterBoard 期间影子拷贝达 `22.74 GiB`；
     - `ikernel.log` 证实所有用户态进程零 10k/100k `PAuth_LR/CPA` 误报（仅 `cc_fips_test` 与 `launchd`）。

### 阶段 I：打通 iPhone Duo（V68）前后置相机——绕过共享缓存内置 `ISP.mediacapture`（v15 — 真机根因已实锤，APK **尚未验证**）
- **真机实锤证据**（`probe_v68_exact.py` `e0dfdb0` + `find_v68_patches.py` `0084173`）：
  - `dyld_shared_cache_arm64e_x1` 映像表实测包含 **`img[1962] addr=0x250a9e000 /System/Library/MediaCapture/ISP.mediacapture`**（与 `img[1961] H16ISP.mediacapture`），导致 `cameracaptured` 在匹配 `AppleCamera` 后 `dlopen("/System/Library/MediaCapture/ISP.mediacapture")` 直接命中苹果共享缓存里的假壳，完全无视硬盘上的安卓 Camera2 桥接驱动；
  - `CMCapture` 位于子缓存 `dyld_shared_cache_arm64e_x1.13`，其 `AppleCamera` 路径字符串精确位于 `0x1B0C7E8C0`（`b"e/ISP.me"` = `[0x53492F65, 0x656D2E50]`）。
- **修改内容**：
  - `tools/fwprep/cache.go`：在 `duoCodePatches` 中将 `0x1B0C7E8C0` 原地改写为 `b"e/iDr.me"`（`[0x44692F65, 0x656D2E72]`，指向不在共享缓存中的 `/System/Library/MediaCapture/iDr.mediacapture`），保留原有导出符号 `ISPCaptureDeviceCreate`，并升级 `duoCachePatchVersion = "duo-2\n"` 以在下次启动时自动原地增量修补；
  - `tools/fwprep/camera.go`：在准备 V68 固件时同步把 Camera2 驱动写入 `/System/Library/MediaCapture/iDr.mediacapture`（同时保留 `ISP.mediacapture`）。
- **预期客观指标**：下次启动打开相机时，`ikernel.log` 首次出现 `camera-provider create 0`，Android 弹出/启用相机通道，前后置取景器不再黑屏且可拍照。
- **验证状态（真机实测，`idroid-logs-20261226-004433`）**：**部分打通（核心加载突破，画面仍黑屏）**
  - **重大突破**：与 `v1`–`v14` 中 `ikernel.log` 零 `cameracaptured` 行为不同，`v15` 打开相机瞬间 `ikernel.log` 首次触发 `cameracaptured` 分配 `2670x1878` 预览 IOSurface（证明 `duo-2` 补丁 + `iDr.mediacapture` 首次成功绕过 shared cache 并被 `cameracaptured` 加载）；
  - **新发现的阻塞点**：`ikernel.log` 连续 4 次打印 `cameracaptured: IOSurface create refused (compressed format, retried linear): 2670x1878 fmt 0x26386630 '&8f0' planes 2 ...: 0xe00002c7`，同时预览仍黑屏、按快门无反应；只读诊断脚本（`probe_v68_cam_wall.py` / `probe_v68_macho.py`）确认 Android `CAMERA` 权限已授予、`duo-2` 与 `iDr.mediacapture` 与 3 颗镜头配置全部就位，并定位到 V68 `PhotosFormats` 中 `PFFigEncodeCVPixelBufferToData`（`0x1B39E6C9C`）与 `PFFigEncodeCVPixelBufferToURL`（`0x1B39E6ABC`）的 `'hvc1'` 编码指令。

### 5.6 `v16`（`尚未验证` — V68 相机 `'&8f0'→'420f'` 线性归一 + 通道日志 + 墙纸图层栈 JPEG 补丁）
- **改动**：
  - `kernel/iosurface.cpp`（`compress_normalize`）：新增 `0x26386630`（`'&8f0'`，Apple 无损压缩 420f）→ 线性双平面 `0x34323066`（`'420f'`，NV12 全范围）归一化，剥离压缩块几何并交由 `layout_at()` 推导真实线性步长与偏移，避免 `cameracaptured` 分配 `2670×1878` 预览画布被 `0xe00002c7` 拦截；同步在 `tests/host/iosurfacetest.cpp` 增加 `&8f0` 单元测试；
  - `kernel/bsd.cpp`（`open_camera`）：增加一行 `ikernel: camera open stream=...` 日志，确保无论成功还是受阻都能直接在 `ikernel.log` 确认 `iDr.mediacapture` 是否连上安卓 `CameraLink`；
  - `tools/fwprep/cache.go`（`duoCodePatches` / `duoCachePatchVersion = "duo-3\n"`）：移植 D27 的 `PhotosFormats` 墙纸图层栈补丁到 V68 实测地址 `0x1B39E6C9C`（`_PFFigEncodeCVPixelBufferToData`）与 `0x1B39E6ABC`（`_PFFigEncodeCVPixelBufferToURL`），将 `add x8, x8, #0xb40`（`0x912D0108`，`'hvc1'`）改为 `add x8, x8, #0xae0`（`0x912B8108`，`'jpeg'`）。
- **验证状态（真机实测，`idroid-logs-20261226-015811`）**：**重大里程碑验证通过（前置相机已出画面并可真实拍照存相册！）**
  - **相机实测结果**：
    1. `ikernel.log` 中 `&8f0` 拒绝完全消失，首次成功出现 4 次 `ikernel: camera open stream=7 fd=13/14/15`；
    2. **前置相机（`stream=7`）首次真实出图、可按快门拍照并正常存入 iOS 相册**；内屏展开时仅右半屏显示是 iPhone Duo 原生双屏相机 UI（截图确认“Duo 双屏预览 / 关闭外屏”菜单）；
    3. **待修 1（后置相机未拉起）**：切换到后置相机（`.5 / 1x / 2`）时 `ikernel.log` 中从未出现 `stream=5`/`stream=6`，说明 V68 `Back Camera` 独有的 H18/双摄属性导致 `CMCapture` 在 `start_stream` 之前中止；
    4. **待修 2（前置画面方向偏移）**：外屏竖持头顶朝下（差 180°）、内屏展开头顶朝左（差 90°，正好对应 `PanelView` 对内屏横置缓冲区顺时针旋转 90° 的补偿）；
  - **墙纸实测结果**：墙纸锁屏预览（沙漠沙丘 + 液态玻璃）已正常显示，但点击保存仍提示“无法保存墙纸”，因为仅移植了 `PFFigEncodeCVPixelBuffer*`（`'hvc1'→'jpeg'`），尚未移植 `PRSCodableImage` / `PFParallaxAssetResource` 的 `UTTypeHEIC→UTTypePNG` 补丁；
  - **流畅度验证**：外屏（`1398×2034`，像素仅为内屏 `2007×2853` 的一半）实测达 **`54–60 fps`（中位帧耗时 `3.0–3.6 ms`）**，从物理上再次印证内屏更卡的核心原因正是 `2×` 像素量与 `b3a8` 双平面带宽。

### 5.7 `v17`（`尚未验证` — 打通 V68 后置相机 + 修复小米 18 Fold 内外屏前后摄方向）
- **实测依据**：
  - `probe_v68_v17.py` 查明小米 18 Fold 全部后摄 `SENSOR_ORIENTATION = 90`、全部前摄 `SENSOR_ORIENTATION = 270`；
  - `V68/AVCaptureSession.plist` 中工作正常的 `Front Camera` 仅有 9 个键，而未能拉起 `stream=5` 的 `Back Camera` 带有 32 个苹果 H18 ISP 专属硬件键（`quadraQSubProcessingSupported`、`ispMBNRSupported`、`sphereModeStillActivePreviewSupported`、`autoFocusPositionSensorMode`、`stillImage*AutofocusTimeout` 等）且与 `Back Ultra Wide Camera` 组合触发双摄 MultiCam。
- **改动**：
  - `app/src/dev/idroid/panel/GuestFiles.java`：`Device.DUO` 调用 `CameraLink.capabilities(c, true)` 暂不暴露超广角，使 V68 直接打开单颗 `Back Camera`（`stream=5`）而非双摄虚拟设备；
  - `tools/fwprep/camera.go`：新增 `configureCameraProfileForBoard(..., duo)`，对 V68 `Back Camera` 剥离 19 个 H18 ISP 专属硬件键并设为与 `Front Camera` 一致的 `hasAutoFocus=false`（安卓 Camera2 硬件本身仍保持自动对焦）；
  - `app/src/dev/idroid/panel/CameraLink.java`：新增 `isDuoInnerDisplay()`（按物理短边 `>= 1500` 区分小米 18 Fold 内外屏），对 `Device.DUO` 按实测精确角度补偿：外屏前摄 `+180°`（`0°`）、外屏后摄 `0°`、内屏前摄 `+90°`（补偿 `PanelView` 顺时针 `90°` + 前摄水平镜像）、内屏后摄 `+270°`（补偿 `PanelView` 顺时针 `90°`），并在 `90°/270°` 时走 `CameraYuv` 全幅软旋转避免硬件裁剪。
- **验证状态（真机实测，`idroid-logs-20261226-072943`）**：**重大里程碑验证通过（后置相机首次出图并拍照存相册，外屏前置完全摆正！）**
  - **已确认打通**：`ikernel.log` 首次出现 `camera open stream=5 fd=13/14`（后置）与 `stream=7 fd=13`（前置），**前后置均已可实时取景、拍照并保存进相册**；折叠外屏前置（`degrees=0°`）画面方向 100% 正常；
  - **暴露并定位的剩余 2 个问题**：
    1. **内屏前后摄均上下颠倒 180°**：因 `PanelView` 对内屏横置缓冲做的是 `q=3`（逆时针 90°），导致 `v17` 内屏前置（`90°`）与内屏后置（`270°`）恰好差 `180°`（外屏后置则是因折叠时 iOS 未重连 `stream=5` 沿用了内屏后置的 `270°`）；
    2. **折叠再展开回内屏时卡死**：`v17/gpu-host.log` 第 672 行抓到确切日志 `command buffer ... was lost in flight on Mali-G2-Ultra-NX MC16 (rt-device-lost-in-flight)`（`VK_ERROR_DEVICE_LOST`），伴随折叠切换时 `display=1 on=0/1` 抖动 7 次与 `sentPreview` 跨折叠维度不匹配风险；
  - **说明（内屏右上角“Duo 双屏预览 / 看看镜头”）**：`ikernel.log` 证实点击后 iOS 已发出 `RequestPowerChange display=0 on=1` 试图同时点亮外屏，但安卓普通 App 窗口无法在展开态下同时驱动背面外屏硬件。

### 5.8 `v18`（`尚未验证` — 修正小米 18 Fold 全 4 态相机方向 + 防止跨折叠维度错位）
- **改动**：
  - `app/src/dev/idroid/panel/CameraLink.java`：
    - 基于 `v17` 四组实拍截图，将内屏方向精确翻转 180°：**外屏前置 `0°`（已验证正）、外屏后置 `0°`、内屏前置 `270°`、内屏后置 `90°`**；
    - 在 `Client` 上记录 `sentDuoInner`，防止同一相机连接在折叠/展开恢复时因宽高互换与 `provider.m` 初始尺寸头错位。
- **验证状态（真机实测，`idroid-logs-20261226-074902`）**：**里程碑验证通过（内外屏前后摄全 4 态方向全部摆正，拍照与录像成片均可正常播放，无 GPU 掉线！）**
  - **已确认打通**：
    1. 内屏前置/后置、外屏前置/后置 4 态全部摆正并能拍照，录像（`stream=8`）已能录制动态视频并存入相册正常播放；
    2. 全程无 `VK_ERROR_DEVICE_LOST` 掉线，折叠/展开不再卡死；
  - **新定位的 2 个精准卡点**：
    1. **录像模式取景器静止（成片正常）**：`v18/ikernel.log` 抓到实锤——切换到录像模式瞬间，`cameracaptured` 连续 4 次申请无损压缩视频范围格式 **`0x26387630`（`'&8v0'`）**（`2670x1878 planes 2`）被 `iosurface.cpp` 以 `0xe00002c7` 拒掉（而拍照模式申请的 `'&8f0'` 已在 `v16` 放行，编码器 `stream=8` 用的是线性 `420v`）；
    2. **折叠时闪一下横屏**：`PanelView.java:840-844` 在刚折叠到竖屏外屏、iOS 尚未切到 `1398×2034` 的 ~150 ms 窗口内，`duoInner` 仍为真且把横置内屏缓冲设成 `q=0`、并向 iOS 汇报 `iosQ=1`（横屏），无视了屏幕旋转锁定；
  - **发热数据确认**：`v18/gpu-host.log` 在 6 分钟连续相机+录像测试中产生 `rt-fills-cache-view = 47.4 GiB (11.64 s CPU)` + `rt-downloads-cache-view = 6.6 GiB (1.87 s CPU)` = **`54.0 GiB` CPU `memcpy`** 与 `127.2 GiB` cache flush，核心热源仍是双平面 `b3a8` 叠加相机 30fps 双端管线。

### 5.9 `v19`（`尚未验证` — 解冻录像取景器 `'&8v0'→'420v'` + 修复折叠瞬闪横屏）
- **改动**：
  - `kernel/iosurface.cpp`（`compress_normalize`）：新增 `0x26387630`（`'&8v0'`）→ 线性双平面 `0x34323076`（`'420v'`）归一化（与 `'&8f0'→'420f'` 并列），并同步更新 `tests/host/iosurfacetest.cpp`；
  - `app/src/dev/idroid/panel/PanelView.java`（`layoutScreen`）：折叠到外屏过渡窗口（`min(w,h) < 1500`）或开启旋转锁定时保持 `q=3, iosQ=0`，消除折叠瞬间闪一下横屏的问题。
- **验证状态（真机实测，`idroid-logs-20261226-082120`）**：**验证通过！**
  - **录像取景器**：内外屏录像模式预览全部恢复实时动态画面，`ikernel.log` 中 `&8f0`/`&8v0` 拒绝全部归零；
  - **折叠瞬闪横屏**：桌面折叠切外屏已彻底消除瞬闪横屏（相机中折叠因保持正立宽画布放入窄外屏，会有 ~150 ms 居中缩放过渡）；
  - **待推进的高价值主线（`v20+`）**：`v19/gpu-host.log` 在带背夹连续相机+录像测试中产生 **`53.7 GiB` `rt-fills-cache-view` + `9.55 GiB` `rt-downloads-cache-view` = `63.3 GiB`（`13.78 s` CPU 拷贝）与 `143.3 GiB` cache flush**，全部指向双平面 `b3a8`；已建立跨 AI 交接档案 [`HANDOFF.md`](./HANDOFF.md) 与版本号打包命名 [`XRING_VERSION`](./XRING_VERSION)。

### 5.10 `v20`（`尚未验证` — 单变量性能攻关：切换 V68 帧缓冲从双平面 `b3a8` 到单平面 8-bit `BGRA` + 同步移植 `QuartzCore` P3 色域位）
- **实测依据**（`probe_v68_b3a8_wall.py` `9ddd43d`）：
  - `registry.bin` 实测 `arm-io/soc-generation = "H19\0"`；
  - V68 `QuartzCore`（subcache `.01`）精确命中 `0x184363F0C`（`ldr w9, [x8, #688]; str w9, [x20, #8856]; ldr w9, [x8, #692]; str w9, [x20, #8860]`），寄存器与偏移量与 D27 `0x1843DA054` 逐位完全一致。
- **性能假设与预期客观指标**：
  - 将 V68 `arm-io/soc-generation` 设为 `"H10\0"`（与 `macos.go:87` 同机制）并同步修补 `QuartzCore` `0x184363F0C` 保留 P3 色域位后，`backboardd` `SwapEnd` 将从双平面 `0x62336138`（`b3a8`）切换为单平面 `0x42475241`（`BGRA`）；
  - 预期 `rt-shape-in-place-refused-two-plane` 归 `0`，`rt-fills-cache-view`（`v19` `53.7 GiB`）与 `rt-downloads-cache-view`（`9.55 GiB`）断崖式下降，大幅降低内屏活跃期 CPU 拷贝功耗、发热与帧时间波动，同时所有 P3 图集应用正常打开。
- **改动**：
  - `tools/fwprep/cache.go`：在 `duoCodePatches` 中新增 `0x184363F0C`（P3 色域 bit 3 补丁），升级 `duoCachePatchVersion = "duo-4\n"`；
  - `tools/fwprep/registry.go`：新增 `duoAdded()` 写入 `arm-io/soc-generation = "H10\0"`，升级 `duoRegistryVersion = "duo-6\n"`（下次启动自动重建 `registry.bin` 并清除 `MobileGestalt` 缓存）；
  - `.github/workflows/apk.yml` + `XRING_VERSION`：产物按版本号命名为 `iDroid-v20-<sha>.zip`。
- **验证状态**：**`尚未验证`**（待 CI 打包与真机实测 `SwapEnd fmt`、`rt-fills-cache-view`、瓦数与温度）。

### 5.11 `v36`（`尚未验证`：手记闪退根因修补 + iOS 小组件恢复源码编译）
- **手记假设**：Duo 应用从共享内存读显示信息，缺 P3 标志，取不到只有 P3 版的图片，`UIImage.init(resource:)` 主动中止。预期 v36 手记能打开，`UIKitCore 0x1862400d8` 断点归零。
- **改动**：`tools/fwprep/cache.go` 增 `0x1844FEC48`（`build_display_info_data` 保留 P3 位）和 `0x1A7C6C770`（启动快照用标准色域），版本升到 `duo-7`，手机会原地改写缓存，无需重下固件。`kernel/signals.cpp` 的手记诊断改查新位置。
- **小组件假设**：此前安装包一直用 v0.12.0 旧件，后来的相机变焦、分享、剪贴板等源码从未进包。预期 v36 包内出现这些文件。
- **改动**：`.github/workflows/apk.yml` 的 `ios` 作业恢复源码编译，并检查成品是否缺件。Metal bundle 不变，避免混入图形变量。
- **已做检查**：fwprep 全包测试通过；真实缓存应用补丁后四处指令回读一致，重复运行无误；`signals.cpp` 交叉语法检查通过。
- **编译机器**：ARM 苹果机器分不到，改用 `macos-26-intel` + Xcode 26.6。小组件源码编译、CarPlay 编码器和相机变焦单测在 [51980785602](https://github.com/1209273749fs-ui/iDroid/actions/runs/51980785602) 通过。
- **构建**：[51981079902](https://github.com/1209273749fs-ui/iDroid/actions/runs/51981079902) 成功，APK 内容与签名核对通过。
- **未做**：真机测试。帧率与功耗影响未知。
- **真机结果（2026-12-27）**：手记可以打开，假设成立。卡顿与发热仍在，数据见 HANDOFF 第 4 节。

### 5.12 `v37`（真机已测：`launchd` 加密库非法指令陷阱）
- **实测依据**：v36 日志 `launchd` 命中 ≥10 万次 `PAuth_LR/CPA` 陷阱，最热时段占 180–190% CPU。v12 的修补排除了 `launchd`，因为它的代码页会被所有子程序继承，而 `cc_fips_test` 要校验加密库原文。
- **改动**：`launchd` 陷阱满 2048 次后原地改写自己的副本；只改内容与文件一致的页并登记，子程序 exec 时重新映射原始页（`kernel/kept_pages.h`）。加密库的 CSSC 跳板仍不给 `launchd` 用，因为它不能跨 exec。
- **可验证指标**：`launchd` 不再出现 `hit 100000`；同类操作的 `iOS:launchd` 占用与瓦数下降；子程序启动和开机自检正常。
- **检查**：`keptpagestest` 在 ARM64 模拟器通过，`isa_compat.cpp`、`loader.cpp` 语法检查通过。`rcpc2test` 在改动前就因本分支缺少桩函数而链接失败，未处理。
- **真机结果**：`launchd` 陷阱告警消失，体感发热下降，耗电差不多，帧率未改善。

### 5.13 `v38`（真机已测有效：Duo 帧率被减半）
- **现象**：告诉 iOS 120 Hz 时最高 61 帧，60 Hz 时最高 30.7 帧，而单帧交换到显示中位仅 4–6 ms。
- **根因**：Duo 按半个刷新周期算一拍，每帧至少 2 拍、常规 4 拍；`--refresh` 却把刷新率直接当成拍数。
- **改动**：`heartbeat_rate()` 对 `iPhone19,4` 返回 2 倍，其余机型不变。屏幕、触控、帧步调仍用真实刷新率。
- **风险**：帧率上限提高后功耗可能上升，须用同场景对比。
- **检查**：`displayrefreshtest`、`test_display_refresh_intervals.py` 通过，`main.cpp` 语法检查通过。
- **真机结果**：中位 34.7→48.5 帧，最高 61.4→120 帧，用户反馈流畅度提升十分明显，发热耗电也有改善。

### 5.14 `v39`（真机已测：误杀停止，但空转未治好）
- **实测依据**：v38 十分钟内清理 167 次空闲服务，当时可用内存还有 2–3 GB；被清理的服务随即重启，`launchd` 最高 184%。
- **改动**：`hold_daemons_on_screen()` 只在 Duo、可用内存 ≥900 MB、离开屏幕不足 30 秒时关闭空闲服务清理和虚报的内存压力。挂起应用的数量上限、后台策略和低内存清理不变。
- **诊断**：Duo 显示服务收到的属性每进程最多记录 24 行，亮度类 60 行，不改变行为。
- **风险**：后台服务常驻会多占一些内存，须看可用内存最低值。
- **检查**：`locktest` 新增用例，在 ARM64 模拟器运行；`iokit.cpp` 编译通过。
- **真机结果**：清理次数 167→0；`launchd` 仍 204–210%，语言包仍不动。把误杀当作空转原因的推断**错误**。拖亮度条时没有任何显示服务属性。

### 5.15 `v40`（`尚未验证`：接通亮度，抓空转现场）
- **亮度**：Duo 设备表版本升为 `duo-11`，重建背光设备、亮度范围和滑块换算表；内核同时读取每帧提交的尼特值作为后备。
- **保险**：`backboardd` 因信号崩溃一次，本次开机就不再给出背光设备。
- **诊断**：`HotWatch` 在 `launchd` 连续 12 秒超过 130% 时抓两次调用栈；账号相关服务只提取 `Domain=… Code=…`，正文从不写入日志。
- **风险**：背光设备若让 `backboardd` 卡住而不是崩溃，保险要等看门狗结束它才生效，开机会变慢。
- **检查**：`locktest`（ARM64 模拟器）和 `tools/fwprep` 全部测试通过，三个改动的内核文件编译无警告。

### 5.16 `v41`（`尚未验证`：Duo 显示“使用客体系统亮度”开关）
- **问题**：v40 接通了亮度，但 App 里的开关在 Duo 上被隐藏，用户无法打开。`WindowBrightness.apply` 本身已支持 Duo。
- **改动**：`SettingsActivity` 该行条件由 `current == Device.PHONE` 改为 `current.phone()`。
- **教训**：让用户操作某个设置前，先核对它在 Duo 上是否显示。

### 5.17 `v42`（`尚未验证`：拖亮度变暗、翻译空转）
- **v41 真机**：拖亮度整屏变暗；停在翻译时 5.6–10.2 W，离开后 2.6–5.2 W。
- **亮度**：`DisplayCreateWithCapabilitiesAndID`（`0x22B0E6834`）把倍率 `+0x174` 初值设为 1.0。原位置有一条给已清零内存再写 0 的多余指令，腾出来用。`___DisplayCommitReport` 对空报告有保护。
- **空转**：`_activateXPC:reactivate:`（`0x25736BB24`）不再建连接，直接以“无错误”走完成回调，等同于没有配对耳机；连接失效处理（`0x257384AA8`）不再调用 `_invalidated`，避免客户端再次激活。影响所有使用该框架的进程，iDroid 无蓝牙耳机支持，预期无功能损失。
- **核对**：真固件缓存副本上 `fwprep cache -patch-only` 成功，反汇编逐条正确；`with-apfs.sh test ./...` 通过。

### 5.18 `v43`（`尚未验证`：亮度倍率入口、语言包日志）
- **v42 真机**：翻译空转修好（停在翻译 1.0–1.7 W）；亮度仍全暗，语言包仍不动。
- **v42 亮度为何无效**：只改了对象清零处的初值，同一函数后段会按背光级别重写，之后还能被 `__DisplaySetBrightnessFactor` 改成 0。**教训**：改一个字段的初值前，先列出所有写它的位置，并用模拟执行核对结果。
- **改动**：入口 `0x22B052ACC` / `0x22B052AD4` 把任何倍率当 1；创建处 `0x22B0E7C24` / `0x22B0E7DF0` 改空指令。屏幕开关由安卓管，不靠该倍率。
- **日志**：`translationd`、`mobileassetd`、`nsurlsessiond`、`com.apple.MobileAsset.*` 的错误码与下载进度。
- **核对**：补丁在真固件缓存副本上成功打入；模拟执行结果见 `HANDOFF.md`；fwprep 测试通过；`proc.cpp`、`locktest.cpp` 语法检查通过，锁测试本身未运行（需设备）。

### 5.19 `v44`（`尚未验证`：语言包解压、原彩）
- **v43 真机**：亮度可以调节。待机到轻用 1.1–1.9 W，亮屏操作一次采样 6.8 W（`backboardd` 75%、`SpringBoard` 42%）。
- **语言包**：失败点是朗读语音包解压，不是下载。`STAEAExtractionPlugin` → `AAAssetExtractorWrite` → `aaArchiveFileOutputStreamOpenAt`；其标志第 2 位选择 decmpfs 压缩写法，内核拒绝该属性。补丁把 `tbz w23, #2` 改为无条件跳转，走固件自带的普通写法；代价是占用空间略大。
- **原彩**：注册表对 Duo 去掉了 `als`，CoreBrightness 收不到光线。接回并加分级保险。安卓侧若没有色温传感器，会按日光 6504 K 上报，原彩就几乎没有变化。
- **核对**：两处补丁在真固件缓存副本上反汇编正确；fwprep 测试通过；内核改动语法检查通过，未在设备上运行。

### 5.20 `v45`（`尚未验证`：原彩传感器属性、朗读与帧间隔日志）
- **v44 真机**：语言包下载完整；原彩无变化；朗读不出声；仍卡顿、帧率不稳。
- **原彩**：v44 只接回传感器，没有核对 CoreBrightness 还读哪些属性，结果取样间隔恒为 0。**教训**：接回一个设备前，先列出使用者读取的全部属性。v45 为内外屏各建一个服务，共用手机的一路读数；内核按两者中较快的间隔开传感器，把样本发给每个已打开的服务，并回答“取最近一次样本”。
- **朗读**：推翻“解压修整损坏语音文件”的猜测；加 `sirittsd` 报错日志。
- **帧间隔**：`SwapEnd` 按 120 Hz 拍数统计，区分有无颜色矩阵，每 5 秒运动最多一行、上限 300 行。
- **核对**：fwprep 测试通过（含新增 `TestDuoLightSensors`）；内核改动语法检查通过，未在设备上运行。

### 5.21 `v46`（`尚未验证`：原彩、朗读）
- **v45 真机**：开关原彩颜色与流畅度都无差别；朗读不出声。
- **原彩**：色温取错了位置；外屏熄灭时光线与原彩模块一起停。补丁 `0x22B048728`、`0x22B04BE68` 把倍率当 1；两块屏都熄灭时由内核停掉手机传感器，避免白白耗电。**教训**：第三方传感器的数值顺序必须先看真机原始值，不能照其他机型的写法假定。
- **朗读**：恢复 `modelcatalogd`，只在被访问时启动，不恢复它的定时与通知触发。
- **性能**：没有改动。新增只读脚本 `probe_v68_frames.py`，记录各线程占用与排队时间、内存停顿、频率、安卓合成方式。
- **核对**：两处补丁在真固件缓存副本上反汇编正确；fwprep 测试通过；内核改动语法检查通过，未在设备上运行。

### 5.22 `v47`（`尚未验证`：恢复硬件直接合成）
- **v46 真机**：色温与传感器修复生效，但没有新的颜色矩阵；探针发现 iDroid 的画面每帧由 SurfaceFlinger 用 GPU 再整屏画一次。
- **根因**：v5 为排查黑屏去掉了 `COMPOSER_OVERLAY`，改成 CPU 可读的线性缓冲。硬件合成器不接这种缓冲，GPU 每帧多一次整屏绘制，也用不上压缩。
- **修复**：专有驱动恢复上游用法，PanVK 保持线性；`--display-linear` 可退回。预期同时提高帧率、降低功耗，**未经真机证实**。
- **诊断**：`backboardd` 的原彩判断写进日志（同一句最多 12 次，总数 300 行封顶）。
- **教训**：排查时加的临时限制，在根因查明后要逐条撤回或单独验证。

### 5.23 排查思路记录（v38–v47）

只记能从日志、固件或提交里核对的内容。「推断」表示还没有直接证据。

#### 卡顿
- **帧率上限（v38，已证实）**
  - 现象：告诉 iOS 120 Hz 时最高 61 帧，60 Hz 时最高 30.7 帧。
  - 为什么怀疑节拍：两种设置都正好卡在一半。算力不够时，降低刷新率不会让上限也跟着减半。
  - 为什么这样测：只把节拍改成 2 倍，别的不动。若猜对，最高帧率应超过 61；若是算力不够，上限不会变。
  - 结果：最高到 120 帧，用户说流畅度提升十分明显。
- **每帧多画一次整屏（v47，`尚未验证`）**
  - 现象：节拍修好后仍有长帧。
  - 其他可能：CPU 不够、内存换页、原彩调色、安卓合成。
  - 为什么做 `probe_v68_frames.py`：iDroid 自己的日志只看得到交出画面之前，看不到安卓拿到画面之后做了什么。探针在同一段滑动里同时记录这几项，用户做一次就能比较，而且只读不改。
  - 结果：CPU 排队 `some` 约 12%，内存停顿约 1%，都不像主因；开关原彩时没有调色，也不是它。内屏 `usesDeviceComposition=false`，所有图层都是 `CLIENT`，即 GPU 又画了一遍整屏。
  - 为什么追到 v5：图层缓冲没有 `COMPOSER_OVERLAY`，查提交记录是 `63fec0ae` 排查黑屏时去掉的，黑屏后来由 `3f9ef5a4` 另行修好。这个限制没有单独验证过。
  - 为什么只恢复这一处：帧率或功耗若变化，才能归到它头上。它省掉一次绘制，不靠降帧省电，符合用户前提。
  - 判读：图层变 `DEVICE` 说明硬件接手；仍是 `CLIENT` 说明还有别的条件不满足，例如 180 度旋转或缩放，此时看 `forceClientComposition`；变 `DEVICE` 但长帧不减，说明主因在别处。黑屏用 `--display-linear` 退回。
  - 还不知道：硬件肯不肯接，以及它占卡顿的多少。GPU 每帧约 7.5 ms，已接近 120 帧的 8.3 ms，所以预期有帮助，这是推断。

#### 原彩
- 整条路：手机光线传感器 → CoreBrightness → QuartzCore → 显示服务（选择器 55）→ 安卓调色。每次都问“断在哪一段”。
- **v44**：一个光线样本都没有，所以先查源头，发现注册表去掉了 `als`，接回。
- **v45**：接回后取样间隔恒为 0。反汇编 CoreBrightness，看它读哪些属性，发现缺 `Placement`、`crgb`，补上。
- **v46**：有样本但色温恒为日光。打印真机原始值，发现数值顺序是“亮度、色温”，旧代码取反了；同时传感器开关与外屏熄灭同步，所以又补了两处倍率。
- **v46 结果**：x 最高 0.469，说明暖光读对了，前半段已通；但全程只有开机时一条中性矩阵，说明后半段没有发出指令。
- **排除过的可能**：怀疑过改走 ICC 通道，静态核对后发现它要偏好项打开才用，默认仍是选择器 55，所以排除。
- **为什么 v47 改成记日志**：连续三版每次都修对一处，又露出下一个条件。静态分析能列出条件，却看不出运行时哪个不满足。让 `backboardd` 把自己的判断写出来，一次装包就能定位。
- 判读：没有 `harmony` 行，先查记录是否生效；显示不可用或未激活，查对应条件；出现 `Calling brightness control with whitepoint` 却没有新矩阵，问题在 QuartzCore 到显示服务之间。

#### 亮度
- v39 拖滑块时显示服务没有收到任何属性，所以排除“等 `IOMFBBrightnessLevel`”，改接背光设备（v40）。
- v41 一拖就全暗，日志里 18 次尼特值全是 0，说明指令到了但算出来是 0，于是查计算过程。
- v42 改初值无效，因为后面的代码会重写。为什么改用模拟执行：静态阅读漏了写入点，直接运行真固件的函数能看到最终值。倍率 0 时滑块恒为 0，倍率 1 时正常。
- v43 改在唯一入口，真机确认可以调节。

#### 翻译空转与语言包
- **空转**：曾怀疑误杀后台服务，v39 把清理降到 0，空转照旧，推翻。改为在忙的时候抓调用栈，因为占用率只能说明“谁忙”，调用栈才能说明“忙什么”。结果是反复连接已裁掉的耳机配件服务，v42 修好，停在翻译时由 5.6–10.2 W 降到 1.0–1.7 W。
- **语言包**：进度条不动，先怀疑下载。记录错误码后看到下载返回 200，失败在解压，所以改查解压。v44 修好，真机确认下载完整。

#### 朗读（未解决）
- 现象：v46 中文译日语，点喇叭没声音。
- 整条路：翻译 App → 找语音 → `sirittsd` 合成 → 音频输出。最后一段的其他声音正常（v37 用户反馈），所以先查前面几段。
- 为什么怀疑 `modelcatalogd`：v45 里 `sirittsd` 连不上它（4099），而它正是被我们裁掉的。测试就是恢复它，看 4099 是否消失。
- 结果：4099 由 6 行变 0，这一处修对了；但出现 `UnifiedAssetFramework 5000`，朗读仍不响。
- 现在怀疑的两条，都未证实：
  - **A. 没有日语声音**：语音查询 `failed: 2`，与同进程的 `catalog not downloaded` 数字相同。
  - **B. 资源集锁不住**：`sirittsd` 与 `modelcatalogd` 都报锁定失败。
- 怎么分开 A 和 B：同样的步骤改成**英语**译文再点喇叭。英语响、日语不响，偏向 A；都不响，偏向 B 或更前面的环节。选它是因为不用改代码、不用重新装包。
- 走错的一步：把英语⇄西班牙语的报错当成朗读线索。教训：报错里写了语言对，要先和用户实际操作对上。

#### 记录这些时发现的错误
- 上一轮把 `ikernel.previous.log`（v45）的内容当成 v46，得出“4099 仍在”和偏高的帧数，已在 `HANDOFF.md` 更正。教训已写入 2.1 第 1 条。

### 5.24 `v48` / `v49`（`尚未验证`：两块屏的颜色分开）

- v48 构建成功但没有安装。用户担心两个包分开测会混乱，所以把朗读日志修正并入 v49，只测 v49。新增的只是日志，不影响流畅度对比，性能变量仍只有一个。

**一、流畅度**

- **现象**：v47 换了能被屏幕硬件直接合成的缓冲，内屏却仍是 `forceClientComposition=true`。
- **为什么怀疑是我们自己的调色**：系统字段说的是“被强制”，不是“硬件做不到”。仓库里唯一会强制它的是 `ColorTransform.java` 的 1 像素圆角，条件是颜色矩阵偏离 0.01 以上。v47 日志里矩阵停在 0.992/0.986/0.975，蓝色偏 0.025，正好触发；全场 `swap rhythm` 也都写着 `colour changed`。
- **为什么是残留值**：矩阵全部标着 `display 0`，最后一条紧接着 `RequestPowerChange display=0 on=0`。外屏渐变到一半就熄灭了，而内核只存一份矩阵，内屏便沿用了它。
- **改法**：`kernel/iokit.cpp` 每块屏各存一份，换屏时发当前屏的那份（`show_colour`）。
- **为什么不直接删圆角**：它是给不会执行颜色变换的硬件准备的（SM8850 实测）。玄戒是否会执行，现在没有证据；直接删，原彩修好后可能反而看不见。
- **为什么这样测**：同时看两份独立记录。`swap rhythm` 证明 iOS 侧的颜色已归零，SurfaceFlinger 字段证明安卓侧真的不再强制。只看体感无法区分是哪一步没生效。
- **怎样算猜错**：颜色已是 `plain`，字段仍为 `true`。那就有别的强制条件。
- **局限**：以后内屏有了原彩，圆角还会回来。届时要么证实玄戒会执行颜色变换，要么把矩阵乘进 `gpu-host` 最后一次绘制；后者会增加 GPU 工作，代价未测。

**二、原彩**

- **已知**：外屏能调色，内屏从不调色。所以取色、开关和传输通道都是通的，差别在“每块屏各自的模块”。
- **静态分析**（CoreBrightness，未经真机证实）：`-[BLControl findDisplays]` 逐屏问 `useSyncBrightnessTransactionForDisplay:`（结果取自该屏的 `brightnessAvailable`）。是，则走 `handleCAWindowServerDisplay:`，要有 `brightnessCapabilities` 或收到 `Attached` 通知才建模块；否，则走 `handleCADisplay:`，用 `findBacklight` 找 `AppleARMBacklight` 后建模块。`Modules not ready: Caching …` 说明至少有一块屏的模块没建成。
- **为什么怀疑背光设备**：真机设备树的 `core-brightness` 下有 `brightness-primary`（`display-id 0`、`DCP`）和 `brightness-secondary`（`display-id 1`、`DCPSEC`）两份，而注册表只造了一个 `AppleARMBacklight`。但 `findBacklight` 不按屏区分，两块屏可能都会拿到同一个，所以**这只是怀疑**。
- **为什么这版不直接改**：再造一个背光设备会同时影响刚修好的亮度调节；断点没确认前改，失败了也分不清原因。v44–v46 已经三次“修了一个条件，后面还有条件”。
- **为什么用日志**：上面每一步 iOS 自己都会写一行普通级日志。v47 没看到，是我们的过滤词没包含它们。v48 放宽后，一次开机就能看到内屏停在哪一步。
- **取舍**：`backboardd` 日志最多 300 行、同类 12 行，不会明显影响性能。查清后连同 `colour_daemon` 一起删除。

**三、朗读**

- **更正**：曾写“v47 首次出现任务成功”。复查发现 v45、v46 也各有一行，而且都在开机阶段，与点喇叭无关。错在没有先和旧版本对比、也没有核对它前后的事件。以后说“首次”前，必须在旧日志里搜同一行。
- **用户实测**：中译日、中译英都无声。5.23 里的怀疑 A（只缺日语声音）因此**基本可以放下**，问题更像在两种语言共用的环节。
- **为什么还定不了是哪一段**：点喇叭那段时间，`sirittsd` 没有失败记录，翻译 App 的记录又因程序名写错（少了 `or`）而没有开。没有记录不等于没有报错。
- **下一步为什么这样测**：修正程序名，看翻译 App 自己怎么说；再加 `speaker: sound begins`，它只在喇叭通道收到非静音数据时出现。
  - 点喇叭后有这一行：声音已合成并送出，查 App 播放端。
  - 没有这一行：断点在合成或更前面，看翻译 App 与 `sirittsd` 的报错。
- 这行只记录“有没有声音”，不记录内容。

### 5.25 `v49` 真机结果与下一步（2026-12-27）

**一、朗读：从“没有记录”到确切报错**

- **现象**：中译英，点喇叭无声。日志连续三行：`Failed to change audio category`、`TTS audio session config failed`、`Exception while toggling TTS`，错误同为 `561145203`。
- **它说明什么**：这个数字是四字码 `!res`，意思是“资源不可用”。App 在开始合成前就停了，所以语音包、`sirittsd`、`UnifiedAssetFramework 5000` 都不是这次的直接原因。日志也没有 `speaker: sound begins`，与此一致。
- **为什么怀疑麦克风**：
  1. 失败的是“设置音频类别”，不是播放。翻译 App 本来就要听人说话，可能按“边录边放”申请。
  2. 麦克风开关默认关闭，且 Duo 的设置页没有显示它，用户无法打开。`MicLink.prepare` 只在开关打开时才建两条通道，音频驱动又只在两条都在时才公布输入设备。所以这次 iOS 里没有任何录音设备。（曾引用 `device.txt` 里没有 `mic-*.fifo`；该清单只列 `files/`，不列 Duo 的 `files/duo/`，**不能**作证据，撤回。）
  3. v37 时用户说声音正常，说明单纯播放没有坏。
- **还没有证实的一环**：没能在固件里读到翻译 App 用的是哪种类别，只是推测。
- **为什么用开关来测**：只改一个条件，几分钟就有答案。
- **走过的弯路**：曾告诉用户“不用新包，直接打开开关”，结果他的页面里没有。代码写的是 `Device.PHONE`，Duo 是单独的 `Device.DUO`；底层 `MicLink`、`GuestFiles` 用的是 `phone()`，本来就支持 Duo。**让用户点某个开关前，先查 Duo 是否显示它。** v51 补上，并把同类入口一次查完，清单见交接档案「Duo 设置整理」。
- **怎样算猜错**：打开麦克风并重启 iOS 后，仍报 `561145203`。那就查 `audiomxd` 为什么拒绝。如果报错消失但仍无声，看有没有 `speaker: sound begins`。
- **如果猜对**：不能要求每个用户都开麦克风。应研究在开关关闭时也公布一个只给静音的输入设备；注意不能让 App 误以为正在录音。

**二、流畅度：“残留调色”猜错了**

- **v48 的假设**：外屏残留矩阵让我们加了圆角，迫使安卓重画。
- **结果**：换到内屏后的 `swap rhythm` 全是 `colour plain`，`forceClientComposition` 仍为 `true`。符合 5.24 事先写下的“怎样算猜错”。每屏各存颜色本身是对的，保留。
- **为什么不接着猜下一个**：还能强制重画的有好几种（上层图层的模糊、阴影或拉伸、开发者选项停用叠加层等）。已连续两版只证明“不是这个”，逐个猜太慢。
- **为什么改检测脚本**：安卓的状态里分两处写着“强制”：图层自己要求的，和合成阶段加上的。两处对照就能分清是 iDroid 的图层有问题，还是上面盖着的系统窗口造成的。
- **隐私**：别的应用只写 `(another app's layer)`，不写名字。
- **另一个独立瓶颈**：`gpu-host` 活跃时约 8.1 ms/帧，而 120 Hz 每帧只有 8.33 ms，几乎没有余量，安卓的重画还要再占 GPU。**即使去掉重画，也不保证稳定 120 fps**，之后还要减少每帧约 37 次绘制通道的开销。数值由日志窗口平均得出，不是逐帧测量。

**三、原彩：日志过滤自己丢了证据**

- 去重时会跳过每行前 60 字（为了避开时间），但这些行没有时间开头，短于 60 字的比较内容都是空的，于是互相算作重复，12 句后全部丢掉。v49 恰好在第 502 行用完。
- **教训**：加日志后要确认“该出现的能出现”，再用“没出现”下结论。
- 改为只有以时间开头的行才跳过，其余整行比较。

### 5.26 是谁强制整屏重画（2026-12-27，v49 第二次检测）

- **为什么从“我们的图层”转向“上面的图层”**：如果只有 iDroid 的图层被强制，应查自己的调色、圆角、缓冲。这次连系统导航栏也被强制，它不在 iDroid 的窗口里，不会继承我们的设置，所以要找一个能影响全部图层的原因。
- **读公开源码缩小范围**（AOSP CompositionEngine，不是小米版本，可能有差异）：
  1. 停用硬件叠加层：已读开关，为 0，排除。
  2. 单个图层的阴影、拉伸、描边：只影响自己，解释不了全部。
  3. 带背景模糊的图层：从最底层一直强制到它自己。最符合现象。
  4. 硬件不支持颜色空间或颜色变换：也可能同时影响多层，尚未排除。新脚本同时记录。
- **为什么上次没直接抓到模糊层**：脚本按 `LayerFE 0x` 找图层自己的状态，这台 Android 17 的格式里没有这行，所以“没列出模糊”**不能**当作“没有模糊”。新脚本改按 `Layer [编号]` 读取，并对任何非零模糊值兜底。
- **为什么先点名再动手**：直接让用户关掉所有模糊或模块也许有效，但不知道是谁，也会改掉用户喜欢的界面。先读出名字，只处理那一个。
- **怎样算猜错**：没有任何可见图层带模糊，或带模糊的图层排在 iDroid 下面。那就转查颜色空间和颜色变换。
- **预期管理**：去掉重画能省 GPU 和功耗，但还没证明它就是用户感到卡的主因。开头几段只有 123–311 帧/5 秒，更像启动阶段的 CPU 和内存压力（`kswapd0`、`chronod` 占用高），要分开处理。

### 5.27 `v51`：朗读修好，找到整屏重画的元凶（2026-12-27）

**一、朗读**

- **结果**：打开麦克风并重启 iOS 后，用户听到了声音。5.25 的怀疑成立：翻译 App 申请音频时需要录音设备，没有就整个失败。
- **为什么能确认是它**：只有“有没有录音设备”这一条与报错直接相关，且三处记录同时改变：`iOS has an audio input` 出现，`561145203` 消失，`sound begins` 首次出现。v49 连测两次都报错。
- **仍存在但无害的报错**：`UnifiedAssetFramework 5000`、`AutoAsset 6582`、`TranslationErrorDomain 16` 在能出声的这次也都在，以后不要再把它们当作无声的原因。
- **留下的限制**：麦克风关闭时翻译仍不会出声。以后可给关闭状态提供一个只有静音的输入设备，但要先解决“App 以为自己在录音”的误导。

**二、整屏重画**

- **怎么找到的**：5.26 推断是上面的模糊图层，新脚本直接列出可见图层中 `blurRegions.size()=2` 的只有 `XG:side-LEFT/RIGHT-FrameLayout`，两次采样一致。
- **为什么没有采信“是 Duo 模拟模块”**：用户猜是 `miDuo_Next`。在安装包里全文搜索窗口名，没有；而功耗面板出现过 `com.slideindex.app`，公开源码显示它是 XGesture，代码逐字拼出 `side-${side}-${view.javaClass.simpleName}`，且窗口标题统一用 `XG:` 开头。**名字对得上才算数，不能只凭“看起来像”。**
- **为什么用“按应用禁用”来测**：只影响 iDroid，不用卸载，也不影响用户平时的手势，随时能改回。
- **怎样算猜错**：禁用后脚本里已没有 `XG:side`，iDroid 仍为 `FORCED`。那就还有第二个来源。如果变成 `free CLIENT`，则更像圆角或硬件层数限制。
- **预期管理**：即使恢复硬件合成，帧数未必明显提高；它减少的是 SurfaceFlinger 的 GPU 工作。要用同样的滑动比较 `swap rhythm` 和功耗，才能说有没有用。

---

## 6. 下一阶段真实瓶颈（以真机实测为准）

1. **P0（v20 主攻：干掉双平面 `b3a8` 的 `63.3 GiB` CPU 拷贝 + 同步移植 V68 `QuartzCore` P3 色域位）**：
   - 先通过 `probe_v68_b3a8_wall.py` 定位 V68 `QuartzCore` 的 P3 标志位（对应 D27 `0x1843DA054`）与 `IODeviceTree:/arm-io` 属性，避免切 8-bit `BGRA` 后 P3 应用闪退。
2. **P1（补齐照片墙纸保存剩余 2 处 `UTTypePNG` 补丁）**：
   - 同脚本一并扫描 `PosterBoardServices`（`PRSCodableImage`）与 `PhotosFormats`（`PFParallaxAssetResource saveImage:toURL:error:`）的 ObjC 方法体与 `HEIC` 常量。
3. **架构上限说明（坦诚告知用户）**：
   - Mali-G2-Ultra-NX 驱动不支持 `VK_EXT_attachment_feedback_loop_layout`，液态玻璃背景模糊活跃期间仍需整屏读拷贝；
   - ~~iPhone Duo 桌面拖动本身是“隔拍渲染”，上限 60 fps~~：**结论有误**，是 iDroid 给的节拍少了一半，见 5.13。
