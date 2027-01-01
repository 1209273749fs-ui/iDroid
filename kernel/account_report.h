// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

namespace idroid::proc {

// Only fixed labels can leave an account daemon. Keep one sample per pair
// per five seconds, at most 16 per process. Never retain the original text.
struct StoreConnection {
  // Stable ids mirrored in AccountReport.java. A guest error can contain
  // arbitrary user data. Return only a fixed class and a known service family.
  enum Reason { invalidated, missing, denied, lookup, interrupted };
  Reason reason;
  unsigned target;
  // One rate-limited sample may contain several independent errors.
  template <typename Visit>
  static void lines(std::string_view block, bool missing_code, Visit visit) {
    const std::string_view key = missing_code ? "Domain=NSCocoaErrorDomain Code=4099"
                                              : "Domain=NSCocoaErrorDomain Code=4097";
    unsigned emitted = 0;
    while (!block.empty() && emitted < 8) {
      auto end = block.find('\n');
      auto line = block.substr(0, end);
      auto pos = line.find(key);
      if (pos != line.npos) {
        auto tail = line.substr(pos + key.size());
        if (tail.empty() || tail.front() < '0' || tail.front() > '9') {
          visit(line);
          ++emitted;
        }
      }
      if (end == block.npos) break;
      block.remove_prefix(end + 1);
    }
  }

  // An outer and nested error can have the same code. Bound work per code,
  // and don't attribute the inner service or reason to the outer error.
  template <typename Visit>
  static void push_lines(std::string_view block, unsigned code, Visit visit) {
    constexpr std::string_view domain = "Domain=";
    const std::string_view key = code == 4099 ? "Domain=NSCocoaErrorDomain Code=4099"
                                              : "Domain=NSCocoaErrorDomain Code=4097";
    unsigned emitted = 0;
    while (!block.empty() && emitted < 8) {
      auto end = block.find('\n');
      auto line = block.substr(0, end);
      const auto first = line.find(domain);
      auto pos = first;
      while (pos != line.npos && emitted < 8) {
        const auto next = line.find(domain, pos + domain.size());
        auto part = line.substr(pos, next - pos);
        if (part.starts_with(key) && (part.size() == key.size() ||
            part[key.size()] < '0' || part[key.size()] > '9')) {
          visit(next == line.npos && pos == first ? line : part);
          ++emitted;
        }
        pos = next;
      }
      if (end == block.npos) break;
      block.remove_prefix(end + 1);
    }
  }

  static unsigned indexed(std::string_view index, std::string_view token) {
    while (!index.empty()) {
      size_t end = index.find('\n');
      if (end == index.npos) break;
      auto row = index.substr(0, end);
      index.remove_prefix(end + 1);
      if (row.size() != token.size() + 6 || row[5] != ' ' || row.substr(6) != token) continue;
      unsigned id = 0;
      for (char c : row.substr(0, 5)) {
        if (c < '0' || c > '9') return 53;
        id = 10 * id + unsigned(c - '0');
      }
      return id > 10000 && id < 40000 && id % 10000 ? id : 53;
    }
    return 54;  // no exact match among the indexed original Mach services
  }

  static StoreConnection classify(std::string_view text, std::string_view aliases = {},
                                  std::string_view index = {}, bool push = false) {
    Reason r = invalidated;
    if (text.find("No such process") != text.npos || text.find("lookup with error 3 -") != text.npos)
      r = missing;
    else if (text.find("not permitted") != text.npos || text.find("Permission denied") != text.npos ||
             text.find("Sandbox restriction") != text.npos)
      r = denied;
    else if (text.find("failed at lookup") != text.npos) r = lookup;
    else if (text.find("interrupted") != text.npos) r = interrupted;
    static constexpr std::string_view names[] = {
      "xpc.amsaccountsd", "amsaccountsd", "appstored", "itunesstored", "itunescloud",
      "itunescloudd", "jetpackassetd", "amsengagementd", "akd", "adid",
      "accountsd", "appleaccountd", "securityd", "trustd", "ctkd",
      "apsd", "mobileactivationd", "installd", "storekitd", "AppStoreDaemon",
      "StoreKitService", "AppleMediaServices", "networkd", "nsurlsessiond", "lsd",
      "appinstallcoordinationd", "usernotificationsd", "tccd", "gamed", "familycircled",
      "askpermissiond", "frauddefensed", "devicecheckd", "ind", "ndoagent",
      "CommCenter", "CoreTelephony", "managedconfiguration", "profiled", "mdmclient",
      "managedsettingsagent", "ScreenTimeAgent", "duetexpertd", "bookassetd", "mobileassetd",
      "CoreAnalytics", "analyticsd", "fairplayd", "lskdd", "nfcd", "atc",
    };
    // Only consume a service in a lookup context. Never return strings from
    // either the guest error or the firmware alias table.
    bool unlisted = false;
    for (std::string_view prefix : {"service named ", "lookup of ", "lookup for ",
                                    "Mach service ", "service with name ", "service name: ",
                                    "service with pid "}) {
      auto at = text.find(prefix);
      if (at == text.npos) continue;
      auto rest = text.substr(at + prefix.size());
      if (prefix == "service with pid ") {
        const auto end = rest.find_first_not_of("0123456789");
        if (!end || end == rest.npos || !rest.substr(end).starts_with(" named ")) continue;
        rest.remove_prefix(end + 7);
      }
      if (rest.starts_with('"') || rest.starts_with('\'')) rest.remove_prefix(1);
      if (rest.starts_with("<private>")) return {r, 52};
      if (!rest.starts_with("com.apple.")) continue;
      const auto token = rest.substr(0, rest.find_first_of(" \"'\t\r\n,;:)]}"));
      if (token.size() > 160) continue;
      if (push) {
        if (token == "com.apple.aps.CommCenter") return {r, 40101};
        if (token == "com.apple.aps.CommCenter.webpush") return {r, 40102};
        if (token == "com.apple.commcenter.xpc") return {r, 40103};
        if (token == "com.apple.commcenter.coretelephony.xpc") return {r, 40104};
      }
      auto rows = aliases;
      while (!rows.empty()) {
        const auto end = rows.find('\n');
        if (end == rows.npos) break;
        auto row = rows.substr(0, end);
        rows.remove_prefix(end + 1);
        if (row.size() < 4 || row[2] != ' ' || row.substr(3) != token ||
            row[0] < '0' || row[0] > '9' || row[1] < '0' || row[1] > '9') continue;
        unsigned id = (row[0] - '0') * 10 + row[1] - '0';
        if (id == 2 || id == 3 || id == 4 || id == 6 || id == 7 || id == 8 ||
            id == 33 || id == 50 || id == 51) return {r, id};
      }
      if (token.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-") == token.npos)
        unlisted = true;
      if (unlisted && !index.empty()) return {r, indexed(index, token)};
      const auto service = token.substr(10);
      for (unsigned i = 0; i < sizeof(names) / sizeof(*names); ++i) {
        if (!service.starts_with(names[i])) continue;
        const auto tail = service.substr(names[i].size());
        if (tail.empty() || tail.starts_with('.')) return {r, i + 1};
      }
    }
    return {r, unlisted ? 53u : 0u};
  }
};

// Call under the process report lock. Never retain guest text.
struct PushSamples {
  struct Entry { unsigned code, reason, target; };
  Entry entries[16]{};
  unsigned count = 0;
  bool take(unsigned code, StoreConnection c) {
    if (count >= 16 || (code != 4097 && code != 4099)) return false;
    for (unsigned i = 0; i < count; ++i) {
      const auto& e = entries[i];
      if (e.code == code && e.reason == unsigned(c.reason) && e.target == c.target) return false;
    }
    entries[count++] = {code, unsigned(c.reason), c.target};
    return true;
  }
};

struct AccountSamples {
  static constexpr const char* pairs[] = {
      "AKAuthenticationError -7097", "AKAuthenticationServerError -22410",
      "AKAnisetteError -8001", "AKAnisetteError -8004", "AKAnisetteError -8007",
      "AKAnisetteError -8025", "AKUnderlyingADIErrors -43004", "AKUnderlyingADIErrors -45059",
      "NSOSStatusErrorDomain -25300", "NSOSStatusErrorDomain -26275", "NSOSStatusErrorDomain -26276",
      "CryptoTokenKit -2", "CryptoTokenKit -3", "com.apple.MobileActivation.ErrorDomain -1",
      "NSCocoaErrorDomain 4097", "NSCocoaErrorDomain 4099",
      "AMSErrorDomain 100", "AMSErrorDomain 301", "AMSErrorDomain 305",
      "AMSErrorDomain 409", "AMSErrorDomain 500", "AMSErrorDomain 501",
      "ASDErrorDomain 500", "ASDErrorDomain 509", "ASDErrorDomain 530",
      "SKErrorDomain 7", "SKErrorDomain 8",
      "NSURLErrorDomain -1011", "NSURLErrorDomain -1012", "NSURLErrorDomain -1013",
      "NSURLErrorDomain -1001", "NSURLErrorDomain -1003", "NSURLErrorDomain -1004",
      "NSURLErrorDomain -1005", "NSURLErrorDomain -1006", "NSURLErrorDomain -1009",
      "NSURLErrorDomain -1200", "NSURLErrorDomain -1201", "NSURLErrorDomain -1202",
      "NSURLErrorDomain -1203", "NSURLErrorDomain -1204",
  };
  struct Slot { int64_t next; unsigned count; };
  Slot slots[sizeof(pairs) / sizeof(*pairs)]{};

  // Called under the daemon's logging lock. Normalize the short and long
  // domain spellings to the same slot so aliases cannot multiply the rate.
  const char* take(std::string_view pair, int64_t now_ms) {
    constexpr std::string_view cf = "kCFErrorDomainCFNetwork ";
    if (pair.starts_with(cf)) {
      auto number = pair.substr(cf.size());
      for (std::string_view known : pairs) {
        if (known.starts_with("NSURLErrorDomain ") && known.substr(known.find(' ') + 1) == number)
          return take(known, now_ms);
      }
      return nullptr;
    }
    if (pair == "MobileActivationErrorDomain -1") pair = "com.apple.MobileActivation.ErrorDomain -1";
    const auto split = pair.find(' ');
    if (split == pair.npos) return nullptr;
    const auto domain = pair.substr(0, split);
    const auto code = pair.substr(split);
    for (unsigned i = 0; i < sizeof(pairs) / sizeof(*pairs); ++i) {
      const std::string_view known(pairs[i]);
      const auto end = known.find(' ');
      if (code != known.substr(end)) continue;
      auto short_name = domain;
      if (short_name.ends_with("Domain")) short_name.remove_suffix(6);
      auto expected = known.substr(0, end);
      if (expected.ends_with("Domain")) expected.remove_suffix(6);
      if (short_name != expected) continue;
      Slot& s = slots[i];
      if (s.count >= 16 || now_ms < s.next) return nullptr;
      ++s.count;
      s.next = now_ms + 5000;
      return pairs[i];
    }
    return nullptr;
  }
};

}  // namespace idroid::proc
