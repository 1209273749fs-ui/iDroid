# SPDX-License-Identifier: GPL-3.0-or-later
# Per apsd start. Only output fixed labels, never a log line or identifiers.
# Enqueue order is not request/reply correlation; stage 5 isn't delivery.
function mark(key) {
  if (seen[key]!=epoch) {
    seen[key]=epoch
    events=events " " key
  }
}
function flush() { if (epoch) print "start",epoch,events ? substr(events,2) : "no-observations" }
FNR==1 && NR!=1 {flush(); epoch=0; events=""; for (k in seen) delete seen[k]}
/push service started/ {flush(); epoch++; events=""; next}
!epoch {next}
# p_comm is limited to 16 bytes. A name match is only a hint; there
# is no IPC correlation or authorization inference from these labels.
/account error in mobileactivationd?: com[.]apple[.]MobileActivation[.]ErrorDomain -1$/ {mark("activation_name_error")}
/account error in mobileactivationd?: NSCocoaErrorDomain 409[79]$/ {mark("activation_name_ipc")}
/account error in mobileactivationd?: NSOSStatusErrorDomain -25300$/ {mark("activation_name_25300")}
# The marker is sampled once at exec. It does not describe the gesture window.
/memory PSI readable [01]$/ {mark("psi_readable_" substr($0,length($0)))}
/memory pressure marker [01]$/ {mark("marker_at_start_" substr($0,length($0)))}
/push activation enqueue [1-4]$/ {mark("queue" substr($0,length($0)))}
/sync error in apsd: NSPOSIXErrorDomain 19$/ {mark("posix19")}
/sync error in apsd: com[.]apple[.]MobileActivation[.]ErrorDomain -1$/ {mark("activation_error")}
/push ipc 409[79] [0-4] 40104$/ {mark("telephony_ipc"); mark("tel_" $(NF-2) "_reason_" $(NF-1))}
/push ipc 409[79] [0-4] 17$/ {mark("activation_ipc"); mark("activation_" $(NF-2) "_reason_" $(NF-1))}
/push ipc full$/ {mark("ipc_limit")}
/push probe [1-9]$/ {mark("probe" substr($0,length($0)))}
/push transport (443|5223) stage [3-7]$/ {mark("port" (index($0,"5223 stage") ? "5223" : "443") "_stage" $NF)}
END {flush()}
