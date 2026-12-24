/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;

import android.app.Application;
import android.content.Intent;
import android.content.pm.*;
import android.content.res.*;
import java.io.File;
import java.nio.file.*;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.RuntimeEnvironment;
import org.robolectric.Shadows;
import org.robolectric.annotation.Config;
import org.robolectric.shadows.ShadowPackageManager;
import static org.junit.Assert.*;
import static org.junit.Assume.assumeTrue;

@RunWith(RobolectricTestRunner.class)
@Config(sdk=28)
public class FaceplatePacTest {
    @Test public void discoverOpenAndRemoveClassicApk() throws Exception {
        File apk = new File(System.getProperty("np.test.faceplateApk"));
        assumeTrue(apk.isFile());
        Application app = RuntimeEnvironment.getApplication();
        ShadowPackageManager store = Shadows.shadowOf(app.getPackageManager());
        String pkg = "org.nonpareil.plus.faceplates.classic";
        String model = "35";
        Path rom = Files.createDirectories(app.getFilesDir().toPath().resolve("calculators/35")).resolve("35.ncd");
        Files.copy(Paths.get(System.getProperty("np.test.payload"), "calculators/35/35.ncd"), rom);
        assertTrue(FaceplatePacs.packages(app).isEmpty());

        PackageInfo info = new PackageInfo();
        info.packageName = pkg;
        info.applicationInfo = new ApplicationInfo();
        info.applicationInfo.packageName = pkg;
        info.applicationInfo.sourceDir = apk.getAbsolutePath();
        info.applicationInfo.publicSourceDir = apk.getAbsolutePath();
        store.installPackage(info);
        AssetManager assets = AssetManager.class.getConstructor().newInstance();
        assertTrue((Integer) AssetManager.class.getMethod("addAssetPath",String.class)
                   .invoke(assets,apk.getAbsolutePath()) > 0);
        ShadowPackageManager.resources.put(pkg,new Resources(assets,app.getResources().getDisplayMetrics(),
                                                             app.getResources().getConfiguration()));
        ResolveInfo activity = new ResolveInfo();
        activity.activityInfo = new ActivityInfo();
        activity.activityInfo.name = "android.app.Activity";
        activity.activityInfo.packageName = pkg;
        activity.activityInfo.applicationInfo = info.applicationInfo;
        Intent action = new Intent(FaceplatePacs.ACTION);
        store.addResolveInfoForIntent(action,activity);
        FaceplatePacs installed = FaceplatePacs.discover(app, FaceplatePacs.packages(app));
        File kml = installed.get(model,"pac-classic");
        assertNotNull(kml);
        assertEquals("Classic Nonpareil",installed.title(model,"pac-classic"));
        long handle = MainActivity.openRom(kml.getPath(),rom.toString());
        assertTrue(handle != 0);
        try { assertEquals(316,MainActivity.width(handle)); } finally { MainActivity.close(handle); }
        store.removeResolveInfosForIntent(action,pkg);
        store.removePackage(pkg);
        FaceplatePacs removed = FaceplatePacs.discover(app, FaceplatePacs.packages(app));
        assertNull(removed.get(model,"pac-classic"));
        assertFalse(kml.exists());
    }
}
