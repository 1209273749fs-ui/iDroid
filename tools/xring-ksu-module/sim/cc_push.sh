#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
actual=$(awk -f "$(dirname "$0")/../cc_push.awk" <<'EOF'
account error in mobileactivation: NSCocoaErrorDomain 4097
ikernel: push service started
account error in mobileactivation: NSCocoaErrorDomain 4097
account error in mobileactivationd: NSCocoaErrorDomain 4099
account error in mobileactivationd: NSOSStatusErrorDomain -25300
account error in mobileactivationd: com.apple.MobileActivation.ErrorDomain -1
account error in unrelated: NSOSStatusErrorDomain -25300
push activation enqueue 1
push ipc 4099 1 17
push service started
account error in mobileactivation: NSCocoaErrorDomain 4099 SECRET
account error in mobileactivationX: NSCocoaErrorDomain 4099
push probe 7
push transport 5223 stage 4
push transport 5223 stage 5
EOF
)
[ "$actual" = "start 1 activation_name_ipc activation_name_25300 activation_name_error queue1 activation_ipc activation_4099_reason_1
start 2 probe7 port5223_stage4 port5223_stage5" ]
echo push-filter-pass
