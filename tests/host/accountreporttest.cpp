// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/account_report.h"
#include <cassert>
#include <cstdio>

int main() {
  using idroid::proc::StoreConnection;
  auto missing = StoreConnection::classify(
      "The connection to service named com.apple.appstored.test was invalidated: "
      "failed at lookup with error 3 - No such process.");
  assert(missing.target == 3 && missing.reason == StoreConnection::missing);
  auto denied = StoreConnection::classify("service named com.apple.unknown Permission denied");
  assert(!denied.target && denied.reason == StoreConnection::denied);
  assert(StoreConnection::classify("service named com.apple.akd-private").target == 0);
  assert(StoreConnection::classify("service named com.apple.akd@example.com").target == 0);
  assert(StoreConnection::classify("service named com.apple.xpc.amsaccountsd").target == 1);
  constexpr auto hints = "50 com.apple.one\n51 com.apple.two\n33 com.apple.three\n99 com.apple.fake\n";
  assert(StoreConnection::classify("service with pid 23 named com.apple.one", hints).target == 50);
  assert(StoreConnection::classify("lookup for 'com.apple.two'", hints).target == 51);
  assert(StoreConnection::classify("service named com.apple.three\tfailed", hints).target == 33);
  assert(!StoreConnection::classify("service named com.apple.fake", hints).target);
  assert(!StoreConnection::classify("service named com.apple.one.extra", hints).target);
  assert(StoreConnection::classify("service named <private>", hints).target == 52);
  assert(StoreConnection::classify("service named com.apple.atc").target == 51);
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
