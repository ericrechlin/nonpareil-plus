/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Set;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

/** Check that a bitmap skin accepted by the native parser also imports on Android. */
public final class CompactSkinBundleTest {
    public static void main(String[] args) throws Exception {
        Path host = Path.of(args[0]), work = Path.of(args[1]);
        Path stock = Path.of("nui/woodstock/21");
        Path files = Files.createTempDirectory(work, "compact-21-");
        File unpacked = CalculatorBundle.newTempDirectory(work.toFile());
        File archive = File.createTempFile("compact-", ".zip", work.toFile());
        try {
            try (ZipOutputStream out = new ZipOutputStream(Files.newOutputStream(archive.toPath()))) {
                for (File file : stock.toFile().listFiles()) {
                    String name = file.getName();
                    if (!name.equals("21.kml") && !name.endsWith(".png")) continue;
                    byte[] data = Files.readAllBytes(file.toPath());
                    if (name.equals("21.kml")) {
                        String kml = new String(data, StandardCharsets.ISO_8859_1);
                        String compact = kml.replace("\n\tmodel \"21\"", " MODEL \"21\"");
                        if (compact.equals(kml)) throw new AssertionError("Fixture no longer matches");
                        data = compact.getBytes(StandardCharsets.ISO_8859_1);
                    }
                    Files.write(files.resolve(name), data);
                    out.putNextEntry(new ZipEntry(name));
                    out.write(data);
                    out.closeEntry();
                }
            }
            int nativeStatus = new ProcessBuilder(host.resolve("np-skin-load").toString(),
                "build/all-calculators/21-adaptive/21.kml", files.resolve("21.kml").toString())
                .inheritIO().start().waitFor();
            if (nativeStatus != 0) throw new AssertionError("Native skin control failed");
            CalculatorBundle.Plan plan = CalculatorBundle.extract(archive, unpacked, Set.of("21"));
            if (!"21".equals(plan.model)) throw new IOException("Unexpected model " + plan.model);
        } finally {
            CalculatorBundle.deleteDirectory(unpacked);
            CalculatorBundle.deleteDirectory(files.toFile());
            Files.delete(archive.toPath());
        }
    }
}
