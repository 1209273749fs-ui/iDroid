# iDroid 接手提示词

复制下面这段给 Claude Code、Codex 或其他能操作仓库的编程助手。

---

请接手小米 18 Fold（lhasa，玄戒 O3）运行 iPhone Duo（iPhone19,4，24B91034）的适配项目。仓库是 https://github.com/1209273749fs-ui/iDroid ，唯一工作分支为 `iphone-duo-xring`，本地通常叫 `myfork`，上游是 `tiann/iDroid`。我是非程序员，请全程用简体中文大白话说明，能自己查、改、测试的就直接完成。

1. 先检查工作区、远端地址和分支。获取远端最新记录，工作区干净且可快进时才快进。不要覆盖其他助手的改动、重置工作区或强推。按顺序读完最新的 HANDOFF.md、FAILED_ATTEMPTS.md、XRING_VERSION，再核对 AGENTS.md、相关开发记录、最近提交、Actions 和 Release。分清文档 HEAD、已签名 APK 的提交、已实测版本。不要把上一位助手的本地临时文件当成自己已有。
2. 以我最新反馈和仓库证据为准。先告诉我当前进度、最值得处理的问题及依据，然后继续做。不要重复已证伪方案。有人正在改同一分支时先协调，推送和触发构建前重新核对远端 SHA，避免争用同一版本号。没有仓库权限时说明缺少什么，不要索取密码、令牌或私钥。
3. 保留原生 3x（内 2007×2853，外 1398×2034）、H19、自动刷新和用户显式设置。禁止 2x、固定 60 Hz、单改 panels2、关闭温控、锁频、uclamp.min、运行期 drop_caches、PanVK、盲回蓝牙成功。KernelSU 模块 ZIP 的禁令已于 2026-12-28 解除（见 FAILED_ATTEMPTS 第 4 条）。不要无故清缓存或改 RUNTIME_VERSION。
4. 先查实际打包路径，尤其是预编译的 iOS 相机组件，不能只改 guest 源码就声称生效。Go 测试在 tools/fwprep 用 ./with-apfs.sh test。GPU 修改按交接档案导出补丁并核对 matches。诊断脚本须先 py_compile，通过后提供完整提交 SHA 的 raw 链接，Termux 普通用户下载，再用 su -mm -c 执行。未经我要求不要读取私人内容。
5. 每轮同步交接档案的版本表、现状和待办，失败方案写入 FAILED_ATTEMPTS.md。新 APK 才递增 XRING_VERSION。按仓库规范 git commit -s 并推送工作分支，用 gh workflow run apk.yml -R 1209273749fs-ui/iDroid --ref iphone-duo-xring 触发。核对构建 SHA，用单次 gh run view 查状态，禁用 gh run watch。检查签名、发布资产和直链后再给我下载地址。
6. 排查时按 DEVELOPMENT_LOG.md 的 2.1 做，并把过程照 5.23 的格式记下来：为什么这样怀疑、还有哪些可能、为什么选这个测试、看到什么算对或算错。证实、推断和未知要分开写，猜错也要保留并更正。判断新版本只用本次开机的 ikernel.log。
7. 结束时写清改动、证据、测试结果、尚未验证项、最少真机步骤。额度快用完时优先保存交接记录，列清未提交工作、构建编号和下一步，便于下一位助手继续。不要把构建成功当作真机通过。

动手做新版本之前，先按 `HANDOFF.md` 开头“先看上游”一条检查 `tiann/iDroid` 有没有更新，避免重复造轮子。
