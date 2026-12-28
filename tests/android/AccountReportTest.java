// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;

public final class AccountReportTest {
    private static void unavailable(Path home) throws IOException {
        try {
            AccountReport.read(home.toFile());
            throw new AssertionError("unexpected file read");
        } catch (IOException expected) {}
    }

    public static void main(String[] args) throws IOException {
        Path home = Files.createTempDirectory("account");
        Path log = home.resolve("ikernel.log"), previous = home.resolve("ikernel.previous.log");
        try {
            String prefix = "ikernel: account error in akd: ";
            String event = prefix + "AKAuthenticationServerErrorDomain -22410\n";
            Files.write(previous, event.getBytes(StandardCharsets.UTF_8));
            unavailable(home);
            Files.createSymbolicLink(log, previous);
            unavailable(home);
            Files.delete(log);
            String store = "ikernel: account error in appstored: ";
            Files.write(log, (store + "NSURLErrorDomain -1001\n"
                    + store + "NSURLErrorDomain -1202\n" + store + "other -1001\n"
                    + store + "NSURLErrorDomain -1003 private\n" + prefix + "NSURLErrorDomain -1009\n")
                    .getBytes(StandardCharsets.UTF_8));
            if (!AccountReport.read(home.toFile()).codes().equals(
                    "商店服务 连接超时 -1001\n商店服务 安全连接失败 -1202\n网络离线 -1009"))
                throw new AssertionError("store codes");
            String crash = "ikernel: pid 81 (/usr/libexec/securityd, host 13064) ended without notice: host signal 11\n";
            Files.write(log, (crash + store + "AKUnderlyingADIErrors -43004\n"
                    + prefix + "AKAnisetteError -8001\n").getBytes(StandardCharsets.UTF_8));
            AccountReport report = AccountReport.read(home.toFile());
            if (!report.securityCrash || !report.storeCodes().equals("\n商店服务 ADI -43004"))
                throw new AssertionError("missing store summary");
            Files.write(log, crash.replace("securityd", "other").getBytes(StandardCharsets.UTF_8));
            if (AccountReport.read(home.toFile()).securityCrash) throw new AssertionError("false crash");
            String page = "ikernel: account error in AppStore: ";
            Files.write(log, (store + "NSURLErrorDomain -1001\n"
                    + page + "AMSErrorDomain 301\n" + page + "ASDErrorDomain 999\n"
                    + page + "NSCocoaErrorDomain 4099\n" + page + "SKErrorDomain 7 private\n"
                    + page + "NSURLErrorDomain -1001\n").getBytes(StandardCharsets.UTF_8));
            if (!AccountReport.read(home.toFile()).storeCodes().equals(
                    "\n商店页面 AMS 301\n商店页面 服务连接异常 4099\n商店页面 连接超时 -1001\n商店服务 连接超时 -1001"))
                throw new AssertionError("foreground vs background");
            Files.write(log, ("ikernel: store ipc AppStore 1 3\n"
                    + "ikernel: store ipc itunesstored 0 0\n"
                    + "ikernel: store ipc private 1 3\n"
                    + "ikernel: store ipc AppStore 1 99\n"
                    + "ikernel: store ipc AppStore 1 3 private\n").getBytes(StandardCharsets.UTF_8));
            if (!AccountReport.read(home.toFile()).storeCodes().equals(
                    "\nAppStore → appstored · 找不到服务\nitunesstored → 未知 · 连接失效"))
                throw new AssertionError("connection summary");
            Files.write(log, ("ikernel: store ipc AppStore 1 50\n"
                    + "ikernel: store ipc appstored 1 51\n"
                    + "ikernel: store ipc itunesstored 0 52\n").getBytes(StandardCharsets.UTF_8));
            if (!AccountReport.read(home.toFile()).storeCodes().equals(
                    "\nAppStore → nfcd · 找不到服务\nappstored → atc · 找不到服务\nitunesstored → 名称被隐藏 · 连接失效"))
                throw new AssertionError("firmware alias summary");
            Files.write(log, ("ikernel: store step 2 1\nikernel: store step 2 2\n"
                    + "ikernel: store step 2 3\nikernel: store step 2 5\nikernel: store step 2 6\n"
                    + "ikernel: store step 3 7 private\nikernel: store step 9 2\n"
                    + "ikernel: store step 1 1\nikernel: store step 8 8\n"
                    + "ikernel: store ipc AppStore 1 53\n").getBytes(StandardCharsets.UTF_8));
            String flow = AccountReport.read(home.toFile()).storeCodes();
            if (!flow.equals("\n近期活动（各连接合计）\nappstored 与商店互发 TCP443收到数据 有连接失败"
                    + "\nakd connectx参数不支持\n\nAppStore → 服务未收录 · 找不到服务"))
                throw new AssertionError(flow);
            Files.write(log, ("ikernel: store step 5 9\nikernel: store step 5 5\n"
                    + "ikernel: store step 1 9\nikernel: store ipc AppStore 1 30000\n"
                    + "ikernel: store ipc AppStore 1 30022\nikernel: store ipc itunesstored 1 10002\n"
                    + "ikernel: store ipc appstored 1 20003\nikernel: store ipc AppStore 1 40222\n")
                    .getBytes(StandardCharsets.UTF_8));
            String indexed = AccountReport.read(home.toFile()).storeCodes();
            if (!indexed.equals("\n近期活动（各连接合计）\njetpackassetd 已提示换用TCP TCP443收到数据\n"
                    + "\nAppStore → 裁剪任务 #22 · 找不到服务\nitunesstored → 当前有接口 #2 · 找不到服务"
                    + "\nappstored → 仅原厂有接口 #3 · 找不到服务")) throw new AssertionError(indexed);
            String raw = prefix + "AKAnisetteErrorDomain -8001\n" + prefix + "AKAnisetteErrorDomain -8001\n"
                    + "akd: example@example.com\n" + prefix + "Unknown -12345\n"
                    + prefix + "NSOSStatusErrorDomain -25300 extra\n"
                    + prefix + "AKUnderlyingADIErrors -43004\n"
                    + prefix + "MobileActivationErrorDomain -1\n"
                    + prefix + "AToken -22410\n" + event.trim();
            Files.write(log, raw.getBytes(StandardCharsets.UTF_8));
            if (!AccountReport.read(home.toFile()).codes().equals("Anisette -8001\nADI -43004\nMobileActivation -1"))
                throw new AssertionError("unexpected summary");
            Files.write(log, event.getBytes(StandardCharsets.UTF_8));
            if (!AccountReport.read(home.toFile()).codes().equals("AuthKit -22410")) throw new AssertionError();
            String background = prefix + "AKAuthenticationError -7097\n"
                    + prefix + "CryptoTokenKit -2\n" + prefix + "NSOSStatusErrorDomain -26276\n"
                    + prefix + "Unknown -7097\n" + prefix + "AKAuthenticationError -22410\n";
            Files.write(log, background.getBytes(StandardCharsets.UTF_8));
            AccountReport base = AccountReport.read(home.toFile());
            String initial = base.codes();
            if (!initial.equals("AuthKit -7097\nCryptoTokenKit -2\nNSOSStatus -26276"))
                throw new AssertionError("wrong background codes");
            AccountReport.Comparison comparison = new AccountReport.Comparison();
            if (comparison.compare(17, base) != null) throw new AssertionError();
            AccountReport.Changes same = comparison.compare(17, base);
            if (!same.added.isEmpty() || !same.repeated.isEmpty()) throw new AssertionError();
            Files.write(log, (background + event + event + prefix + "AKAuthenticationError -7097\n")
                    .getBytes(StandardCharsets.UTF_8));
            AccountReport now = AccountReport.read(home.toFile());
            for (int i = 0; i < 2; ++i) {
                AccountReport.Changes delta = comparison.compare(17, now);
                if (delta.added.size() != 1 || !delta.added.contains("AuthKit -22410")
                        || delta.repeated.size() != 1 || !delta.repeated.contains("AuthKit -7097"))
                    throw new AssertionError("wrong new or repeated labels");
            }
            if (comparison.compare(18, now) != null || comparison.compare(18, base) != null)
                throw new AssertionError("boot change or truncated log");
            Files.write(log, new byte[0]);
            AccountReport empty = AccountReport.read(home.toFile());
            if (!empty.codes().isEmpty() || comparison.compare(19, empty) != null
                    || comparison.compare(19, base).added.size() != 3) throw new AssertionError();
            Files.write(log, new byte[2097153]);
            Files.write(log, ("\n" + event).getBytes(StandardCharsets.UTF_8),
                    java.nio.file.StandardOpenOption.APPEND);
            AccountReport.Changes clipped = comparison.compare(19, AccountReport.read(home.toFile()));
            if (!clipped.limited || !clipped.added.contains("AuthKit -22410")) throw new AssertionError();
            System.out.println("Account report passed");
        } finally {
            Files.deleteIfExists(log);
            Files.deleteIfExists(previous);
            Files.deleteIfExists(home);
        }
    }
}
