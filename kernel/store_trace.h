// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstdint>
#include <string_view>

namespace idroid::store_trace {
// Stable numeric ids for the panel. Only a fixed stage and a fixed source
// may leave a process. No endpoint, message body or guest string.
constexpr unsigned source(std::string_view path) {
  constexpr std::string_view names[] = {"AppStore", "appstored", "amsaccountsd", "itunesstored",
      "jetpackassetd", "itunescloudd", "amsengagementd", "akd"};
  auto name = path.substr(path.rfind('/') + 1);
  for (unsigned i = 0; i < sizeof(names) / sizeof(*names); ++i)
    if (name == names[i]) return i + 1;
  return 0;
}

// Keep push transport observations out of the panel's Store ids and IPC counts.
// The local system image uses the framework path. Never match an app by basename.
constexpr bool push_service(std::string_view path) {
  return path == "/System/Library/PrivateFrameworks/ApplePushService.framework/apsd" ||
         path == "/usr/libexec/apsd";
}
// Separate from Store ids. Only the direction of an enqueue, never its payload.
constexpr unsigned push_role(std::string_view path) {
  if (push_service(path)) return 1;
  return path == "/usr/libexec/mobileactivationd" ? 2 : 0;
}
constexpr unsigned push_direction(unsigned from, unsigned to) {
  return from == 1 && to == 2 ? 1 : from == 2 && to == 1 ? 2 : 0;
}
// 3 and 4 identify only the receiver state, never the intended service.
constexpr unsigned push_enqueue(unsigned from, unsigned to, int receiver_pid) {
  if (from == 1 && receiver_pid < 0) return 3;
  if (from == 1 && receiver_pid == 1) return 4;
  return push_direction(from, to);
}
constexpr unsigned push = 0x100, push_https = 0x101;
constexpr bool same_process(unsigned socket, unsigned process) {
  return socket && (socket == process || (socket == push_https && process == push));
}

// Set by exec only for Duo; zero for other guests and unrelated tasks.
inline std::atomic<unsigned> current{0};

enum Stage : unsigned { outbound = 1, inbound, tcp, established, received, failed, udp, unsupported, fallback };

// Only AppStore <-> media daemon deliveries, not arbitrary messages to
// either side. This is evidence of enqueue, not an RPC result.
constexpr unsigned delivery(unsigned from, unsigned to) {
  if (from == 1 && to >= 2 && to <= 7) return outbound;
  if (to == 1 && from >= 2 && from <= 7) return inbound;
  return 0;
}

struct Seen {
  std::atomic<uint32_t> bits{0};
  bool first(Stage stage) {
    const uint32_t bit = 1u << stage;
    return !(bits.fetch_or(bit, std::memory_order_relaxed) & bit);
  }
};
}  // namespace idroid::store_trace
