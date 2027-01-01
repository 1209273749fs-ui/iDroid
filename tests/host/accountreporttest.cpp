// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/account_report.h"
#include "../../kernel/store_trace.h"
#include "../../kernel/duo_retention.h"
#include <cassert>
#include <cstdlib>
#include <string>
#include <cstdio>

int main() {
  using idroid::proc::duo_lru_age;
#ifndef _WIN32
  using idroid::proc::duo_stall_marker;
  char tmp[] = "./stall-XXXXXX";
  assert(mkdtemp(tmp));
  const auto marker = std::string(tmp) + "/.xring-pressure";
  const auto root = std::string(tmp) + "/root";
  assert(!mkdir(root.c_str(), 0700));
  assert(!duo_stall_marker(root.c_str(), time(nullptr)));
  auto* flag = fopen(marker.c_str(), "w");
  assert(flag && !fclose(flag));
  struct stat info{};
  assert(!stat(marker.c_str(), &info));
  assert(duo_stall_marker(root.c_str(), info.st_mtime + 9));
  assert(!duo_stall_marker(root.c_str(), info.st_mtime + 10));
  assert(!duo_stall_marker(root.c_str(), info.st_mtime - 1));
  const auto target = std::string(tmp) + "/empty";
  assert(!rename(marker.c_str(), target.c_str()));
  assert(!symlink("empty", marker.c_str()));
  assert(!duo_stall_marker(root.c_str(), info.st_mtime));
  assert(!unlink(marker.c_str()) && !unlink(target.c_str()));
  flag = fopen(marker.c_str(), "w");
  assert(flag && fputc('1', flag) != EOF && !fclose(flag));
  assert(!stat(marker.c_str(), &info));
  assert(!duo_stall_marker(root.c_str(), info.st_mtime));
  assert(!unlink(marker.c_str()) && !rmdir(root.c_str()) && !rmdir(tmp));
#endif
  using idroid::proc::duo_full_stall;
  assert(!duo_full_stall("some avg10=80.00") && !duo_full_stall("full avg10=9.99"));
  assert(duo_full_stall("full avg10=10.00") && duo_full_stall("full avg10=68.14"));
  constexpr int64_t sec = 1000000000;
  constexpr long mb = 1024;
  for (int bits = 0; bits < 64; ++bits) {
    auto age = duo_lru_age(60 * sec, !(bits & 1), bits & 2, bits & 4,
        (bits & 8 ? 1535 : 1536) * mb, (bits & 16 ? 255 : 256) * mb,
        16384 * mb, (bits & 32 ? 8191 : 8192) * mb);
    assert(age == (bits ? 60 : 90) * sec);
  }
  assert(duo_lru_age(180 * sec, true, false, false, 3000*mb, 512*mb, 100, 75) == 180 * sec);
  assert(duo_lru_age(60 * sec, true, false, false, 3000*mb, 512*mb, 0, 0) == 60 * sec);
  using idroid::proc::StoreConnection;
  auto missing = StoreConnection::classify(
      "The connection to service named com.apple.appstored.test was invalidated: "
      "failed at lookup with error 3 - No such process.");
  assert(missing.target == 3 && missing.reason == StoreConnection::missing);
  auto denied = StoreConnection::classify("service named com.apple.unknown Permission denied");
  assert(denied.target == 53 && denied.reason == StoreConnection::denied);
  assert(StoreConnection::classify("service named com.apple.akd-private").target == 53);
  assert(StoreConnection::classify("service named com.apple.akd@example.com").target == 0);
  assert(StoreConnection::classify("service named com.apple.xpc.amsaccountsd").target == 1);
  constexpr auto hints = "50 com.apple.one\n51 com.apple.two\n33 com.apple.three\n99 com.apple.fake\n";
  assert(StoreConnection::classify("service with pid 23 named com.apple.one", hints).target == 50);
  assert(StoreConnection::classify("lookup for 'com.apple.two'", hints).target == 51);
  assert(StoreConnection::classify("service named com.apple.three\tfailed", hints).target == 33);
  assert(StoreConnection::classify("service named com.apple.fake", hints).target == 53);
  assert(StoreConnection::classify("service named com.apple.one.extra", hints).target == 53);
  assert(StoreConnection::classify("service named <private>", hints).target == 52);
  assert(StoreConnection::classify("service named com.apple.atc").target == 51);
  constexpr auto index = "10001 com.apple.alpha\n20002 com.apple.beta\n30002 com.apple.gamma\n";
  assert(StoreConnection::classify("service named com.apple.alpha", {}, index).target == 10001);
  assert(StoreConnection::classify("service named com.apple.beta", {}, index).target == 20002);
  assert(StoreConnection::classify("service named com.apple.gamma", {}, index).target == 30002);
  assert(StoreConnection::classify("service named com.apple.gamm", {}, index).target == 54);
  assert(StoreConnection::classify("service named <private>", {}, index).target == 52);
  assert(StoreConnection::classify("service named com.apple.a@b", {}, index).target == 0);
  assert(StoreConnection::indexed("99xyz com.apple.a\n", "com.apple.a") == 53);
  unsigned hits = 0;
  StoreConnection::lines("Domain=NSCocoaErrorDomain Code=4099 service named com.apple.appstored\n"
                         "Domain=NSCocoaErrorDomain Code=4097 service named com.apple.akd\n"
                         "Domain=NSCocoaErrorDomain Code=40990\n"
                         "Domain=NSCocoaErrorDomain Code=4099 service named com.apple.two",
                         true, [&](std::string_view line) {
    assert(StoreConnection::classify(line, hints).target == (hits ? 51u : 3u));
    ++hits;
  });
  assert(hits == 2);
  using namespace idroid::store_trace;
  assert(source("/Applications/AppStore.app/AppStore") == 1 && source("AppStoreX") == 0);
  assert(delivery(1, 2) == outbound && delivery(2, 1) == inbound);
  assert(!delivery(1, 8) && !delivery(4, 3) && !delivery(0, 1));
  assert(push_service("/System/Library/PrivateFrameworks/ApplePushService.framework/apsd"));
  assert(!push_service("/Applications/App.app/apsd") && !push_service("/usr/libexec/apsd2"));
  assert(!source("/usr/libexec/apsd") && !delivery(push, 1));
  assert(same_process(push_https, push) && same_process(push, push));
  assert(!same_process(push_https, 1) && !same_process(0, 0));
  assert(push_role("/usr/libexec/mobileactivationd") == 2);
  assert(push_role("/Applications/Fake.app/mobileactivationd") == 0);
  assert(push_role("/usr/libexec/apsd") == 1 && push_role("apsd") == 0);
  assert(push_direction(1, 2) == 1 && push_direction(2, 1) == 2);
  assert(!push_direction(1, 1) && !push_direction(0, 2) && !push_direction(2, 0));
  auto activation = StoreConnection::classify("service named com.apple.mobileactivationd.lockdown failed at lookup");
  assert(activation.target == 17 && activation.reason == StoreConnection::lookup);
  assert(push_enqueue(1, 0, -1) == 3 && push_enqueue(1, 0, 1) == 4);
  assert(!push_enqueue(2, 0, -1) && !push_enqueue(0, 0, 1));
  idroid::proc::PushSamples samples;
  assert(samples.take(4099, missing) && samples.take(4099, activation));
  assert(!samples.take(4099, activation) && samples.take(4097, activation));
  assert(samples.take(4099, {StoreConnection::denied, 17}));
  for (unsigned i = 100; i < 112; ++i) assert(samples.take(4099, {StoreConnection::lookup, i}));
  assert(!samples.take(4099, {StoreConnection::lookup, 112}));
  auto only_target = [](std::string_view text, unsigned code) {
    unsigned result = 0;
    StoreConnection::push_lines(text, code, [&](auto part) {
      assert(!result);
      result = StoreConnection::classify(part).target;
    });
    return result;
  };
  std::string repeated = "Domain=NSCocoaErrorDomain Code=40990 service named com.apple.apsd ";
  for (int i = 0; i < 6; ++i)
    repeated += "Domain=NSCocoaErrorDomain Code=4099 service named com.apple.akd "
                "Domain=NSCocoaErrorDomain Code=4099 service named com.apple.mobileactivationd No such process ";
  unsigned visits = 0;
  StoreConnection::push_lines(repeated, 4099, [&](auto part) {
    auto c = StoreConnection::classify(part);
    assert(c.target == (visits % 2 ? 17u : 9u));
    assert(c.reason == (visits % 2 ? StoreConnection::missing : StoreConnection::invalidated));
    ++visits;
  });
  assert(visits == 8);
  assert(only_target("Domain=NSCocoaErrorDomain Code=40990 service named com.apple.akd", 4099) == 0);
  assert(only_target("Domain=NSCocoaErrorDomain Code=4099 "
                     "Domain=Other Code=1 service named com.apple.mobileactivationd", 4099) == 0);
  constexpr auto nested = "Domain=NSCocoaErrorDomain Code=4099 service named com.apple.akd "
                          "Domain=NSCocoaErrorDomain Code=4097 service named com.apple.mobileactivationd";
  assert(only_target(nested, 4099) == 9);
  assert(only_target(nested, 4097) == 17);
  auto push_id = [](const char* line) { return StoreConnection::classify(line, {}, {}, true).target; };
  assert(push_id("service named com.apple.aps.CommCenter") == 40101);
  assert(push_id("service named com.apple.aps.CommCenter.webpush") == 40102);
  assert(push_id("service named com.apple.aps.CommCenter.webpush.fake") == 53);
  assert(StoreConnection::classify("service named com.apple.aps.CommCenter").target == 53);
  assert(push_id("service named com.apple.commcenter.xpc") == 40103);
  assert(push_id("service named com.apple.commcenter.coretelephony.xpc") == 40104);
  assert(only_target(
      "service named com.apple.akd Domain=NSCocoaErrorDomain Code=4099", 4099) == 9);
  Seen seen;
  assert(seen.first(tcp) && !seen.first(tcp) && seen.first(received));
  idroid::proc::AccountSamples report;
  assert(!report.take("other -22410", 1));
  assert(!report.take("AKAuthenticationError -22410", 1));
  assert(!report.take("AKAuthenticationServerError -22410 extra", 1));
  assert(!report.take("foo.AKAnisetteError -8007", 1));
  assert(report.take("AKAnisetteErrorDomain -8007", 10));
  assert(!report.take("AKAnisetteError -8007", 5009));
  assert(report.take("AKAnisetteError -8004", 5009));
  assert(report.take("MobileActivationErrorDomain -1", 10));
  assert(!report.take("com.apple.MobileActivation.ErrorDomain -1", 11));
  for (int i = 1; i < 16; ++i) assert(report.take("AKAnisetteError -8007", i * 5000 + 10));
  assert(!report.take("AKAnisetteError -8007", 1000000));
  assert(report.take("kCFErrorDomainCFNetwork -1009", 10));
  assert(!report.take("NSURLErrorDomain -1009", 11));
  assert(!report.take("kCFErrorDomainCFNetwork 4099", 10));
  assert(report.take("NSCocoaErrorDomain 4099", 10));
  assert(!report.take("AMSErrorDomain 99999", 10));
  idroid::proc::AccountSamples fresh;
  for (auto text : fresh.pairs) assert(fresh.take(text, 0) == text);
  puts("Account sample checks passed");
}
