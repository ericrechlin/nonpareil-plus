/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertSame;
import static org.junit.Assert.assertTrue;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Spinner;
import java.nio.file.DirectoryStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.time.Duration;
import java.util.concurrent.TimeUnit;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.Robolectric;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.Shadows;
import org.robolectric.android.controller.ActivityController;
import org.robolectric.annotation.Config;
import org.robolectric.shadows.ShadowChoreographer;
import org.robolectric.shadows.ShadowLooper;

@RunWith(RobolectricTestRunner.class)
@Config(sdk = 28)
public class ActivitySessionTest {
    private static final String MODEL = "org.nonpareil.plus.MODEL";
    private static final Path PAYLOAD = Paths.get(System.getProperty("np.test.payload"));
    private static final Path PRINTER = PAYLOAD.resolve("modules/82143a.mod");

    // Install a small subset of the standard payload before the real startup callback.
    static ActivityController<MainActivity> prepared(String... models) throws Exception {
        Intent intent = new Intent(Intent.ACTION_VIEW).putExtra(MODEL, models[0]);
        ActivityController<MainActivity> controller = Robolectric.buildActivity(MainActivity.class, intent);
        MainActivity activity = controller.get();
        Path files = activity.getFilesDir().toPath();
        for (String model : models) {
            String folder = "faceplates/" + model + "-adaptive";
            Path rom = Files.createDirectories(files.resolve("calculators").resolve(model));
            Files.copy(PAYLOAD.resolve("calculators").resolve(model).resolve(model + ".ncd"), rom.resolve(model + ".ncd"));
            Path local = Files.createDirectories(files.resolve(folder));
            try (DirectoryStream<Path> entries = Files.newDirectoryStream(PAYLOAD.resolve(folder))) {
                for (Path entry : entries) Files.copy(entry, local.resolve(entry.getFileName()));
            }
        }
        Files.copy(PAYLOAD.resolve("models.json"), files.resolve("models.json"));
        Files.createDirectories(files.resolve("pacs"));
        Files.createDirectories(files.resolve("programs"));
        Files.copy(PAYLOAD.resolve("programs/library.xml"), files.resolve("programs/library.xml"));
        // MainActivity.assetsReady() also wants the HP-41 overlays index; without it startup goes
        // the asynchronous "Preparing calculators" way and the tests read an unstarted activity.
        Files.createDirectories(files.resolve("overlays"));
        Files.copy(PAYLOAD.resolve("overlays/overlays.xml"), files.resolve("overlays/overlays.xml"));
        long stamp = activity.getPackageManager().getPackageInfo(activity.getPackageName(), 0).lastUpdateTime;
        activity.getPreferences(0).edit().putLong("assets/update", stamp).commit();
        return controller;
    }

    private static void fromFile(HP41Modules modules, int port) {
        Spinner choice = modules.choices[port - 1];
        choice.setSelection(choice.getCount() - 1);
    }

    private ActivityController<MainActivity> recreate(ActivityController<MainActivity> original) {
        Bundle state = new Bundle();
        Intent intent = original.get().getIntent();
        original.pause().saveInstanceState(state).stop().destroy();
        return Robolectric.buildActivity(MainActivity.class, intent).create(state).start().resume();
    }

    @Test public void recreationRetainsSelectedCalculatorAfterShortcut() throws Exception {
        ActivityController<MainActivity> first = prepared("41cx", "15c").create().start().resume();
        assertEquals("41cx", first.get().currentModel());
        first.get().openFromIntent(new Intent().putExtra(MODEL, "15c"));
        assertEquals("15c", first.get().currentModel());
        MainActivity restored = recreate(first).get();
        assertEquals("calculator restored from the task", "15c", restored.currentModel());
    }

    @Test public void documentResultRetainsItsModulePort() throws Exception {
        ActivityController<MainActivity> first = prepared("41cx").create().start().resume();
        HP41Modules modules = first.get().modules;
        modules.show();
        // The port's drop-down rests on its blank entry; From file... is its
        // last entry, and Load with it launches the document picker.
        fromFile(modules, 3);
        modules.load[2].performClick();
        assertEquals(3, modules.pendingPort);
        MainActivity restored = recreate(first).get();
        Intent result = new Intent().setData(Uri.fromFile(PRINTER.toFile()));
        restored.onActivityResult(112, Activity.RESULT_OK, result);
        String[] ports = MainActivity.modulePorts(restored.registerHandle());
        if (!ports[8].contains("82143A")) {
            // Control: the same document installs when the picker returns without recreation.
            restored.modules.show();
            fromFile(restored.modules, 3);
            restored.modules.load[2].performClick();
            restored.onActivityResult(112, Activity.RESULT_OK, result);
            String control = MainActivity.modulePorts(restored.registerHandle())[8];
            assertTrue("control installation: " + control, control.contains("82143A"));
        }
        assertTrue("port 3 after document result: " + ports[8], ports[8].contains("82143A"));
    }

    private String savedAlpha(Path kml, Path session) {
        long core = MainActivity.open(kml.toString());
        assertTrue(core != 0);
        try {
            assertTrue(MainActivity.state(core, session.toString(), false));
            return MainActivity.memoryAction(core, 7, 0, 0, null);
        } finally {
            MainActivity.close(core);
        }
    }

    @Test public void recoverableSessionSurvivesFailedStartupAndPause() throws Exception {
        ActivityController<MainActivity> controller = prepared("41cx");
        Path files = controller.get().getFilesDir().toPath();
        Path kml = files.resolve("faceplates/41cx-adaptive/41cx.kml");
        Path module = Files.copy(PRINTER, files.resolve("my-printer.mod"));
        Path session = files.resolve("41cx.nst");
        long core = MainActivity.open(kml.toString());
        assertTrue(core != 0);
        try {
            assertNull(MainActivity.moduleInstall(core, module.toString(), 1));
            MainActivity.pause(core, true);
            MainActivity.memoryAction(core, 5, 0, 0, "BENCH NOTES");
            assertEquals("BENCH NOTES", MainActivity.memoryAction(core, 7, 0, 0, null));
            assertTrue(MainActivity.state(core, session.toString(), true));
        } finally {
            MainActivity.close(core);
        }
        Path backup = Files.copy(session, files.resolve("original.nst"));
        Path offline = Files.move(module, files.resolve("offline.mod"));
        controller.create().start().resume().pause().stop().destroy();
        Files.move(offline, module);
        assertEquals("original still recovers", "BENCH NOTES", savedAlpha(kml, backup));
        assertEquals("autosave after failed restore", "BENCH NOTES", savedAlpha(kml, session));
    }

    private static KeyEvent key(int action, long pressed, long now, int code) {
        return new KeyEvent(pressed, now, action, code, 0);
    }

    private static View calculator(View view) {
        if (view.getClass().getSimpleName().equals("Calculator")) return view;
        for (int i = 0; view instanceof ViewGroup && i < ((ViewGroup) view).getChildCount(); i++) {
            View found = calculator(((ViewGroup) view).getChildAt(i));
            if (found != null) return found;
        }
        return null;
    }

    private static void store(MainActivity activity, String text) {
        for (int i = 0; i < 100; i++) MainActivity.tick(activity.registerHandle(), 0.02);   // it has started up
        for (String label : new String[]{"R0", "R00", "0", "00"}) {
            MainActivity.registerSet(activity.registerHandle(), 'R', label, text);
            if (holds(activity, text)) return;
        }
        throw new AssertionError(text + " did not go into a register: " + MainActivity.userRegisters(activity.registerHandle()));
    }
    private static boolean holds(MainActivity activity, String text) {
        return MainActivity.userRegisters(activity.registerHandle()).contains(text);
    }

    /** A state file of another calculator opens that calculator; nothing that either of them held is lost. */
    @Test public void openStateChangesToItsCalculator() throws Exception {
        MainActivity activity = prepared("25", "34c").create().start().resume().get();
        java.io.File files = activity.getFilesDir(), saved = new java.io.File(files, "carried.nst");
        store(activity, "12.5");
        assertTrue(MainActivity.state(activity.registerHandle(), saved.getPath(), true));
        store(activity, "77.25");                       // the HP-25 goes on after its file was saved
        activity.openFromIntent(new Intent().putExtra(MODEL, "34c"));
        store(activity, "3.75");
        activity.openState(saved);
        assertEquals("the file's calculator", "25", activity.currentModel());
        assertTrue("the file's register", holds(activity, "12.5"));
        assertTrue("the file itself stays", saved.isFile());
        java.io.File[] kept = files.listFiles((dir, name) -> name.startsWith("25-replaced-"));
        assertEquals("what the HP-25 held is a backup", 1, kept.length);
        activity.openState(kept[0]);
        assertTrue("the backup", holds(activity, "77.25"));
        activity.openFromIntent(new Intent().putExtra(MODEL, "34c"));
        assertTrue("the calculator that was open", holds(activity, "3.75"));
        // a damaged file of another calculator, and no state file at all: the open calculator stays as it is
        String text = new String(Files.readAllBytes(saved.toPath()), java.nio.charset.StandardCharsets.UTF_8);
        for (String bad : new String[]{text.substring(0, text.length() / 2), "no state"}) {
            Files.write(saved.toPath(), bad.getBytes(java.nio.charset.StandardCharsets.UTF_8));
            activity.openState(saved);
            assertEquals("34c", activity.currentModel());
            assertTrue("untouched", holds(activity, "3.75"));
        }
        // the name in the file can be any text: one outside the BMP, one cut inside a character (it is kept to 255 bytes)
        String smile = "\uD83D\uDE00", cut = "a".repeat(254);
        for (String[] name : new String[][]{{smile, smile}, {cut + "\u00e9", cut + "\uFFFD"}}) {
            String named = text.replaceFirst("ncd=\"[^\"]*\"", "ncd=\"" + name[0] + ".ncd\"");
            assertTrue("the name is in the file", named.contains(name[0]));
            Files.write(saved.toPath(), named.getBytes(java.nio.charset.StandardCharsets.UTF_8));
            assertEquals(name[1], MainActivity.stateFirmware(saved.getPath()));
            activity.openState(saved);
            assertEquals("34c", activity.currentModel());
            assertTrue("untouched", holds(activity, "3.75"));
        }
        assertEquals("no backup for a file that did not open", 1, files.listFiles((dir, name) -> name.startsWith("25-replaced-")).length);
    }

    /** A screen keyboard that is just opening hands a key's press back after its release; one may also keep a release. */
    @Test public void keyGoesUpWhateverTheInputMethodDoes() throws Exception {
        ShadowChoreographer.setPaused(true);   // frames come with the looper's clock: each frame of the app asks for the next
        ShadowChoreographer.setFrameDelay(Duration.ofMillis(15));
        MainActivity activity = prepared("75c", "15c").create().start().resume().visible().get();
        for (String model : new String[]{"75c", "15c"}) {
            activity.openFromIntent(new Intent().putExtra(MODEL, model));
            assertEquals(model, activity.currentModel());
            long core = activity.registerHandle();
            View window = activity.getWindow().getDecorView();
            ShadowLooper.idleMainLooper(100, TimeUnit.MILLISECONDS);
            window.measure(View.MeasureSpec.makeMeasureSpec(1080, View.MeasureSpec.EXACTLY),
                    View.MeasureSpec.makeMeasureSpec(2000, View.MeasureSpec.EXACTLY));
            window.layout(0, 0, 1080, 2000);   // a view without a size takes no focus
            View view = calculator(window);
            assertNotNull(model + " is shown", view);
            view.requestFocus();
            assertSame(model + " has the focus", view, window.findFocus());
            Shadows.shadowOf(activity).setCurrentFocus(view);   // Robolectric does not follow the window there
            assertTrue(model + " starts with no key down", MainActivity.inputsIdle(core));
            for (int code : new int[]{KeyEvent.KEYCODE_1, KeyEvent.KEYCODE_ENTER}) {
                // the input method hands the press back late, after the release (seen with a screen keyboard just opening)
                view.dispatchKeyEventPreIme(key(KeyEvent.ACTION_DOWN, 1000, 1000, code));
                view.dispatchKeyEventPreIme(key(KeyEvent.ACTION_UP, 1000, 1080, code));
                activity.dispatchKeyEvent(key(KeyEvent.ACTION_UP, 1000, 1080, code));
                activity.dispatchKeyEvent(key(KeyEvent.ACTION_DOWN, 1000, 1000, code));
                assertFalse(model + " a late press is still a press", MainActivity.inputsIdle(core));
                ShadowLooper.idleMainLooper(300, TimeUnit.MILLISECONDS);
                assertTrue(model + " press after its release", MainActivity.inputsIdle(core));
                // it keeps the release: only the view's look before the input method sees that
                view.dispatchKeyEventPreIme(key(KeyEvent.ACTION_DOWN, 2000, 2000, code));
                activity.dispatchKeyEvent(key(KeyEvent.ACTION_DOWN, 2000, 2000, code));
                assertFalse(model + " key down", MainActivity.inputsIdle(core));
                view.dispatchKeyEventPreIme(key(KeyEvent.ACTION_UP, 2000, 2080, code));
                ShadowLooper.idleMainLooper(300, TimeUnit.MILLISECONDS);
                assertTrue(model + " release kept by the input method", MainActivity.inputsIdle(core));
            }
            // pressed again before a late press has had its time: the second one stays down until its own release
            int five = KeyEvent.KEYCODE_5;
            view.dispatchKeyEventPreIme(key(KeyEvent.ACTION_UP, 2500, 2700, five));
            activity.dispatchKeyEvent(key(KeyEvent.ACTION_DOWN, 2500, 2500, five));
            activity.dispatchKeyEvent(key(KeyEvent.ACTION_DOWN, 2750, 2750, five));
            ShadowLooper.idleMainLooper(400, TimeUnit.MILLISECONDS);
            assertFalse(model + " second press of the same key", MainActivity.inputsIdle(core));
            view.dispatchKeyEventPreIme(key(KeyEvent.ACTION_UP, 2750, 2800, five));
            assertTrue(model + " its release", MainActivity.inputsIdle(core));
            // the view loses the focus with a key down
            view.dispatchKeyEventPreIme(key(KeyEvent.ACTION_DOWN, 3000, 3000, KeyEvent.KEYCODE_2));
            activity.dispatchKeyEvent(key(KeyEvent.ACTION_DOWN, 3000, 3000, KeyEvent.KEYCODE_2));
            assertFalse(model + " key down", MainActivity.inputsIdle(core));
            view.onWindowFocusChanged(false);
            assertTrue(model + " focus lost", MainActivity.inputsIdle(core));
            view.onWindowFocusChanged(true);
        }
    }
}
