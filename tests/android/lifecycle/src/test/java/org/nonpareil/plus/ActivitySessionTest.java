/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotEquals;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertSame;
import static org.junit.Assert.assertTrue;

import android.app.Activity;
import android.app.AlertDialog;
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
import org.robolectric.shadows.ShadowAlertDialog;
import org.robolectric.util.ReflectionHelpers;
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

    private static ActivityController<MainActivity> hp75(int devices) throws Exception {
        ActivityController<MainActivity> controller = prepared("75c");
        MainActivity a = controller.get();
        Path rom = Files.createDirectories(a.getFilesDir().toPath().resolve("calculators/75c/roms"));
        try (DirectoryStream<Path> entries = Files.newDirectoryStream(PAYLOAD.resolve("calculators/75c/roms"))) {
            for (Path entry : entries) Files.copy(entry, rom.resolve(entry.getFileName()));
        }
        a.getPreferences(0).edit().putInt("hp75/devices", devices).commit();
        controller.create().start().resume();
        run75(a);
        assertEquals(">", lcd75(a));
        return controller;
    }

    private static String lcd75(MainActivity a) {
        return new String(MainActivity.displayText(a.registerHandle()), java.nio.charset.StandardCharsets.UTF_8).trim();
    }

    private static void run75(MainActivity a) {
        for (int i = 0; i < 200; i++) MainActivity.tick(a.registerHandle(), 0.05);
    }

    private static void command75(MainActivity a, String line) {
        for (char key : (line + "\r").toCharArray()) {
            MainActivity.key(a.registerHandle(), key, true);
            MainActivity.key(a.registerHandle(), key, false);
        }
        run75(a);
    }

    private static void driveChoice(MainActivity a, String label) {
        driveChoice(a, 0, label);
    }

    private static void driveChoice(MainActivity a, int drive, String label) {
        ReflectionHelpers.callInstanceMethod(a, "hp75DriveDialog", ReflectionHelpers.ClassParameter.from(int.class, drive));
        chooseItem(label);
    }

    private static void chooseItem(String label) {
        AlertDialog dialog = ShadowAlertDialog.getLatestAlertDialog();
        android.widget.ListView list = dialog.getListView();
        for (int i = 0; i < list.getCount(); i++) {
            if (label.equals(list.getItemAtPosition(i))) {
                assertTrue(list.performItemClick(null, i, i));
                return;
            }
        }
        throw new AssertionError("Drive menu missing " + label);
    }

    @Test public void defaultDiscAfterEject() throws Exception {
        ShadowChoreographer.setPaused(true);
        ShadowChoreographer.setFrameDelay(Duration.ofMillis(15));
        ActivityController<MainActivity> controller = hp75(MainActivity.HP75_DISC);
        MainActivity a = controller.get();
        command75(a, "ASSIGN IO ':D1'");
        command75(a, "INITIALIZE ':D1'");
        command75(a, "10 DISP 42");
        command75(a, "NAME 'PROGA'");
        ReflectionHelpers.callInstanceMethod(a, "hp75HpilDialog");
        AlertDialog devices = ShadowAlertDialog.getLatestAlertDialog();
        assertTrue(devices.getListView().getItemAtPosition(0).toString().contains("0 files"));
        command75(a, "COPY 'PROGA' TO 'PROGA:D1'");
        Path disc = a.getFilesDir().toPath().resolve("hp75/HDRIVE1.DAT");
        byte[] image = Files.readAllBytes(disc);
        assertTrue(MainActivity.hp75CheckImage(disc.toString()).startsWith("1 file"));
        ShadowLooper.idleMainLooper(600, TimeUnit.MILLISECONDS);
        String row = devices.getListView().getItemAtPosition(0).toString();
        assertTrue(row, row.contains("1 file"));
        devices.dismiss();
        command75(a, "EDIT 'X'");
        command75(a, "PURGE 'PROGA'");
        driveChoice(a, "Eject");
        a = recreate(controller).get();
        assertEquals("", a.getPreferences(0).getString("hp75/disc1", null));
        driveChoice(a, "Mount default image");
        assertEquals(disc.toString(), a.getPreferences(0).getString("hp75/disc1", null));
        command75(a, "COPY 'PROGA:D1' TO 'PROGA'");
        command75(a, "RUN 'PROGA'");
        assertEquals("42", lcd75(a));
        Path copy = disc.resolveSibling("export.dat");
        a.onActivityResult(MainActivity.REQUEST_HP75_EXPORT, Activity.RESULT_OK, new Intent().setData(Uri.fromFile(copy.toFile())));
        org.junit.Assert.assertArrayEquals(image, Files.readAllBytes(copy));
    }

    @Test public void privateImageAfterEject() throws Exception {
        ActivityController<MainActivity> controller = hp75(MainActivity.HP75_DISC);
        MainActivity a = controller.get();
        command75(a, "ASSIGN IO ':D1'");
        command75(a, "INITIALIZE ':D1'");
        command75(a, "10 DISP 42");
        command75(a, "NAME 'PROGA'");
        command75(a, "COPY 'PROGA' TO 'PROGA:D1'");
        command75(a, "EDIT 'X'");
        command75(a, "PURGE 'PROGA'");
        Path source = a.getFilesDir().toPath().resolve("hp75/HDRIVE1.DAT");
        a.onActivityResult(MainActivity.REQUEST_HP75_MOUNT, Activity.RESULT_OK, new Intent().setData(Uri.fromFile(source.toFile())));
        String saved = a.getPreferences(0).getString("hp75/disc1", "");
        assertTrue(saved, saved.endsWith("/images/HDRIVE1.DAT"));
        driveChoice(a, "Eject");
        a = recreate(controller).get();
        driveChoice(a, 1, "Mount saved image…");
        chooseItem("HDRIVE1.DAT");
        assertEquals(saved, a.getPreferences(0).getString("hp75/disc2", ""));
        driveChoice(a, 1, "Eject");
        driveChoice(a, "Mount saved image…");
        chooseItem("HDRIVE1.DAT");
        command75(a, "COPY 'PROGA:D1' TO 'PROGA'");
        command75(a, "RUN 'PROGA'");
        assertEquals("42", lcd75(a));
    }

    @Test public void doslinkInputKeepsPrintedLines() throws Exception {
        MainActivity a = hp75(MainActivity.HP75_DOSLINK).get();
        command75(a, "ASSIGN IO ':DL'");
        command75(a, "PRINTER IS ':DL'");
        command75(a, "PRINT \"A\"");
        Path source = Files.write(a.getFilesDir().toPath().resolve("test.txt"), new byte[]{65,13,10});
        Path out = source.resolveSibling("hp75/doslink/EMU_OUT.DAT");
        assertEquals("A", new String(Files.readAllBytes(out)).trim());
        Intent picked = new Intent().setData(Uri.fromFile(source.toFile()));
        a.onActivityResult(MainActivity.REQUEST_HP75_DOS_IN, Activity.RESULT_OK, picked);
        command75(a, "PRINT \"B\"");
        a.onActivityResult(MainActivity.REQUEST_HP75_DOS_IN, Activity.RESULT_OK, picked);
        command75(a, "PRINT \"C\"");
        assertEquals("A\r\nB\r\nC", new String(Files.readAllBytes(out)).trim());
        MainActivity.hp75DoslinkClear(a.registerHandle());
        command75(a, "PRINT \"D\"");
        assertEquals("D", new String(Files.readAllBytes(out)).trim());
    }

    @Test public void rereadingLibraryDropsOldCardRows() throws Exception {
        MainActivity a = prepared("67").create().start().resume().get();
        Path dir = Files.createDirectories(a.getFilesDir().toPath().resolve("pacs/business"));
        Path source = PAYLOAD.getParent().getParent().resolve("pacs/cards-hp67-97-business");
        Files.copy(source.resolve("manifest.xml"), dir.resolve("manifest.xml"));
        CardLibrary library = ReflectionHelpers.getField(a, "cardLibrary");
        library.paneContent();
        android.widget.ListView list = ReflectionHelpers.getField(library, "paneList");
        assertTrue(list.performItemClick(null, 0, 0));
        CardLibrary.Entry old = (CardLibrary.Entry)list.getItemAtPosition(0);
        assertTrue(library.collections.contains(old.collection));
        library.read(); // the refresh after Capture
        assertFalse(library.collections.contains(old.collection));
        assertTrue("library must refresh after capture", list.getCount() > 0);
        if (list.getItemAtPosition(0) instanceof CardLibrary.Pac) assertTrue(list.performItemClick(null, 0, 0));
        for (int i = 0; i < list.getCount(); i++) {
            CardLibrary.Entry row = (CardLibrary.Entry)list.getItemAtPosition(i);
            assertTrue("preview would use a closed library", library.collections.contains(row.collection));
        }
    }

    @Test public void hp75ProgramPickedBeforeResume() throws Exception {
        ActivityController<MainActivity> c = hp75(MainActivity.HP75_DISC);
        MainActivity a = c.get();
        Path file = Files.write(a.getFilesDir().toPath().resolve("HELLO.bas"),
                "10 DISP 42\n20 END\n".getBytes(java.nio.charset.StandardCharsets.UTF_8));
        c.pause();
        a.onActivityResult(MainActivity.REQUEST_HP75_LOAD, Activity.RESULT_OK, new Intent().setData(Uri.fromFile(file.toFile())));
        c.resume();
        command75(a, "RUN 'HELLO'");
        assertEquals("42", lcd75(a));
    }

    @Test public void failedDoslinkInputKeepsFile() throws Exception {
        MainActivity a = hp75(MainActivity.HP75_DOSLINK).get();
        Path good = Files.write(a.getFilesDir().toPath().resolve("A.txt"), new byte[]{65,13,10});
        a.onActivityResult(MainActivity.REQUEST_HP75_DOS_IN, Activity.RESULT_OK, new Intent().setData(Uri.fromFile(good.toFile())));
        Path chosen = good.resolveSibling("hp75/doslink/EMU_IN.DAT");
        org.junit.Assert.assertArrayEquals(Files.readAllBytes(good), Files.readAllBytes(chosen));
        Uri bad = Uri.parse("content://test/B.txt");
        Shadows.shadowOf(a.getContentResolver()).registerInputStream(bad, new java.io.InputStream() {
            boolean first = true;
            @Override public int read() throws java.io.IOException {
                if (!first) throw new java.io.IOException("interrupted input");
                first = false;
                return 66;
            }
        });
        a.onActivityResult(MainActivity.REQUEST_HP75_DOS_IN, Activity.RESULT_OK, new Intent().setData(bad));
        assertEquals("A.txt", a.getPreferences(0).getString("hp75/dosin", null));
        org.junit.Assert.assertArrayEquals(Files.readAllBytes(good), Files.readAllBytes(chosen));
    }

    @Test public void hp75KeyboardLongCommit() throws Exception {
        ShadowChoreographer.setPaused(true);
        ShadowChoreographer.setFrameDelay(Duration.ofMillis(15));
        MainActivity a = hp75(MainActivity.HP75_DISC).get();
        View view = ReflectionHelpers.getField(a, "view");
        android.view.inputmethod.InputConnection keyboard = view.onCreateInputConnection(new android.view.inputmethod.EditorInfo());
        String text = "DISP 1" + String.join("", java.util.Collections.nCopies(29, "+1"));
        assertEquals(64, text.length());
        assertTrue(keyboard.commitText(text, 1));
        assertTrue(keyboard.performEditorAction(android.view.inputmethod.EditorInfo.IME_ACTION_DONE));
        for (int i = 0; i < 24; i++) {
            for (int k = 0; k < 10; k++) MainActivity.tick(a.registerHandle(), 0.05);
            ShadowLooper.idleMainLooper(20, TimeUnit.MILLISECONDS);
        }
        assertEquals("30", lcd75(a));
    }

    @Test public void pickerTimeStaysWithOldClock() throws Exception {
        ActivityController<MainActivity> c = prepared("41cx");
        MainActivity a = c.get();
        a.getPreferences(0).edit().putBoolean(MainActivity.HOST_CLOCK, false).commit();
        c.create().start().resume();
        java.io.File file = new java.io.File(a.getFilesDir(), "picked.nst");
        assertTrue(MainActivity.state(a.registerHandle(), file.getPath(), true));
        Intent data = new Intent().setData(Uri.fromFile(file));
        for (int result : new int[]{Activity.RESULT_CANCELED,Activity.RESULT_OK}) {
            c.pause();
            a.getPreferences(0).edit().putLong(TimeContinuity.WALL, System.currentTimeMillis() - 120000)
                    .putLong(TimeContinuity.REALTIME, android.os.SystemClock.elapsedRealtime() - 120000).commit();
            a.lastContinuity = null;
            a.onActivityResult(141, result, data);
            c.resume();
            if (result == Activity.RESULT_CANCELED)
                assertTrue(a.lastContinuity, a.lastContinuity != null && a.lastContinuity.startsWith("applied=120."));
            else assertNull("picker time went to the replacement", a.lastContinuity);
        }
    }

    private static void fromFile(HP41Modules modules, int port) {
        Spinner choice = modules.choices[port - 1];
        choice.setSelection(choice.getCount() - 1);
    }

    static ActivityController<MainActivity> recreate(ActivityController<MainActivity> original) {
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

    @Config(qualifiers = "land")
    @Test public void narrowStackFitsSignedExponent() throws Exception {
        ShadowChoreographer.setPaused(true);
        MainActivity a = prepared("25").create().start().resume().visible().get();
        for (int i = 0; i < 60; i++) MainActivity.tick(a.registerHandle(), 0.05);
        a.sidePane.open(MainActivity.PANE_STACK);
        StackRegisters stack = a.stackValues;
        String number = "-1.234567890E-99";
        // 30% of a 1600 px landscape phone at 280 dpi. Drag past both
        // layout changes with an edit, then return to the default width.
        boolean first = true;
        for (int width : new int[]{274, 460, 640, 274}) {
            int w = a.dp(width), h = a.dp(330);
            stack.measure(View.MeasureSpec.makeMeasureSpec(w, View.MeasureSpec.EXACTLY),
                    View.MeasureSpec.makeMeasureSpec(h, View.MeasureSpec.EXACTLY));
            stack.layout(0, 0, w, h);
            java.util.List<android.widget.EditText> values = ReflectionHelpers.getField(stack, "values");
            java.util.List<android.widget.Button> undo = ReflectionHelpers.getField(stack, "undos");
            android.widget.EditText top = values.get(0);
            if (width == 274) {
                int usable = top.getWidth() - top.getCompoundPaddingLeft() - top.getCompoundPaddingRight();
                android.graphics.Paint larger = new android.graphics.Paint(top.getPaint());
                larger.setTextSize(top.getTextSize() * 1.5f);
                assertTrue("usable stack width " + usable + " of " + w,
                        usable >= w - a.dp(41) && usable >= larger.measureText(number));
            } else {
                assertSame("wide row", top.getParent(), undo.get(0).getParent());
            }
            if (first) {
                assertEquals(View.GONE, undo.get(0).getVisibility());
                top.setText(number);
                first = false;
            }
            assertEquals(View.VISIBLE, undo.get(0).getVisibility());
            assertTrue(stack.hasEdits());
            assertEquals(number, top.getText().toString());
        }
        java.util.List<android.widget.Button> buttons = ReflectionHelpers.getField(stack, "undos");
        buttons.get(0).performClick();
        assertFalse(stack.hasEdits());
        assertEquals(View.GONE, buttons.get(0).getVisibility());
        java.util.List<android.widget.EditText> fields = ReflectionHelpers.getField(stack, "values");
        java.util.List<android.widget.Button> sets = ReflectionHelpers.getField(stack, "sets");
        fields.get(0).setText("123");
        sets.get(0).performClick();
        assertFalse(stack.hasEdits());
        assertEquals(View.GONE, buttons.get(0).getVisibility());
    }

    @Test public void sidePaneFollowsSelection() throws Exception {
        ActivityController<MainActivity> controller = prepared("41cv").create().start().resume();
        MainActivity a = controller.get();
        assertNull(MainActivity.moduleInstall(a.registerHandle(), PAYLOAD.resolve("modules/WAND.MOD").toString(), 1));
        a.modulesChanged();
        SidePane pane = a.sidePane;
        ViewGroup strip = (ViewGroup) pane.getChildAt(0);
        ViewGroup row = (ViewGroup) strip.getChildAt(0);
        for (int id : new int[]{MainActivity.PANE_STACK, MainActivity.PANE_MODULES, MainActivity.PANE_WAND}) {
            pane.open(id);
            int w = a.dp(160), h = a.dp(640);
            pane.measure(View.MeasureSpec.makeMeasureSpec(w, View.MeasureSpec.EXACTLY),
                    View.MeasureSpec.makeMeasureSpec(h, View.MeasureSpec.EXACTLY));
            pane.layout(0, 0, w, h);
            assertTrue(pane.showing(id));
            int index = 0;
            for (SidePane.Tool tool : pane.tools) {
                if (tool.id() == id) break;
                if (tool.available()) index++;
            }
            View tab = row.getChildAt(index);
            int left = tab.getLeft() - strip.getScrollX();
            assertTrue(tab.getContentDescription() + " at " + left + " in " + strip.getWidth(),
                    tab.getWidth() > 0 && left >= 0 && left + tab.getWidth() <= strip.getWidth());
        }
        controller.pause().stop().destroy();
    }

    private static void advanceWandClock() {
        // Let the paused choreographer process frames and delayed callbacks.
        // One four-second jump can leave the scan timer waiting behind a layout.
        for (int tick = 0; tick < 40; tick++) ShadowLooper.idleMainLooper(100, TimeUnit.MILLISECONDS);
    }

    @Test public void wandFollowsTheModule() throws Exception {
        ShadowChoreographer.setPaused(true);
        ShadowChoreographer.setFrameDelay(Duration.ofMillis(15));
        ActivityController<MainActivity> controller = prepared("41cv").create().start().resume().visible();
        MainActivity a = controller.get();
        long handle = a.registerHandle();
        String path = PAYLOAD.resolve("modules/WAND.MOD").toString();
        SidePane.Tool wand = null;
        for (SidePane.Tool t : a.sidePane.tools) if (t.id() == MainActivity.PANE_WAND) wand = t;
        assertNotNull(wand);
        assertFalse(wand.available());
        assertNull(MainActivity.moduleInstall(handle, path, 1));
        a.modulesChanged();
        assertTrue(wand.available());
        for (int i = 0; i < 60; i++) MainActivity.tick(handle, .05);
        assertFalse(a.sidePaneOpen());
        android.view.Menu menu = new android.widget.PopupMenu(a, a.sidePane).getMenu();
        a.populateMenu(menu, true);
        a.prepareMenu(menu);
        android.view.MenuItem item = menu.findItem(MainActivity.MENU_WAND);
        assertTrue(item.isVisible());
        a.onOptionsItemSelected(item);
        assertFalse(a.sidePaneOpen());
        assertTrue(a.wandPanel.isShown());
        assertEquals("full page starts with search", "Search, or type your own data",
                ((android.widget.TextView) a.wandPanel.getChildAt(0)).getText().toString());
        assertEquals("Wand...", item.getTitle().toString());
        a.onOptionsItemSelected(menu.findItem(27)); // Show calculator
        a.sidePane.open(wand.id());
        WandPanel panel = a.wandPanel;
        assertTrue(a.sidePane.showing(wand.id()));
        assertEquals(new String(MainActivity.displayText(handle), java.nio.charset.StandardCharsets.UTF_8),
                ((android.widget.TextView) panel.getChildAt(0)).getText().toString());
        assertFalse("empty field hides scan choices", panel.buttons.getVisibility() == View.VISIBLE);
        assertFalse(panel.compact.getVisibility() == View.VISIBLE);
        assertEquals("Search, or type your own data", ((android.widget.TextView) panel.getChildAt(1)).getText());
        assertEquals(panel.entry.getId(), panel.getChildAt(1).getLabelFor());
        String[] labels = {"Number", "ALPHA text", "Append to ALPHA"};
        for (int i = 0; i < labels.length; i++)
            assertEquals(labels[i], ((android.widget.Button) panel.buttons.getChildAt(i)).getText().toString());
        panel.entry.setText("avogadro");
        assertFalse(panel.buttons.getChildAt(0).isEnabled());
        assertEquals(3, panel.list.getCount());
        // Phone portrait, a short landscape pane and a tablet pane.
        for (int[] size : new int[][]{{120, 640}, {180, 640}, {280, 480}, {320, 480}, {360, 240}, {600, 800}}) {
            int w = a.dp(size[0]), h = a.dp(size[1]);
            panel.measure(View.MeasureSpec.makeMeasureSpec(w, View.MeasureSpec.EXACTLY),
                    View.MeasureSpec.makeMeasureSpec(h, View.MeasureSpec.EXACTLY));
            panel.layout(0, 0, w, h);
            assertEquals(a.dp(8), panel.getChildAt(0).getTop());
            assertTrue(panel.entry.getHeight() >= a.dp(48));
            assertTrue("Pane " + w + " x " + h + ", list " + panel.list.getHeight(),
                    panel.list.getHeight() >= a.dp(48));
            assertTrue(panel.list.getChildAt(0).getHeight() >= a.dp(48));
            ViewGroup buttons = panel.buttons;
            View compact = panel.compact;
            int top = panel.listArea.getTop();
            int entryWidth = panel.entry.getWidth();
            panel.entry.setText("");
            panel.measure(View.MeasureSpec.makeMeasureSpec(w, View.MeasureSpec.EXACTLY),
                    View.MeasureSpec.makeMeasureSpec(h, View.MeasureSpec.EXACTLY));
            panel.layout(0, 0, w, h);
            if (size[1] == 240) {
                assertEquals("short pane keeps a row visible", top, panel.listArea.getTop());
                assertTrue("empty field recovers the menu width", panel.entry.getWidth() > entryWidth);
            } else {
                assertTrue("empty field gives the tree more space", panel.listArea.getTop() < top);
            }
            assertFalse(buttons.getVisibility() == View.VISIBLE || compact.getVisibility() == View.VISIBLE);
            panel.entry.setText("avogadro");
            panel.measure(View.MeasureSpec.makeMeasureSpec(w, View.MeasureSpec.EXACTLY),
                    View.MeasureSpec.makeMeasureSpec(h, View.MeasureSpec.EXACTLY));
            panel.layout(0, 0, w, h);
            assertEquals(top, panel.listArea.getTop());
            if (size[0] < 280 || size[1] == 240 || (size[0] <= 320 && compact.getVisibility() == View.VISIBLE)) {
                assertEquals(View.GONE, buttons.getVisibility());
                assertEquals(View.VISIBLE, compact.getVisibility());
                assertTrue(compact.getHeight() >= a.dp(48));
                continue;
            }
            assertEquals(View.GONE, compact.getVisibility());
            assertEquals(View.VISIBLE, buttons.getVisibility());
            for (int i = 0; i < buttons.getChildCount(); i++) {
                assertTrue(buttons.getChildAt(i).getHeight() >= a.dp(48));
                assertTrue(buttons.getChildAt(i).getWidth() >= a.dp(48));
                android.widget.Button action = (android.widget.Button) buttons.getChildAt(i);
                assertTrue(action.getWidth() - action.getPaddingLeft() - action.getPaddingRight()
                        >= action.getPaint().measureText(action.getText().toString()));
            }
        }
        Runnable layout = () -> {
            int w = a.dp(320), h = a.dp(480);
            panel.measure(View.MeasureSpec.makeMeasureSpec(w, View.MeasureSpec.EXACTLY),
                    View.MeasureSpec.makeMeasureSpec(h, View.MeasureSpec.EXACTLY));
            panel.layout(0, 0, w, h);
        };
        panel.entry.setText("");
        layout.run();
        android.widget.ListAdapter catalog = panel.list.getAdapter();
        for (int i = 0; i < catalog.getCount(); i++)
            assertEquals("start collapsed", "0", ((String[]) catalog.getItem(i))[0]);
        assertEquals("My programs", ((String[]) catalog.getItem(0))[1]);
        panel.list.performItemClick(catalog.getView(0, null, panel.list), 0, 0);
        assertEquals("No programs in memory", ((String[]) catalog.getItem(1))[1]);
        assertFalse(catalog.isEnabled(1));
        Path card = a.getCacheDir().toPath().resolve("wand.raw");
        Files.write(card, new byte[]{(byte)0xc0, 0, (byte)0xf2, 0, 'P', 0x11, (byte)0xc0, 0, 0x0d});
        assertFalse("error".equals(MainActivity.cardRead41(handle, card.toString())[0]));
        a.cardChanged();
        assertEquals("XEQ \"P\"", ((String[]) catalog.getItem(1))[1]);
        assertEquals("GTO \"P\"", ((String[]) catalog.getItem(2))[1]);
        panel.entry.setText("Y");
        for (int i = 0; i < catalog.getCount(); i++)
            assertNotEquals("Numbers and keys", ((String[]) catalog.getItem(i))[1]);
        panel.entry.setText("Character 002");
        assertEquals("Character 002  LCD star", ((String[]) catalog.getItem(1))[2]);
        panel.entry.setText("");
        layout.run();
        assertEquals("XEQ \"P\"", ((String[]) catalog.getItem(1))[1]);
        int chars = 0;
        while (!"Characters".equals(((String[]) catalog.getItem(chars))[1])) chars++;
        panel.list.performItemClick(catalog.getView(chars, null, panel.list), chars, chars);
        layout.run();
        panel.list.setSelectionFromTop(42, 0);
        layout.run();
        assertEquals(42, panel.list.getFirstVisiblePosition());
        panel.entry.setText("7");
        layout.run();
        assertEquals("start a search at the top", 0, panel.list.getFirstVisiblePosition());
        panel.entry.setText("character");
        layout.run();
        panel.list.setSelectionFromTop(25, 0);
        layout.run();
        assertEquals(25, panel.list.getFirstVisiblePosition());
        panel.entry.setText("CHARACTER");
        layout.run();
        assertEquals("edited search starts at the top", 0, panel.list.getFirstVisiblePosition());
        panel.entry.setText("");
        layout.run();
        assertEquals("return to the original character", 42, panel.list.getFirstVisiblePosition());
        panel.entry.setText("avogadro");
        int width = a.dp(410), height = a.dp(89);
        panel.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY),
                View.MeasureSpec.makeMeasureSpec(height, View.MeasureSpec.EXACTLY));
        panel.layout(0, 0, width, height);
        View search = (View) panel.entry.getParent();
        assertTrue("landscape keyboard cuts off Scan as", search.getTop() + panel.compact.getBottom() <= height);
        assertEquals(View.VISIBLE, panel.compact.getVisibility());
        panel.entry.setText("123456789012345");
        int shortHeight = panel.list.getHeight();
        panel.buttons.getChildAt(1).performClick();
        panel.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY),
                View.MeasureSpec.makeMeasureSpec(height, View.MeasureSpec.EXACTLY));
        panel.layout(0, 0, width, height);
        android.widget.TextView overlay = ReflectionHelpers.getField(panel, "shortStatus");
        assertEquals(View.VISIBLE, overlay.getVisibility());
        assertEquals("Enter 1 to 14 HP-41 characters.", overlay.getText().toString());
        assertEquals(shortHeight, panel.list.getHeight());
        panel.entry.setText("wndd");
        assertEquals(View.GONE, overlay.getVisibility());
        assertEquals(4, panel.list.getCount()); // CAT 2, its module and two results
        panel.entry.setText("7");
        assertTrue(panel.buttons.getChildAt(0).isEnabled());
        int seven = 0;
        while (!"7".equals(((String[]) catalog.getItem(seven))[1])) seven++;
        View digit = catalog.getView(seven, null, panel.list);
        assertEquals("7", ((android.widget.TextView) digit).getText().toString());
        layout.run();
        android.widget.TextView feedback = ReflectionHelpers.getField(panel, "status");
        int top = panel.listArea.getTop();
        assertEquals(panel.getHeight() - panel.getPaddingBottom(), panel.listArea.getBottom());
        panel.list.performItemClick(digit, seven, seven);
        assertEquals("Scanned 7", feedback.getText().toString());
        assertEquals(View.ACCESSIBILITY_LIVE_REGION_POLITE, feedback.getAccessibilityLiveRegion());
        advanceWandClock();
        layout.run();
        assertEquals("Tap a key or function to scan it.", feedback.getText().toString());
        assertEquals(top, panel.listArea.getTop());
        panel.entry.setText("123456789012345");
        panel.buttons.getChildAt(1).performClick();
        advanceWandClock();
        assertEquals("Enter 1 to 14 HP-41 characters.", feedback.getText().toString());
        panel.entry.setText("7");
        assertEquals("Tap a key or function to scan it.", feedback.getText().toString());
        for (int i = 0; i < 60; i++) MainActivity.tick(handle, .05);
        String lcd = new String(MainActivity.displayText(handle), java.nio.charset.StandardCharsets.UTF_8).trim();
        assertTrue(lcd, lcd.startsWith("7"));
        panel.entry.setText("6.02214076E+23");
        assertNull(MainActivity.moduleRemoveChecked(handle, 1));
        a.modulesChanged();
        assertFalse(wand.available());
        assertFalse(a.sidePane.showing(wand.id()));
        assertNull(MainActivity.moduleInstall(handle, path, 2));
        a.modulesChanged();
        assertFalse(a.sidePane.showing(wand.id()));
        a.sidePane.open(wand.id());
        assertEquals("6.02214076E+23", a.wandPanel.entry.getText().toString());
        assertTrue(a.wandPanel.buttons.getChildAt(0).isEnabled());
        controller.pause().stop().destroy();
    }

    @Test public void newSessionQuestionExpiresOnRestoreWithTheSameHandle() throws Exception {
        ShadowChoreographer.setPaused(true);
        ShadowChoreographer.setFrameDelay(Duration.ofMillis(15));
        MainActivity a = prepared("41cv").create().start().resume().visible().get();
        long h = a.registerHandle();
        MainActivity.pause(h, true);
        MainActivity.memoryAction(h, 5, 0, 0, "NOTES");
        java.io.File original = new java.io.File(a.getFilesDir(), "original.nst");
        assertTrue(MainActivity.state(h, original.getPath(), true));
        a.newSessionDialog();
        AlertDialog old = ShadowAlertDialog.getLatestAlertDialog();
        a.openState(original);
        assertEquals(h, a.registerHandle());
        assertFalse("question survived replacing the session", old.isShowing());
        old.getButton(AlertDialog.BUTTON_POSITIVE).performClick();
        ShadowLooper.idleMainLooper(200, TimeUnit.MILLISECONDS);
        assertEquals("NOTES", MainActivity.memoryAction(h, 7, 0, 0, null));
    }

    @Test public void blankCardAsksBeforeErasingProgram() throws Exception {
        ShadowChoreographer.setPaused(true);
        MainActivity a = prepared("65").create().start().resume().visible().get();
        long h = a.registerHandle();
        for (int i = 0; i < 20; i++) MainActivity.tick(h, 0.05);
        Path program = a.getCacheDir().toPath().resolve("seed.prog");
        Files.write(program, "PROG 2\n84\n24\n".getBytes());
        assertTrue(MainActivity.card(h, program.toString(), 0));
        long revision = MainActivity.cardRevision(h);
        Uri blank = Uri.parse("content://test/empty.prog");
        Shadows.shadowOf(a.getContentResolver()).registerInputStream(blank, new java.io.ByteArrayInputStream("PROG 0\n".getBytes()));
        a.onActivityResult(100, Activity.RESULT_OK, new Intent().setData(blank));
        assertEquals("blank file replaced the card before confirmation", revision, MainActivity.cardRevision(h));
        AlertDialog question = ShadowAlertDialog.getLatestAlertDialog();
        assertTrue(question.isShowing());
        assertEquals("Erase program", question.getButton(AlertDialog.BUTTON_POSITIVE).getText().toString());
        String warning = Shadows.shadowOf(question).getMessage().toString();
        assertTrue(warning, warning.contains("RUN") && warning.contains("erase") && warning.contains("W/PRGM") && warning.contains("record"));
        assertTrue(question.getButton(AlertDialog.BUTTON_NEGATIVE).hasFocus());
        question.getButton(AlertDialog.BUTTON_NEGATIVE).performClick();
        ShadowLooper.idleMainLooper(200, TimeUnit.MILLISECONDS);
        a.onOptionsItemSelected(new org.robolectric.fakes.RoboMenuItem(7)); // Remove card
        assertEquals(0, MainActivity.cardRevision(h));
        a.onOptionsItemSelected(new org.robolectric.fakes.RoboMenuItem(7)); // Insert blank
        question = ShadowAlertDialog.getLatestAlertDialog();
        assertTrue(question.isShowing());
        assertEquals(0, MainActivity.cardRevision(h));
        question.getButton(AlertDialog.BUTTON_POSITIVE).performClick();
        ShadowLooper.idleMainLooper(200, TimeUnit.MILLISECONDS);
        assertTrue(MainActivity.card(h, program.toString(), 2));
        assertEquals("PROG 0\n", new String(Files.readAllBytes(program)));
    }

    private void eraseSteps(String model) throws Exception {
        ShadowChoreographer.setPaused(true);
        MainActivity a = prepared(model).create().start().resume().visible().get();
        long h = a.registerHandle();
        for (int i = 0; i < 40; i++) MainActivity.tick(h, 0.05);
        Path program = PAYLOAD.getParent().getParent().resolve("pacs/cards-hp67-97-business/BD-19A.xml");
        assertTrue(MainActivity.card(h, program.toString(), 0));
        for (int i = 0; i < 180; i++) MainActivity.tick(h, 0.05);
        Path blank = a.getCacheDir().toPath().resolve("empty.xml");
        String track = "<magcard version=\"1.0\" word-size=\"28\" word-count=\"34\"><word>3100000</word>";
        for (int i = 0; i < 33; i++) track += "<word>0</word>";
        Files.write(blank, (track + "</magcard>").getBytes());
        a.confirmCard(blank.toString(), () -> org.junit.Assert.fail("Card inserted without permission"));
        AlertDialog question = ShadowAlertDialog.getLatestAlertDialog();
        assertEquals("Erase steps", question.getButton(AlertDialog.BUTTON_POSITIVE).getText().toString());
        assertTrue(question.getButton(AlertDialog.BUTTON_NEGATIVE).hasFocus());
        question.getButton(AlertDialog.BUTTON_NEGATIVE).performClick();
    }

    @Test public void blankTrack67() throws Exception { eraseSteps("67"); }
    @Test public void blankTrack97() throws Exception { eraseSteps("97"); }

    @Test public void revokedCardAccessLeavesCalculatorIntact() throws Exception {
        MainActivity a = prepared("41cv").create().start().resume().get();
        MainActivity.pause(a.registerHandle(), true);
        MainActivity.memoryAction(a.registerHandle(), 5, 0, 0, "KEEP");
        Uri bad = Uri.parse("content://test/program.raw");
        Shadows.shadowOf(a.getContentResolver()).registerInputStream(bad, new java.io.InputStream() {
            @Override public int read() { throw new SecurityException("revoked"); }
        });
        a.onActivityResult(113, Activity.RESULT_OK, new Intent().setData(bad));
        assertTrue(ShadowAlertDialog.getLatestAlertDialog().isShowing());
        assertEquals("KEEP", MainActivity.memoryAction(a.registerHandle(), 7, 0, 0, null));
    }

    @Test public void readCardWarnsBeforePickingEvenWithoutAReader() throws Exception {
        ShadowChoreographer.setPaused(true);
        ShadowChoreographer.setFrameDelay(Duration.ofMillis(15));
        MainActivity a = prepared("41cv").create().start().resume().visible().get();
        long h = a.registerHandle();
        for (int i = 0; i < 40; i++) MainActivity.tick(h, 0.05);
        a.readCard41();
        Intent picker = Shadows.shadowOf(a).getNextStartedActivity();
        assertNotNull("empty memory should go straight to the picker", picker);
        assertEquals(Intent.ACTION_OPEN_DOCUMENT, picker.getAction());
        Path raw = a.getCacheDir().toPath().resolve("first.raw");
        Files.write(raw, new byte[]{(byte)0xc0, 0, (byte)0xf2, 0, 'P', 0x11, (byte)0xc0, 0, 0x0d});
        assertFalse("error".equals(MainActivity.cardRead41(h, raw.toString())[0]));
        a.readCard41();
        assertNull("picker opened without warning", Shadows.shadowOf(a).getNextStartedActivity());
        AlertDialog question = ShadowAlertDialog.getLatestAlertDialog();
        String warning = Shadows.shadowOf(question).getMessage().toString();
        assertTrue(warning, warning.contains("no END") && warning.contains("GTO . ."));
        assertTrue(question.getButton(AlertDialog.BUTTON_NEGATIVE).hasFocus());
        question.getButton(AlertDialog.BUTTON_NEGATIVE).performClick();
        ShadowLooper.idleMainLooper(200, TimeUnit.MILLISECONDS);
        assertNull(Shadows.shadowOf(a).getNextStartedActivity());
        a.readCard41();
        ShadowAlertDialog.getLatestAlertDialog().getButton(AlertDialog.BUTTON_POSITIVE).performClick();
        ShadowLooper.idleMainLooper(200, TimeUnit.MILLISECONDS);
        assertEquals(Intent.ACTION_OPEN_DOCUMENT, Shadows.shadowOf(a).getNextStartedActivity().getAction());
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

    @Test public void failedQuietSaveRetriesWithNoMoreInput() throws Exception {
        MainActivity a = prepared("41cv").create().start().resume().get();
        Path files = a.getFilesDir().toPath(), session = Files.createDirectory(files.resolve("41cv.nst"));
        MainActivity.pause(a.registerHandle(), true);
        MainActivity.memoryAction(a.registerHandle(), 5, 0, 0, "QUIET");
        QuietSave quiet = ReflectionHelpers.getField(a, "quiet");
        String shown = new String(MainActivity.displayText(a.registerHandle()), java.nio.charset.StandardCharsets.UTF_8);
        quiet.due(0, a.registerHandle(), shown);
        quiet.input(0);
        long second = 1000000000L;
        ReflectionHelpers.callInstanceMethod(a, "saveQuietly", ReflectionHelpers.ClassParameter.from(long.class, second));
        assertTrue((Boolean) ReflectionHelpers.getField(a, "quietFailed"));
        Files.delete(session);
        assertFalse("retry delayed", quiet.due(2 * second, a.registerHandle(), shown));
        assertTrue("idle work retried", quiet.due(12 * second, a.registerHandle(), shown));
        ReflectionHelpers.callInstanceMethod(a, "saveQuietly", ReflectionHelpers.ClassParameter.from(long.class, 12 * second));
        assertEquals("QUIET", savedAlpha(files.resolve("faceplates/41cv-adaptive/41cv.kml"), session));
    }

    @Test public void failedBackSaveCanExportRetryOrLeave() throws Exception {
        ShadowChoreographer.setPaused(true);
        ShadowChoreographer.setFrameDelay(Duration.ofMillis(15));
        ActivityController<MainActivity> controller = prepared("41cv").create().start().resume().visible();
        MainActivity a = controller.get();
        Path files = a.getFilesDir().toPath(), session = files.resolve("41cv.nst");
        Path kml = files.resolve("faceplates/41cv-adaptive/41cv.kml");
        MainActivity.pause(a.registerHandle(), true);
        MainActivity.memoryAction(a.registerHandle(), 5, 0, 0, "NOTES");
        Files.createDirectory(session); // force the atomic rename to fail
        a.onBackPressed();
        assertFalse("Back finished despite save failure", a.isFinishing());
        AlertDialog question = ShadowAlertDialog.getLatestAlertDialog();
        assertEquals("Leave without saving", question.getButton(AlertDialog.BUTTON_NEGATIVE).getText());
        question.getButton(AlertDialog.BUTTON_NEUTRAL).performClick();
        ShadowLooper.idleMainLooper(200, TimeUnit.MILLISECONDS);
        assertEquals(Intent.ACTION_CREATE_DOCUMENT, Shadows.shadowOf(a).getNextStartedActivity().getAction());
        Path copy = files.resolve("copy.nst");
        a.onActivityResult(140, Activity.RESULT_OK, new Intent().setData(Uri.fromFile(copy.toFile())));
        assertEquals("NOTES", savedAlpha(kml, copy));
        a.onBackPressed();
        assertFalse(a.isFinishing());
        Files.delete(session);
        ShadowAlertDialog.getLatestAlertDialog().getButton(AlertDialog.BUTTON_POSITIVE).performClick();
        ShadowLooper.idleMainLooper(200, TimeUnit.MILLISECONDS);
        assertTrue(a.isFinishing());
        assertEquals("NOTES", savedAlpha(kml, session));
    }

    @Test public void failedHomeSaveWarnsAtNextStart() throws Exception {
        ShadowChoreographer.setPaused(true);
        ShadowChoreographer.setFrameDelay(Duration.ofMillis(15));
        ActivityController<MainActivity> controller = prepared("41cv").create().start().resume().visible();
        MainActivity a = controller.get();
        Path session = Files.createDirectory(a.getFilesDir().toPath().resolve("41cv.nst"));
        controller.pause().resume();
        AlertDialog live = ShadowAlertDialog.getLatestAlertDialog();
        assertNotNull("no warning on return", live);
        assertTrue(Shadows.shadowOf(live).getMessage().toString().contains("save failed"));
        live.dismiss();
        controller.pause().stop().destroy();
        Files.delete(session);
        MainActivity next = Robolectric.buildActivity(MainActivity.class, a.getIntent()).create().start().resume().visible().get();
        AlertDialog warning = ShadowAlertDialog.getLatestAlertDialog();
        assertNotNull("no notice of failed Home save", warning);
        assertTrue(Shadows.shadowOf(warning).getMessage().toString().contains("HP-41CV"));
        Files.createDirectory(session);
        next.onBackPressed();
        ShadowAlertDialog.getLatestAlertDialog().getButton(AlertDialog.BUTTON_NEGATIVE).performClick();
        ShadowLooper.idleMainLooper(200, TimeUnit.MILLISECONDS);
        assertTrue(next.isFinishing());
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

    @Test public void autosaveKeepsUnexpectedBytesEvenWithIdenticalDateAndSize() throws Exception {
        ActivityController<MainActivity> c = prepared("41cv").create().start().resume();
        MainActivity a = c.get();
        Path slot = a.getFilesDir().toPath().resolve("41cv.nst");
        c.pause().resume();
        java.nio.file.attribute.FileTime stamp = Files.getLastModifiedTime(slot);
        byte[] other = Files.readAllBytes(slot);
        other[0] = '!';
        Files.write(slot, other);
        Files.setLastModifiedTime(slot, stamp);
        c.pause().resume();
        java.io.File[] kept = StateBackups.list(a.getFilesDir(), "41cv");
        assertEquals("unexpected autosave overwritten", 1, kept.length);
        org.junit.Assert.assertArrayEquals(other, Files.readAllBytes(kept[0].toPath()));
        c.pause();
        assertEquals("own save backed up again", 1, StateBackups.list(a.getFilesDir(), "41cv").length);
    }

    @Test public void refusedManualStateSurvivesNextSave() throws Exception {
        MainActivity a = prepared("41cx").create().start().resume().get();
        Path files = a.getFilesDir().toPath(), module = Files.copy(PRINTER, files.resolve("user.mod"));
        long h = a.registerHandle();
        assertNull(MainActivity.moduleInstall(h, module.toString(), 1));
        MainActivity.pause(h, true);
        MainActivity.memoryAction(h, 5, 0, 0, "KEEP");
        a.onOptionsItemSelected(new org.robolectric.fakes.RoboMenuItem(2));
        Path manual = files.resolve("saved-states/41cx.nst");
        byte[] original = Files.readAllBytes(manual);
        assertNull(MainActivity.moduleRemoveChecked(h, 1));
        Path offline = Files.move(module, files.resolve("offline.mod"));
        a.onOptionsItemSelected(new org.robolectric.fakes.RoboMenuItem(3));
        assertTrue(ShadowAlertDialog.getLatestAlertDialog().isShowing());
        ShadowAlertDialog.getLatestAlertDialog().dismiss();
        MainActivity.memoryAction(h, 5, 0, 0, "NEW");
        a.onOptionsItemSelected(new org.robolectric.fakes.RoboMenuItem(2));
        Files.move(offline, module);
        java.io.File[] kept = StateBackups.list(a.getFilesDir(), "41cx");
        assertEquals("missing refused manual save", 1, kept.length);
        org.junit.Assert.assertArrayEquals(original, Files.readAllBytes(kept[0].toPath()));
        assertEquals("KEEP", savedAlpha(files.resolve("faceplates/41cx-adaptive/41cx.kml"), kept[0].toPath()));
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

    private static java.io.File[] backups(MainActivity activity, String model) {
        return activity.getFilesDir().listFiles((dir, name) -> name.startsWith(model + "-replaced-"));
    }

    @Test public void openStateKeepsCardLabelWithoutKeyPress() throws Exception {
        ActivityController<MainActivity> controller = prepared("67").create().start().resume();
        MainActivity a = controller.get();
        long h = a.registerHandle();
        java.io.File original = new java.io.File(a.getFilesDir(), "original.nst");
        assertTrue(MainActivity.state(h, original.toString(), true));
        long library = MainActivity.libraryOpen(PAYLOAD.getParent().getParent()
                .resolve("pacs/cards-hp67-97-business/manifest.xml").toString());
        assertTrue(library != 0);
        try {
            assertTrue(MainActivity.libraryShow(h, library, 0));
        } finally {
            MainActivity.libraryClose(library);
        }
        byte[][] fields = new byte[6][0];
        fields[0] = "Saved title".getBytes(java.nio.charset.StandardCharsets.UTF_8);
        assertTrue(MainActivity.cardLetter(h, fields));
        assertEquals("Saved title", MainActivity.cardSlot(h)[0]);
        controller.pause();
        a.openState(original);
        controller.resume().pause();
        java.io.File[] copies = backups(a, "67");
        assertEquals("Open state must keep the labelled card", 1, copies.length);
        assertTrue(MainActivity.state(h, copies[0].getPath(), false));
        assertEquals("Saved title", MainActivity.cardSlot(h)[0]);
    }

    /** A state file of the calculator in front: what it held is a backup, also when no key was pressed since it came back. */
    @Test public void openStateKeepsTheCalculatorInFront() throws Exception {
        ActivityController<MainActivity> controller = prepared("25", "34c").create().start().resume();
        MainActivity activity = controller.get();
        java.io.File files = activity.getFilesDir(), saved = new java.io.File(files, "carried.nst");
        for (int i = 0; i < 100; i++) MainActivity.tick(activity.registerHandle(), 0.02);
        assertTrue(MainActivity.state(activity.registerHandle(), saved.getPath(), true));
        activity.openState(saved);
        assertEquals("a new calculator makes no backup", 0, backups(activity, "25").length);
        java.io.File second = new java.io.File(files, "second.nst");
        store(activity, "22.5");
        assertTrue(MainActivity.state(activity.registerHandle(), second.getPath(), true));
        store(activity, "12.5");
        assertTrue(MainActivity.state(activity.registerHandle(), saved.getPath(), true));
        store(activity, "77.25");
        activity.openFromIntent(new Intent().putExtra(MODEL, "34c"));
        activity.openFromIntent(new Intent().putExtra(MODEL, "25"));   // it comes back, and no key is pressed
        assertTrue(holds(activity, "77.25"));
        for (int i = 0; i < 5; i++) {   // backups of a clock that was ahead
            java.io.File ahead = StateBackups.ofOpenState(files, "25");
            Files.copy(saved.toPath(), ahead.toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING);
            assertTrue(ahead.setLastModified(System.currentTimeMillis() + 1000L * 86400 * 365));
        }
        java.io.File aside = new java.io.File(files, "25-saved-1.nst");   // what Start fresh set aside
        Files.copy(saved.toPath(), aside.toPath());
        activity.openState(saved);
        assertTrue("the file's register", holds(activity, "12.5"));
        controller.pause().resume();
        java.io.File[] kept = backups(activity, "25");
        assertEquals(5, kept.length);
        java.io.File made = null;
        for (java.io.File file : kept) if (file.lastModified() < System.currentTimeMillis() + 1000L * 86400) made = file;
        assertNotNull("what the HP-25 held is no backup", made);
        assertTrue("set aside before", aside.isFile());
        for (int i = 0; i < 7; i++) activity.openState(saved);
        assertTrue("the same file again pushes it out", made.isFile());
        activity.openState(second);
        assertTrue(holds(activity, "22.5"));
        controller.pause().resume();
        assertTrue("clock rollback lost the first replacement", made.isFile());
        activity.openState(saved);
        controller.pause().resume();
        // no state, or no room for the backup: nothing changes
        Files.write(saved.toPath(), "no state".getBytes(java.nio.charset.StandardCharsets.UTF_8));
        activity.openState(saved);
        assertTrue("untouched", holds(activity, "12.5"));
        assertEquals("no backup for a file that did not open", 5, backups(activity, "25").length);
        java.io.File outside = java.io.File.createTempFile("carried", ".nst");
        Files.copy(made.toPath(), outside.toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING);
        if (files.setWritable(false) && !files.canWrite()) {
            activity.openState(outside);
            assertTrue("opened without a backup", holds(activity, "12.5"));
        }
        assertTrue(files.setWritable(true));
        activity.openState(outside);
        assertTrue("the backup", holds(activity, "77.25"));
        assertTrue(outside.delete());
    }

    @Test public void openOldestBackupWaitsForSuccessfulSaveAndKeepsSource() throws Exception {
        ActivityController<MainActivity> controller = prepared("25").create().start().resume();
        MainActivity a = controller.get();
        java.io.File files = a.getFilesDir(), oldest = null;
        for (int i = 0; i < 5; i++) {
            store(a, (11 + i) + ".5");
            java.io.File file = StateBackups.ofOpenState(files, "25");
            assertTrue(MainActivity.state(a.registerHandle(), file.getPath(), true));
            assertTrue(file.setLastModified(1600000000000L + i * 60000));
            if (i == 0) oldest = file;
        }
        store(a, "77.25");
        a.openState(oldest);
        assertTrue(holds(a, "11.5"));
        assertTrue("source removed while opening", oldest.isFile());
        assertEquals(6, backups(a, "25").length);
        Path blocked = Files.createDirectory(files.toPath().resolve("25.nst"));
        controller.pause().resume();
        assertEquals("no pruning on failed save", 6, backups(a, "25").length);
        Files.delete(blocked);
        controller.pause();
        assertTrue(oldest.isFile());
        assertEquals(5, backups(a, "25").length);
        assertTrue(MainActivity.state(a.registerHandle(), blocked.toString(), false));
        assertTrue("the new state was stored", holds(a, "11.5"));
        assertTrue(MainActivity.state(a.registerHandle(), StateBackups.list(files, "25")[0].getPath(), false));
        assertTrue("previous work", holds(a, "77.25"));
    }

    /** A DM41 dump or a V41 configuration takes the place of what the HP-41 holds: that is a backup too. */
    @Test public void importDumpKeepsTheCalculatorInFront() throws Exception { imported(105, ".d41"); }
    @Test public void importV41KeepsTheCalculatorInFront() throws Exception { imported(107, ".lod"); }
    private void imported(int request, String kind) throws Exception {
        MainActivity activity = prepared("41cx").create().start().resume().get();
        java.io.File dump = java.io.File.createTempFile("front", kind), bad = java.io.File.createTempFile("bad", kind);
        store(activity, "12.5");
        assertTrue(request == 105 ? MainActivity.dump(activity.registerHandle(), dump.getPath(), true)
            : MainActivity.lod(activity.registerHandle(), dump.getPath(), true));
        Files.write(bad.toPath(), "no import".getBytes(java.nio.charset.StandardCharsets.UTF_8));
        store(activity, "77.25");
        activity.onActivityResult(request, Activity.RESULT_OK, new Intent().setData(Uri.fromFile(bad)));
        assertTrue("untouched", holds(activity, "77.25"));
        assertEquals("no backup for a file that cannot be read", 0, backups(activity, "41cx").length);
        activity.onActivityResult(request, Activity.RESULT_OK, new Intent().setData(Uri.fromFile(dump)));
        assertTrue("the file's register, " + kind, holds(activity, "12.5"));
        java.io.File[] kept = backups(activity, "41cx");
        assertEquals("what the HP-41CX held is a backup", 1, kept.length);
        activity.openState(kept[0]);
        assertTrue("the backup", holds(activity, "77.25"));
        assertTrue(dump.delete() && bad.delete());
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
        java.io.File[] backups = files.listFiles((dir, name) -> name.startsWith("25-replaced-"));
        assertEquals("opening the backup kept what the HP-25 held then", 2, backups.length);
        java.io.File second = backups[0].equals(kept[0]) ? backups[1] : backups[0];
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
        assertEquals("no backup for a file that did not open", 2, files.listFiles((dir, name) -> name.startsWith("25-replaced-")).length);
        assertEquals("nor of the calculator in front", 0, files.listFiles((dir, name) -> name.startsWith("34c-replaced-")).length);
        activity.openState(second);
        assertTrue("the second backup", holds(activity, "12.5"));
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
