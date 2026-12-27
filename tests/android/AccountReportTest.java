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
            String raw = prefix + "AKAnisetteErrorDomain -8001\n" + prefix + "AKAnisetteErrorDomain -8001\n"
                    + "akd: example@example.com\n" + prefix + "Unknown -12345\n"
                    + prefix + "NSOSStatusErrorDomain -25300 extra\n"
                    + prefix + "AKUnderlyingADIErrors -43004\n"
                    + prefix + "MobileActivationErrorDomain -1\n"
                    + prefix + "AToken -22410\n" + event.trim();
            Files.write(log, raw.getBytes(StandardCharsets.UTF_8));
            if (!AccountReport.read(home.toFile()).equals("Anisette -8001\nADI -43004\nMobileActivation -1"))
                throw new AssertionError("unexpected summary");
            Files.write(log, event.getBytes(StandardCharsets.UTF_8));
            if (!AccountReport.read(home.toFile()).equals("AuthKit -22410")) throw new AssertionError();
            String background = prefix + "AKAuthenticationError -7097\n"
                    + prefix + "CryptoTokenKit -2\n" + prefix + "NSOSStatusErrorDomain -26276\n"
                    + prefix + "Unknown -7097\n" + prefix + "AKAuthenticationError -22410\n";
            Files.write(log, background.getBytes(StandardCharsets.UTF_8));
            String initial = AccountReport.read(home.toFile());
            if (!initial.equals("AuthKit -7097\nCryptoTokenKit -2\nNSOSStatus -26276"))
                throw new AssertionError("wrong background codes");
            AccountReport.Comparison comparison = new AccountReport.Comparison();
            if (comparison.added(17, initial) != null || !comparison.added(17, initial).isEmpty())
                throw new AssertionError("unchanged baseline");
            Files.write(log, (background + event + event).getBytes(StandardCharsets.UTF_8));
            String updated = AccountReport.read(home.toFile());
            if (!comparison.added(17, updated).equals("AuthKit -22410")
                    || !comparison.added(17, updated).equals("AuthKit -22410"))
                throw new AssertionError("lost first check or included background codes");
            if (comparison.added(18, updated) != null || !comparison.added(18, initial).isEmpty())
                throw new AssertionError("boot change or truncated log");
            Files.write(log, new byte[0]);
            if (!AccountReport.read(home.toFile()).isEmpty()) throw new AssertionError();
            if (comparison.added(19, "") != null || !comparison.added(19, initial).equals(initial))
                throw new AssertionError("empty first check");
            System.out.println("Account report passed");
        } finally {
            Files.deleteIfExists(log);
            Files.deleteIfExists(previous);
            Files.deleteIfExists(home);
        }
    }
}
