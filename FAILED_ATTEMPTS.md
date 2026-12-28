# 失败、无效或引入副作用的尝试记录（FAILED_ATTEMPTS.md）

> 本文件专门记录在本项目（小米 18 Fold / 玄戒 O3 适配 iPhone Duo）中已经验证过**失败、无效、产生严重副作用，或受限于底层架构条件**的方案。
> **铁律**：未来提出任何新方案前必须先检索本文件；除非提供了明确的新实测证据，否则**严禁重复尝试以下已证伪路线**。

---

## 1. 切换 GPU 驱动为 PanVK（失败：黑屏）
- **尝试内容**：在 iDroid 面板中将 Mali 驱动切换为开源 `PanVK` 驱动以尝试解决早期黑屏/渲染异常。
- **失败表现**：依然完全黑屏，无法点亮 iPhone Duo 画面（`v4`/`v5` 早期诊断日志确认）。
- **根本原因**：玄戒 O3 搭载的是最新一代 `Mali-G2-Ultra-NX (avalon r56p0)` 架构，当前打包的 Mesa `PanVK` 尚未支持该硬件代际与内核接口。
- **结论 / 禁令**：除非上游 Mesa 明确发布支持 Mali-G2-Ultra-NX 的新版本且真机探针验证通过，否则**不再尝试切 PanVK**，专注适配原生 `ARM_PROPRIETARY` (`vulkan.mali.so`)。

---

## 2. 运行期定期执行 `echo 3 > /proc/sys/vm/drop_caches`（严重副作用：9 秒卡死）
- **尝试内容**：在 `idroid-xring-boost v1.0`（Commit `104bdf1`）中，每次切回 iDroid 前台时执行 `sync && echo 3 > /proc/sys/vm/drop_caches` 试图腾出更多 `MemAvailable`。
- **副作用表现**：用户实测反馈“不小心滑出安卓控制中心或者其他软件弹消息时明显卡顿”，日志显示每次切换前后台耗时高达 **9–12 秒**。
- **根本原因**：`drop_caches=3` 会把 Linux 页缓存里的 **2 GB+ iOS `dyld_shared_cache`** 以及已预热二进制页全部踢出内存，导致切回 iDroid 后每个 iOS 进程都发生大规模缺页中断，重新从闪存读盘，反而加剧卡顿和 I/O 发热。
- **处理状态**：已在 `idroid-xring-boost v1.1`（Commit `60fb8bb`）彻底移除，改为每个 iDroid PID 启动时仅清一次安卓后台空闲包，且切离前台增加 6 秒防抖。
- **结论 / 禁令**：**严禁在 iDroid 运行期间调用 `drop_caches`**。

---

## 3. 在 Root 守护中设置 `uclamp.min = 15` 抬高保底性能（副作用：增加空载发热 / 违背温控原则）
- **尝试内容**：在 `idroid-xring-boost v1.0` 中尝试给前台 `top-app` cgroup 设置 `cpu.uclamp.min = 15` 以防核心休眠掉帧。
- **问题与风险**：不仅无法解决真正的 194 GB 内存拷贝风暴瓶颈，还会在界面静止或轻负载时抬高 CPU 最低频率，增加无效功耗与发热量；同时也违背“不得通过抬频/干涉调度掩盖性能问题”的工程准则。
- **处理状态**：已在 `v1.1`（Commit `60fb8bb`）移除。
- **结论 / 禁令**：**严禁通过解除温控、锁定高频或拉高 `uclamp.min` 来追求虚假流畅**。

---

## 4. 直接通过 KernelSU 管理器刷入模块 ZIP（环境不兼容：安装失败）
- **尝试内容**：打包 `idroid-xring-boost-v1.0.zip`（Commit `58c166a`）让用户直接在 KernelSU App 里刷入。
- **失败表现**：`KernelSU_install_log_2026-12-25-00-19-34-0hp3df.log` 报错退出，模块无法安装。
- **根本原因**：用户的临时 Root 环境下 Metamodule 未启用，KernelSU 的系统模块挂载器拒绝常规 ZIP 安装；且临时 Root 重启会失效，本身也不适合依赖开机自启挂载。
- **替代方案（已验证有效）**：通过 Termux `su` 直接将守护脚本部署到 `/data/adb/idroid-xring-boost/` 并热启动，免重启、零风险。
- **结论 / 禁令**：在用户未切换为永久 Root + 完整 Metamodule 前，**不再提供 KSU ZIP 让用户刷入**。

---

## 5. 依赖双平面 XR10 (`550`) 的默认 4 字节 `texel_bytes`（导致左半屏 27% 闪烁与 5,549 次命令失败）
- **尝试内容**：早期（`307b3b7` / `16338de`）让 `RGB10A8_2P_XR10` (`550`) 保持 GPU 驻留，但未修正 `reims-vgpu` 内 `shapes::texel_bytes(550)` 返回值。
- **失败表现**：`v8` 实测左半屏大面积闪烁（仅 772/2853 行正常显示），`command-buffers-failed-internal = 5,549`，`rt-refused-gap = 13,911`，帧时间恶化至 `12.55 ms`。
- **已修复**：`b5eddc3` 将 `550` 平面 0/1 步长按 2 字节计算后，`v9`/`v10` 闪烁与命令缓冲失败双双归 `0`。
- **结论 / 禁令**：任何后续修改 `surface_shapes` / `reims-vgpu` 时，**不得破坏双平面 XR10 的 2-byte `texel_bytes` 约束**。

---

## 6. 试图不修改 `metal2vulkan` 翻译器就点亮苹果自带“iOS 27 / iPhone Duo 动态默认墙纸”（架构限制，无效折腾）
- **尝试内容**：前期尝试通过调整海报进程与偏好配置让设置里自带的动态默认墙纸正常显示。
- **失败表现**：「添加新墙纸」中的苹果动态默认墙纸仍显示黑屏。
- **根本原因**：诊断日志已证实，动态默认墙纸的 `StyleEngine::Apply` 需要 `ArgumentBufferTextures (StaticAndHeap)`，而 `MercuryPosterExtension` 需要 `ProgramScopeResource`，这两项特性目前均被上游 `metal2vulkan` 翻译器显式拒收（非配置或内存问题）。
- **结论 / 禁令**：在未对 `metal2vulkan` 翻译器立项实现这两项 Metal 特性之前，**禁止通过修改 plist/launchd 反复尝试修复动态默认墙纸**；照片/纯色/天气墙纸才是当前可验证的正常路径。

---

## 7. 构建与工具链踩坑备忘（防重复浪费 CI 时间）
- **手工 `git format-patch` 导出 GPU 补丁**：会导致 CI `GPU sources` 校验直接失败（见失败 Run `51607577149`）。**必须**使用 `IDROID_GPU_SRC=/tmp/gpu-src scripts/gpu-sources.sh save <name>` 并验证 `matches`。
- **在 `su -c` 内调用 `curl`**：Android 系统 `/system/bin/sh` 环境下无 `curl`（实测报错 `curl: inaccessible or not found`）。必须先在 Termux 普通用户层用 `curl` 下载到可读路径，再交给 `su -c` 执行。
- **在 CI 监控中使用 `gh run watch`**：长耗时任务约 4 分钟后会触发 HTTP 401 断连。必须使用循环单次 `gh run view <ID>` 轮询。

---

## 8. 在 iPhone Duo 上把 `IODeviceTree:/arm-io/soc-generation` 改成 `"H10\0"`（严重副作用：前置相机失效 + PosterBoard 死循环）
- **尝试内容**：`v20`（`f55a87d`）照搬 `macos.go` 给 Duo 写入 `arm-io/soc-generation="H10\0"`，意图让 `QuartzCore` 跳过 `b3a8` 切到单平面 `BGRA`。
- **实际表现（实机验证）**：
  - **有效一面**：`SwapEnd` 确实 100% 切成了 `fmt=0x42475241`（`BGRA`），第 1 分钟 `rt-shape-in-place-refused-two-plane=0`、`rt-fills-cache-view` 仅 `625 MiB`（`210 ms`），内屏中位帧时压到 `2.5–3.5 ms`，GPU 忙时从 `33.2 s/min` 降到 `6.9–10.7 s/min`（3× 下降）。
  - **严重副作用 1（前置相机回退）**：内外屏切换前置摄像头（`stream=7`）全部卡死黑屏（仅右上角绿点），`cameracaptured` 崩溃重启，后置（`stream=5`）仍可用。
  - **严重副作用 2（204 次 PosterBoard 死循环 → 11.4W / 87°C / 5 分钟掉电 10%）**：`v19` 整局仅 `3` 次进程退出，`v20` 暴增到 **`204` 次**（`WeatherFace` 23×、`CollectionsPoster` 22×、`PhotosClockPoster` 19× 等），且因 V68 尚未移植 `_FBSSnapshot (kCASnapshotFormatWideGamut=0)` 与 `UTTypeHEIC→UTTypePNG`，每次海报快照继续申请 2 平面 `BGRA10_XR` 并保存失败，触发 `rt-shape-in-place-refused-two-plane=908`、`36 GiB` 拷贝、CPU `87°C` 降频掉核（10 核掉成 8 核）。
- **结论 / 路线修正**：
  - **禁止**通过篡改全局 `arm-io/soc-generation="H10\0"` 欺骗整个 iOS（会伤及相机与 MobileGestalt）；
  - 正确路线（`v21`）：**恢复原生 `soc-generation="H19\0"`**，改在 V68 `QuartzCore` 内精准定点补丁 `b3a8 → BGRA` 判定，同时补齐 V68 `_FBSSnapshot` + `PRSCodableImage` + `PFParallaxAssetResource`（`UTTypePNG`）彻底消灭 PosterBoard 死循环与墙纸保存失败。

---

## 9. 在 Mali-G2 上放开 `DRM_FORMAT_MOD_LINEAR` + `HOST_ALLOCATION_EXT` 用于 `COLOR_ATTACHMENT`（丧失 AFBC 压缩，反致功耗与缓存刷新暴涨）
- **尝试内容**：`v22`（`ffd3e92`）在 `metal2vulkan-runtime/src/texture.rs` 放开 `explicit_host_usage_allowed(..., allow_color_attachment=true)`，意图让 Mali-G2 把渲染目标（`COLOR_ATTACHMENT`）也原地绑定到 `mt=12` 线性主机导入内存，以消除 `v21` 的 `69.9 GB` `rt-over-copy-bytes-host-memory`。
- **实际表现（实机验证，`/tmp/idroid-logs-v22`）**：
  - `rt-over-copy-bytes-host-memory` 确实从 `69.9 GB` 降到了 `4.06 GB`；
  - **但带来严重负收益**：渲染目标退化为无压缩线性布局后彻底失去 Mali 硬件 **AFBC 带宽压缩**，导致每次呈现都必须大面积做 CPU/GPU 缓存刷新与失效，`rt-shared-flushed + invalidated` 从 `v21` 的 `203 GB (5.81 s)` 暴涨到 **`388.9 GB (11.29 s CPU)`**，GPU 忙时飙升到 `24–35 s/min`，整机功耗回涨到 `6.5–13.7W`（电池 `45.1°C`），内屏依然仅 `33.7–37.6 fps`。
  - （同批次另一项改动 `submit.rs`/`memory.rs` 的 `Work::submitted_progress` 延迟释放主机导入块**非常成功**：`VK_ERROR_DEVICE_LOST` 从 `9,064 → 0`，整局进程退出仅 `6` 次，必须保留！）
- **结论 / 禁令**：
  - **禁止**再次把 `COLOR_ATTACHMENT` 放到 `DRM_FORMAT_MOD_LINEAR` 主机导入内存中；必须维持 `explicit_host_usage_allowed` 排除 `COLOR_ATTACHMENT | STORAGE`，让渲染目标保留在 Mali 硬件最优 **AFBC** 私有显存中；
  - 真正要降内屏渲染负载，不能只改 `panels2`（见第 10 条）。

---

## 10. 仅修改 `tools/fwprep/identity.go` 中的 `panels2[duoDevice]` 为 `1668×2370`（与 V68AP 硬编码 `2007×2853` 画布失配，导致布局右偏 + 触摸失效）
- **尝试内容**：`v23`（`e20f435`）把 `panels2[duoDevice]` 从 `{2007, 2853}` 改为 `{1668, 2370}`（`duo-8`），试图 1:1 匹配小米 18 Fold 物理内屏 `1672×2364`。
- **实际表现（实机验证，`/tmp/idroid-logs-v23`）**：
  - **AFBC 恢复本身大获成功**：内屏帧率从 `v22` 的 `33–37 fps` 直接跳到 **`51–56 fps`**，`rt-shared-flushed` 从 `388.9 GB (11.29 s)` 暴降到 `7.9 GB (0.17 s)`，开机后回落到 `3.9W`，`VK_ERROR_DEVICE_LOST = 0`，`discovery.sock` 也已正常创建。
  - **但仅改 `panels2` 导致屏幕错位与触控失灵**：`ikernel.log` 证实 iOS `WindowServer` 依然固定分配 `2007×2853` `IOSurface`（`SwapEnd display=1 ... surf=4 (2007x2853)`），而 `GetDisplaySize(1)` 与 `gpu-host` 被改成了 `1668×2370`，导致 SpringBoard 按 `1668×2370` 排版嵌在 `2007×2853` 画布里且 `gpu-host` 按 `1668×2370` 裁切，时间和图标错位、点击无响应。
- **结论 / 禁令**：
  - **禁止**只改 `identity.go` 的 `panels2[duoDevice]` 而不联动修改 V68AP `dispsec` / `MobileGestalt` 内屏画布尺寸；`v24` 立即恢复 `{2007, 2853}`（`duo-9`）。



---

## 11. 对 iPhone Duo (`24B91034`) `bluetoothd` 的 18 条厂商 HCI 指令盲目统一回复 `status=0`（0 字节负载）
- **背景与来源**：`v27` 实机日志证实 `0xfc06 (6B) → 0xff0b (16B) → 0xfe44 (24B) → 0x0c03 → 0x1001..0x1004` 全部通过后，`bluetoothd` 继续发送 18 条厂商指令（`0xfff8, 0xfdf3, 0xfe01, 0xfe85, 0xffa3, 0xff71, 0xfda3, 0xff69, 0xffea, 0xff4a, 0xff4b, 0xff4c, 0xfeec, 0xfe8a, 0xfdad, 0xfd10(9), 0xfd10(2), 0xfd73(0)`），在最后一条 `0xfd73(0)` 返回 `status=1` 后触发关闭并重启（13 次循环）。
- **外部实证教训（`zygame/iDroid_o3` `O3 1518/1519` 提交 `1f9b301`）**：若不区分查询类/设置类指令、盲目对全部 18 条厂商指令统一返回 `status=0` 且 `0` 字节返回负载，`bluetoothd` 在解析期望的返回结构体字节长度时会触发断言 `BRK` 陷阱连续崩溃（实测 15 次崩溃）。
- **结论 / 禁令**：
  - **禁止**对未知 Duo 厂商 HCI 指令一刀切回复 `status=0` + `0` 字节；
  - 正确路线：先通过 `tools/xring-ksu-module/archive/probe_v68_bt_opcodes.py` 反汇编真机 `/usr/sbin/bluetoothd` 查清 `0xfd73` 及相关查询指令的精确期望返回长度，只对实证必需的指令按准确字节数回复。

---

## 12. 为 iPhone Duo 降级到 `2x` 渲染倍率（`1338×1902` 内屏 / `932×1356` 外屏）
- **尝试内容**：`v29`（`db57aa6`）在设置页新增可选 `2x 流畅省电` 开关（同步修改 `chosen/display-scale=2`、`dispsec/disp0 canvas-width/height` 与 `--panel 932x1356`），试图在不改默认 `3x` 的前提下把内屏渲染像素量砍掉 2.25×。
- **实际表现（实机验证，`/tmp/idroid-logs-v29` + 截图 `20-11-21-731`）**：
  - `2x` 下虽有极低的 `1.3 ms` 中位帧时，但 SpringBoard 图标、小组件与电量角标出现严重比例错位与旋转异常（窗口管理器/图标缓存未按新倍率完全对齐）；
  - 且用户明确要求**以原生 `3x` 画质为前提**，不接受牺牲画质。
- **结论 / 禁令**：
  - `v30` 已彻底移除 Duo `2x` 开关，永久保持原生 `3x`（`2007×2853` 内屏 / `1398×2034` 外屏）；后续优化必须在 `3x` 原生分辨率下通过调度（`#5192`）、隐藏帧快速回收（`#4899`）、GPU 与内存链路推进。

## 13. lhasa Duo 默认或手动设为 60 Hz 做流畅度优化（v32 实测更卡）

- 带散热背夹、手动 60 Hz，安卓仍报告 120 Hz。两份日志属于同一局，最高约 30.7 fps，v31 自动时约 61 fps。用户明确反馈失去偶尔顺畅的感觉。是否固定隔拍仍需独立证据。
- v33 恢复未设置时默认自动。尊重已保存的手动设置，不再默认强制 60 Hz。不要为了省电降低原生 3x。
- **原因已查明（v38）**：Duo 每帧至少 2 拍，旧代码 60 Hz 只给 60 拍，所以只有 30 帧。v38 起手选 60 Hz 应为真 60 帧（尚未验证），默认仍为自动。

## 14. 只补 `get_display_info`（`0x184363F0C`）解决 Duo 手记闪退（v20 至 v35 无效）

- 补丁确实在内存里，手记仍闪退。Duo 应用走共享内存显示信息通道，不经过这个函数。不要再重复修改该处或直接跳过断点。
- v36 改补真正的写入点 `0x1844FEC48`，真机**尚未验证**。

## 15. 用 v0.12.0 官方包的旧小组件代替源码编译（v35 及以前）

- 构建变快，但 `guest/` 下后来的改动全部不进包，还曾把缺件检查改成忽略。改 guest 源码后必须核对 APK 里真有新文件，不能只看 CI 绿灯。

## 16. 靠停止清理空闲后台服务来治 `launchd` 空转和翻译语言包卡住（v39 无效）

- 清理次数从 167 降到 0，`launchd` 仍占 204–210%，语言包进度仍不动。该改动保留，因为它确实停止了误杀，但不要再把误杀当作空转原因。

## 17. 等显示服务的 `IOMFBBrightnessLevel` 属性来接亮度（v39 证伪）

- 用户拖动滑块时，显示服务一个属性都没收到。亮度走背光设备或每帧的提交状态。

## 18. 只改亮度倍率的初值（v42 无效）

- 同一函数后段会重写它，之后还能被设置入口改成 0。改字段前先列出所有写入点，并用模拟执行核对最终值。v43 改在入口后有效。

## 19. 把“英语⇄西班牙语语音模型不完整”当作朗读无声的原因（误判）

- `LTTranslationDaemonErrorDomain 19` / `TranslationErrorDomain 16` 针对的语言对与用户操作（中译日）无关。不要据此修改。

## 20. 只恢复 `modelcatalogd` 来修朗读（v46 不够）

- 4099 消失，但点喇叭仍无声。保留这项恢复，不要裁回去后再把 4099 当新问题；下一步见开发日志 5.23「朗读」。

## 21. 直接引用日志包里的任意一份内核日志（已造成误判）

- `ikernel.previous.log` 是上一次开机，常是旧版本。判断新版本只看 `ikernel.log`，对比时写明文件名。

## 22. 只换画面缓冲来取消整屏重画（v47 不够）

- `COMPOSER_OVERLAY` 已生效，内屏仍为 `forceClientComposition=true`。曾怀疑外屏残留的颜色矩阵触发了 `ColorTransform.java` 的圆角，已由 v49 证伪（见 #23）。缓冲改动保留，不要因此退回线性缓冲。

## 23. 把两块屏的颜色矩阵分开来取消整屏重画（v49 证伪）

- 内屏颜色全场为 `plain`，仍为 `forceClientComposition=true`，用户感觉同样卡。改动本身正确，保留；强制者另有其人，先用加强后的 `probe_v68_frames.py` 找出图层，不要再猜。

## 24. 在 iDroid 自己的图层里找整屏重画的原因（v47 至 v49 方向错误）

- 改缓冲、分开颜色都没有用，因为强制来自盖在上面的第三方悬浮窗（XGesture 的模糊侧边条）。以后遇到 `forceClientComposition=true`，先跑 `probe_v68_layers.py` 看**全部**图层；别的图层也被强制时，不要再改 iDroid。
- **后续**：在 XGesture 里禁用 iDroid 后已改为硬件合成，但平稳滑动仍约 83–89 fps。不要再把“整屏重画”当作卡顿主因。

## 25. 抬高 GPU 顶层时钟的下限来治资源库卡顿（v53，对照实验证伪）

- 同一次 3↔4 滑动中交替“平时 / `gpufreq_top` 下限 748.8 MHz”四段：71 / 71 / 72 / 73 帧，每帧 GPU 9.2 / 9.1 / 9.2 / 9.0 ms，用户体感“没有，就是卡”；耗电约从 8.2 W 升到 9.7 W（约 +19%，有散热背夹）。
- 顶层时钟停在最低是真的，但**不是瓶颈**。不要再为它找接口、改模块或锁频。
- v53 的 GPU 工作时间上报也不足以改善 3↔4：核心频率略升，迟到帧不变。

## 26. 只把内存回收移到后台就指望 2↔3 变顺（v55，有效但不够）

- 回收确实不再占用桌面主线程，但用户感觉“依旧十分卡顿”，最长一帧仍 75–99 ms。它只占长停顿的约一成多。
- 教训：修之前先按占比排序，先修最大的一项；而且除了“哪段代码贵”，还要问“为什么每次都要重做”。改动保留，不要再调回收的触发阈值。

## 27. 可见页数变化后补发“已出现”来修开机左半屏空白（v57 的 `duo-13`，真机无效）

- 用户截图：没有碰屏幕时，左半屏只有“照片、日历、提示、地图”的名字，内容空白。
- 当初只有反汇编推断，没有日志证明小组件页真的没收到通知。补丁是否已在手机上打进共享缓存也没有直接记录。
- 教训：没有直接证据时，先加能区分“没收到通知 / 收到了但没内容 / 有内容但没画出来”的记录，再改。不要继续在这个方法上叠补丁。
- 后续：同一份日志里 `chronod` 每次开机都崩溃，当时看到了却没有查堆栈。每次都出现的崩溃要先查清，再去推断别的（开发日志 5.47）。

## 28. 把 3↔4 屏的卡顿归因于“大图反复申请显存”（v63 日志否定，未动手改）

- 猜测来自上游 #5372（高通手机，大图超出显存池，重新申请卡 25–87 ms），与用户“重新进入 4 屏又卡”的描述很像。
- v63 滑动期间，归还后一秒内重做的次数为 0，空闲归还全程只有 7 次。猜测不成立。
- 教训：上游的修复再像，也要先在本机日志里找到同一个计数，再决定移植。

## 29. 修掉 `chronod` 开机崩溃来解决左半屏空白（v65 的 `duo-14`，崩溃修好、空白仍在）

- 崩溃确实消失，但开机 2 分钟不碰屏幕，左半屏仍空白。`duo-14` 保留，不要再把两者联系起来。
- 右边两个小组件一直正常，本来就说明不是整个小组件服务的问题。下一步只看 `--home-log` 的记录。

## 30. 把辅助触控“主屏幕”失灵归因于上游 #5143 关掉双击（v69 修了，按键仍无反应）

- 该修改本身仍保留（恢复双击是对的），但不是失灵的原因：单击也没反应，日志里没有任何虚拟按键记录。
- 真正原因是 `XmlParser` 不认识 `IDREF`，虚拟按键设备建不出来（开发日志 5.52，v70 修，`尚未验证`）。
- 教训：原因必须能解释全部现象。只解释双击、解释不了单击，就不该定论。收紧解析器时，要先确认苹果真实会发的写法。

## 31. 滑动时收紧性能提示目标，让系统给桌面提速（v77，程序自比较结论为无效）

- 目标由一拍的 3/4 收到 3/8，每秒轮换。收紧时桌面每帧 4.28 ms（1283 帧），平常 3.80 ms（1000 帧）；超过半拍的帧 519 对 365。没有好处，程序已自动关掉，v78 撤掉代码。
- 局限：两边翻到的页面不完全相同，所以只能说“没有看到好处”，不能说“一定更差”。
- 教训：用户说清楚“哪一刻卡”之后，先查那一刻多画了什么，再考虑提速。

## 32. 打开 Core Animation 的计算模糊来治资源库（只查资料，未改）

- `CA_DISABLE_COMPUTE_BLUR` 等开关是上游有意关的：`gpu/README.md` 记录在 Mali-G715 上单个变量模糊计算要 9–16 ms，比绘制方式更慢。没有玄戒 O3 的新测速前不要打开。
