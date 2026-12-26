# iDroid × 小米 18 Fold（玄戒 O3 / iPhone Duo）跨 AI 协同交接档案（HANDOFF.md）

> **给接手本项目的任意 AI（ChatGPT / Claude / Gemini / Antigravity 等）**：
> 本文档是本项目的**单一总入口交接档案**。阅读本文件 + [`DEVELOPMENT_LOG.md`](./DEVELOPMENT_LOG.md) + [`FAILED_ATTEMPTS.md`](./FAILED_ATTEMPTS.md)，即可在第一次接触项目的前提下零损耗接手全部进度、架构约束与下一步计划。
> **强制交接规范**：每次提交新版本或完成一轮真机验证，**必须同步更新本文件的「版本演进总表」「当前状态」「下一步待办」**，并同步递增根目录 [`XRING_VERSION`](./XRING_VERSION)（如 `v20` → `v21`）。

---

## 1. 项目终极目标与用户背景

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
| **物理屏幕与相机** | 折叠外屏 `1080×2520`（`min<1500`），展开内屏 `2364×1672`（`min>=1500`）；后摄全部 `SENSOR_ORIENTATION=90`，前摄全部 `SENSOR_ORIENTATION=270` |
| **内存与 Root** | 16 GB RAM（`MemTotal=15.00 GB`）+ 16 GB ZRAM；临时 KernelSU Root + Termux；已常驻自研轻守护 `idroid-boostd v1.2`（`/data/adb/idroid-xring-boost/`） |
| **Guest 固件** | **iPhone Duo**（`iPhone19,4` / `V68AP` / iOS 27.2.1 `24B91034`，外屏 `1398×2034`，内屏 `2007×2853`；共享缓存 `dyld_shared_cache_arm64e_x1`，UUID `fc6d6d5139133c879f9daff2afe3e936`） |

---

## 3. 全版本迭代总表（`v1` → `v24`，全部有 Commit / CI / 实测记录）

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
| **v25** | `010e057` | `51900963279` | **放大镜黑屏根治 + 内屏触控抢核加速 + Duo 硬解视频 + 蓝牙 HCI 透视诊断**：① `reims-vgpu` (`buffer.rs`) 将 `P3_D65`/`DCI_P3` YCbCr 映射至 `BT.709`，解决放大镜广色域相机 `rt-unbuilt-iosurface-texture` 黑屏；② `Gpu.java` 为 Duo 开启 `--home-cores`（触控按下瞬间将 `SpringBoard` 绑至玄戒 O3 P/Prime 核直到 `SwapBegin`，零待机功耗惩罚）；③ `Kernel.java` 为 Duo 放行 `VideoDecoderLink` 硬解视频；④ `kernel/bluetooth.cpp` + `BluetoothLink/Power` 增加有界 HCI 命令与开关日志，一次拍清 `V68AP` `bluetoothd` 掉线精确原因 | **`尚未验证`**（产物 `iDroid-v25-010e057` 待真机验证：放大镜出画面、内屏滑动跟手度、在 iDroid 设置中测试刷新率 `60 Hz` 是否消除 120 Hz 隔拍掉帧、以及蓝牙拨开后的 `ikernel.log` 精确 HCI 诊断） |

---

## 4. 当前功能与性能状态快照（截至 `v24`）

- **已验证能力**：开机进桌面（~30s）、内外屏自由切换、桌面折叠无横屏闪烁、液态玻璃/资源库/天气/设置/日历/时钟、设置与相册直接保存壁纸无假死、前后置拍照与录像实时取景、**开相机折叠/展开自动摆正方向**、原生 `H19` 下 `SwapEnd` 100% 单平面 `BGRA`、**`VK_ERROR_DEVICE_LOST = 0`**、**外屏 `59.8–60.4 fps`**、裸机待机 **`1.3W` / 电池 `37.6–38.7°C`**。
- **已知限制与可行性边界**：
  1. Mali-G2-Ultra-NX 驱动不支持 `VK_EXT_attachment_feedback_loop_layout`，液态玻璃活跃模糊仍有整屏读拷贝；
  2. iPhone Duo 桌面拖动原生为 120 Hz 隔拍渲染（上限 60 fps）；内屏 `2007×2853` 在 120 Hz 下若超 8.33 ms 会滑向 40–48 fps，建议同步对比 iDroid 设置内锁定 `60 Hz` 刷新率；
  3. 展开态内屏相机右上角“Duo 双屏预览 / 看看镜头”无法同时点亮背面外屏（安卓普通 App 权限限制）；
  4. 苹果自带动态默认墙纸（`StyleEngine::Apply` / `MercuryPosterExtension`）受限于 `metal2vulkan` 翻译器未实现特性（见 `FAILED_ATTEMPTS.md` #6）；
  5. **Apple 账号 / iCloud / App Store 登录（经参考 [`GIT-LINCC/nx789j-hakios-ios26`](https://github.com/GIT-LINCC/nx789j-hakios-ios26) 修正认知）**：**并非完全不可行**！标准非 ADP Apple ID 登录已在开源方案中打通——核心组件是 100% 硬件无关的用户态 `redwood_anisetted`（基于开源 `apple-auth` ADI 的本地 `127.0.0.1:6969` Anisette 服务）+ `inject_store26`（注入 `akd`/`accountsd`/`Preferences`/`appstored` 做 BAA 豁免与 GSA 四元组身份对齐）；其中首次登录若遇 NAC 校验或下载 App Store / 图书商店 FairPlay 加密内容、推送证书，则需借助一台一次性 macOS 虚拟机提取 `credential.bin` / `apns_identity.p12`。已列为中长期专项（P3）。
- **当前优先队列（`v25` → `v26+` 目标）**：
  1. **P0（`v25` — 放大镜黑屏修复 + 内屏 `--home-cores` 提速 + 蓝牙 HCI 精准诊断）**：待 `v25` 真机验收放大镜预览、内屏流畅度（并实测 iDroid 设置锁定 60 Hz 效果），并根据 `v25` `ikernel.log` 中的 `bluetooth:` 日志在 `v26` 彻底修通 Duo 蓝牙。
  2. **P2（减少开机相机着色器编译开销）**：移植 D27 的 `FigCapturePreloadShaders`（`0x1B074D93C`）内部预热跳过补丁。
  3. **P3（Apple 账号登录专项调研与移植）**：评估将 `nx789j-hakios-ios26` 的纯软件 Stage 1（`redwood_anisetted` + `akd`/`accountsd`/`Preferences` GSA 对齐注入）移植到 iDroid 的工作量与安全边界。

---

## 5. 开发、测试与 CI 铁律（接手 AI 必读）

1. **禁止重复踩坑**：任何优化前先读 [`FAILED_ATTEMPTS.md`](./FAILED_ATTEMPTS.md)（禁 PanVK、禁运行期 `drop_caches`、禁 `uclamp.min`/锁频/关温控、禁发 KSU ZIP、禁篡改 `soc-generation="H10"`、禁把 `COLOR_ATTACHMENT` 放到线性主机导入内存、禁单独修改 `identity.go` `panels2`）。
2. **GPU 补丁导出铁律**：改 `/tmp/gpu-src/metal2vulkan` 或 `reims-vgpu` 后，**必须**用 `IDROID_GPU_SRC=/tmp/gpu-src scripts/gpu-sources.sh save <repo>` 导出补丁，并用 `IDROID_GPU_SRC=/tmp/gpu-src scripts/gpu-sources.sh <repo>` 确认输出 `matches`，**严禁**手工 `git format-patch`。
3. **Go 单元测试**：在 `tools/fwprep` 目录下必须运行 `./with-apfs.sh test ...`（直接 `go test` 会缺 `apfs.Xattr`）。
4. **真机 Termux 诊断脚本铁律**：
   - 脚本放 `tools/xring-ksu-module/*.py`，推送前必须本地 `python3 -m py_compile` 验过语法，并用**精确 Commit SHA** 拼 `raw.githubusercontent.com` 链接；
   - **严禁**在 `su -c` 内调用 `curl`（Android `/system/bin/sh` 无 `curl`）；先在 Termux 用户态 `curl -o ~/xxx.py`，再用 `su -mm -c 'LD_LIBRARY_PATH=/data/data/com.termux/files/usr/lib /data/data/com.termux/files/usr/bin/python3 /data/data/com.termux/files/home/xxx.py'` 执行；
   - 访问 `/data/user/0/dev.idroid.panel` **必须**用 `su -mm -c`（mount namespace 隔离）。
5. **CI 构建与版本命名**：
   - 推送前先递增根目录 [`XRING_VERSION`](./XRING_VERSION)（当前为 `v25`）；
   - 通过 `gh workflow run apk.yml -R 1209273749fs-ui/iDroid --ref iphone-duo-xring` 触发构建（本仓 `ios` job 已改为 Linux 直接解包预编译件，改 `reims-vgpu` 也仅需 ~5 分钟）；
   - **严禁**使用 `gh run watch`（4 分钟会 401 断连），改用单次 `gh run view <ID>` 轮询；
   - 任何未真机实测的改动必须显式标注 **`尚未验证`**。



