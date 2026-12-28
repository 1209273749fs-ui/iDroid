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
  static StoreConnection classify(std::string_view text) {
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
      "CoreAnalytics", "analyticsd", "fairplayd", "lskdd",
    };
    for (std::string_view prefix : {"service named com.apple.", "service named \"com.apple.",
                                    "service named 'com.apple.", "lookup of com.apple."}) {
      auto at = text.find(prefix);
      if (at == text.npos) continue;
      const auto service = text.substr(at + prefix.size());
      for (unsigned i = 0; i < sizeof(names) / sizeof(*names); ++i) {
        if (!service.starts_with(names[i])) continue;
        const auto tail = service.substr(names[i].size());
        if (tail.empty() || tail.find_first_of(". \"'\t\r\n,;:)") == 0) return {r, i + 1};
      }
    }
    return {r, 0};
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
