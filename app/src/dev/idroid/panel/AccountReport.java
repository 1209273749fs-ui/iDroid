// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.io.File;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.channels.SeekableByteChannel;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.StandardOpenOption;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.LinkedHashSet;
import java.util.Set;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/** On-demand Duo account diagnostics. No previous boot, raw log excerpts or account data. */
final class AccountReport {
    private static final int LIMIT = 2 * 1024 * 1024;
    private static final Pattern SECURITY_CRASH = Pattern.compile(
            "ikernel: pid [0-9]+ \\(/usr/libexec/securityd, host [0-9]+\\) ended without notice: host signal 11");
    boolean securityCrash;
    // Stable order shared with StoreConnection in kernel/account_report.h.
    private static final String[] TARGETS = {
            "未知",
            "xpc.amsaccountsd", "amsaccountsd", "appstored", "itunesstored", "itunescloud",
            "itunescloudd", "jetpackassetd", "amsengagementd", "akd", "adid",
            "accountsd", "appleaccountd", "securityd", "trustd", "ctkd",
            "apsd", "mobileactivationd", "installd", "storekitd", "AppStoreDaemon",
            "StoreKitService", "AppleMediaServices", "networkd", "nsurlsessiond", "lsd",
            "appinstallcoordinationd", "usernotificationsd", "tccd", "gamed", "familycircled",
            "askpermissiond", "frauddefensed", "devicecheckd", "ind", "ndoagent",
            "CommCenter", "CoreTelephony", "managedconfiguration", "profiled", "mdmclient",
            "managedsettingsagent", "ScreenTimeAgent", "duetexpertd", "bookassetd", "mobileassetd",
            "CoreAnalytics", "analyticsd", "fairplayd", "lskdd", "nfcd", "atc", "名称被隐藏", "服务未收录", "原厂索引未匹配",
    };
    private static final String[] REASONS = {"连接失效", "找不到服务", "访问受限", "查找失败", "连接中断"};
    private static final Pattern CONNECTION = Pattern.compile(
            "ikernel: store ipc (AppStore|appstored|itunesstored|amsaccountsd|itunescloudd|amsengagementd|jetpackassetd) ([0-4]) ([0-9]{1,2}|[123][0-9]{4})");

    private void connection(String line, long offset) {
        Matcher m = CONNECTION.matcher(line);
        if (!m.matches()) return;
        int target = Integer.parseInt(m.group(3));
        String name;
        if (target < TARGETS.length) name = TARGETS[target];
        else if (target < 10000 || target % 10000 == 0) return;
        else name = (target >= 30000 ? "裁剪任务 #" : target >= 20000 ? "仅原厂有接口 #" : "当前有接口 #")
                + (target % 10000);
        String label = "连接记录 " + m.group(1) + " → " + name + " · "
                + REASONS[Integer.parseInt(m.group(2))];
        last.put(label, offset);
    }

    // See kernel/store_trace.h. These are independent observations, not
    // a claim that a connection belongs to a specific request or host.
    private static final Pattern STEP = Pattern.compile("ikernel: store step ([1-8]) ([1-9])");
    private static final String[] SOURCES = {"", "AppStore", "appstored", "amsaccountsd",
            "itunesstored", "jetpackassetd", "itunescloudd", "amsengagementd", "akd"};
    private final int[] steps = new int[SOURCES.length];

    private void step(String line) {
        Matcher m = STEP.matcher(line);
        if (!m.matches()) return;
        int id = Integer.parseInt(m.group(1)), event = Integer.parseInt(m.group(2));
        if (event <= 2 && (id == 1 || id == 8)) return;
        if (event == 9 && id != 5) return;
        steps[id] |= 1 << event;
    }

    private String activity() {
        StringBuilder text = new StringBuilder();
        for (int i = 1; i < steps.length; i++) {
            int bits = steps[i];
            if (bits == 0) continue;
            if (text.length() == 0) text.append("\n近期活动（各连接合计）");
            text.append("\n").append(SOURCES[i]);
            if ((bits & 6) == 6) text.append(" 与商店互发");
            else if ((bits & 2) != 0) text.append(" 商店发往此处");
            else if ((bits & 4) != 0) text.append(" 发往商店");
            if ((bits & 512) != 0) text.append(" 已提示换用TCP");
            if ((bits & 32) != 0) text.append(" TCP443收到数据");
            else if ((bits & 16) != 0) text.append(" TCP443已连接");
            else if ((bits & 8) != 0) text.append(" TCP443发起");
            if ((bits & 64) != 0) text.append(" 有连接失败");
            if ((bits & 128) != 0) text.append(" UDP443尝试");
            if ((bits & 256) != 0) text.append(" connectx参数不支持");
        }
        return text.length() == 0 ? "" : text.append("\n").toString();
    }

    String storeCodes() {
        StringBuilder out = new StringBuilder(activity());
        for (String label : last.keySet()) {
            if (label.startsWith("连接记录 ")) out.append("\n").append(label.substring(5));
        }
        for (String label : last.keySet()) {
            if (label.startsWith("商店页面 ")) out.append("\n").append(label);
        }
        for (String label : last.keySet()) {
            if (label.startsWith("商店服务 ")) out.append("\n").append(label);
        }
        return out.toString();
    }

    private static final Pattern EVENT = Pattern.compile(
            "ikernel: account error in (akd|adid|appleaccountd|accountsd|mobileactivationd"
            + "|amsaccountsd|appstored|itunesstored|jetpackassetd|AppStore|itunescloudd|amsengagementd): "
            + "([a-zA-Z0-9._-]{1,64}) (-?[0-9]{1,5})");

    // Only return fixed labels and known error numbers. A guest can write arbitrary
    // stderr, so never display the line, an arbitrary domain or a user-supplied number.
    private static String known(String domain, String code) {
        switch (domain + " " + code) {
            case "NSCocoaErrorDomain 4097": case "NSCocoaErrorDomain 4099":
                return "服务连接异常 " + code;
            case "AMSErrorDomain 100": case "AMSErrorDomain 301": case "AMSErrorDomain 305":
            case "AMSErrorDomain 409": case "AMSErrorDomain 500": case "AMSErrorDomain 501":
                return "AMS " + code;
            case "ASDErrorDomain 500": case "ASDErrorDomain 509": case "ASDErrorDomain 530":
                return "ASD " + code;
            case "SKErrorDomain 7": case "SKErrorDomain 8": return "StoreKit " + code;
        }
        if (domain.equals("NSURLErrorDomain")) {
            switch (code) {
                case "-1011": case "-1012": case "-1013": return "URL " + code;
                case "-1001": return "连接超时 " + code;
                case "-1003": case "-1006": return "找不到主机 " + code;
                case "-1004": case "-1005": return "连接失败或中断 " + code;
                case "-1009": return "网络离线 " + code;
                case "-1200": case "-1201": case "-1202": case "-1203": case "-1204":
                    return "安全连接失败 " + code;
                default: return null;
            }
        }
        switch (code) {
            case "-1": return domain.contains("MobileActivation") ? "MobileActivation -1" : null;
            case "-2": case "-3": return domain.contains("CryptoTokenKit") ? "CryptoTokenKit " + code : null;
            case "-25300": case "-26275": case "-26276":
                return domain.contains("NSOSStatus") ? "NSOSStatus " + code : null;
            case "-7097":
                return domain.equals("AKAuthenticationError") ? "AuthKit -7097" : null;
            case "-45059": case "-43004":
                return domain.contains("AKUnderlyingADIErrors") ? "ADI " + code : null;
            case "-8001": case "-8004": case "-8007": case "-8025":
                return domain.contains("AKAnisetteError") ? "Anisette " + code : null;
            case "-22410":
                return domain.contains("AKAuthenticationServerError") ? "AuthKit -22410" : null;
            default: return null;
        }
    }

    // Only fixed labels and byte offsets survive a read, never log text.
    private final Map<String, Long> last = new LinkedHashMap<>();
    private long size;
    String codes() { return String.join("\n", last.keySet()); }

    static final class Changes {
        final Set<String> added = new LinkedHashSet<>();
        final Set<String> repeated = new LinkedHashSet<>();
        boolean limited;
    }

    static final class Comparison {
        private int boot;
        private AccountReport first;

        // Run on the UI thread. Compare complete lines written after the
        // original check, even when older lines fall outside the tail.
        Changes compare(int generation, AccountReport current) {
            if (first == null || generation != boot || current.size < first.size) {
                boot = generation;
                first = current;
                return null;
            }
            Changes changes = new Changes();
            changes.limited = current.size - first.size >= LIMIT || first.size > LIMIT;
            for (Map.Entry<String, Long> e : current.last.entrySet()) {
                if (e.getValue() < first.size) continue;
                (first.last.containsKey(e.getKey()) ? changes.repeated : changes.added).add(e.getKey());
            }
            return changes;
        }
    }

    static AccountReport read(File home) throws IOException {
        File file = new File(home, "ikernel.log");
        if (!Files.isRegularFile(file.toPath(), LinkOption.NOFOLLOW_LINKS)) throw new IOException();
        AccountReport results = new AccountReport();
        try (SeekableByteChannel in = Files.newByteChannel(file.toPath(),
                StandardOpenOption.READ, LinkOption.NOFOLLOW_LINKS)) {
            long size = in.size();
            results.size = size;
            int n = (int) Math.min(size, LIMIT);
            byte[] tail = new byte[n];
            in.position(size - n);
            ByteBuffer bytes = ByteBuffer.wrap(tail);
            while (bytes.hasRemaining()) if (in.read(bytes) <= 0) throw new IOException();
            int start = size > n ? -1 : 0;
            for (int i = 0; i < n; ++i) {
                if (tail[i] != '\n') continue;
                if (start >= 0 && i - start <= 160 && tail[start] == 'i') {
                    String line = new String(tail, start, i - start, StandardCharsets.US_ASCII);
                    if (SECURITY_CRASH.matcher(line).matches()) results.securityCrash = true;
                    if (line.startsWith("ikernel: store step ")) results.step(line);
                    if (line.startsWith("ikernel: store ipc ")) results.connection(line, size - n + start);
                    Matcher m = EVENT.matcher(line);
                    if (m.matches()) {
                        String entry = known(m.group(2), m.group(3));
                        if (entry != null) {
                            switch (m.group(1)) {
                                case "AppStore":
                                    entry = "商店页面 " + entry;
                                    break;
                                case "itunescloudd": case "amsengagementd":
                                case "amsaccountsd": case "appstored": case "itunesstored": case "jetpackassetd":
                                    entry = "商店服务 " + entry;
                                    break;
                            }
                        }
                        if (entry != null) results.last.put(entry, size - n + start);
                    }
                }
                start = i + 1;
            }
        }
        return results;
    }
}
