<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# 已完成使命的检测脚本

这里的脚本各自回答过一个问题，结论在 `DEVELOPMENT_LOG.md` 和 `FAILED_ATTEMPTS.md`。留作参考，不进安装包，也不要再让用户运行。

- `probe_v68_topclock.py` 会临时改频率下限，它要验证的方向已证伪。
- 需要重用时，先核对固件和驱动版本，再移回上一层目录。
