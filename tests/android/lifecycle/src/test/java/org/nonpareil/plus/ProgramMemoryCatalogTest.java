/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

import static org.junit.Assert.*;
import static org.robolectric.shadows.ShadowAlertDialog.getLatestAlertDialog;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.EditText;
import android.widget.ListView;
import android.widget.PopupMenu;
import android.widget.Spinner;
import android.widget.ListPopupWindow;
import android.widget.PopupWindow;
import org.robolectric.shadows.ShadowApplication;
import org.robolectric.shadows.ShadowListPopupWindow;
import android.view.KeyEvent;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.Arrays;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.annotation.Config;

@RunWith(RobolectricTestRunner.class)
@Config(sdk = 28)
public class ProgramMemoryCatalogTest {
    private static <T extends View> T control(View root, Class<T> type, String label) {
        if (type.isInstance(root) && (label == null || label.contentEquals(((Button)root).getText())))
            return type.cast(root);
        if (root instanceof ViewGroup) {
            ViewGroup group = (ViewGroup)root;
            for (int i = 0; i < group.getChildCount(); i++) {
                T found = control(group.getChildAt(i), type, label);
                if (found != null) return found;
            }
        }
        return null;
    }

    private static void click(ListView list, int index) {
        assertTrue(list.performItemClick(list.getAdapter().getView(index, null, list), index, index));
    }

    // Listing... items: Edit as text, Import..., Export..., [Export all... on the HP-41,] Copy, Paste.
    private static final int EDIT = 0, IMPORT = 1, EXPORT = 2;

    private static void menu(View pane, int index) {
        control(pane, Button.class, "Listing...").performClick();
        click(getLatestAlertDialog().getListView(), index);
    }

    private static void export(View pane) {
        menu(pane, EXPORT);
        click(getLatestAlertDialog().getListView(), 0);   // Listing (.txt), the first file type offered
    }

    private static void accept(String value) {
        AlertDialog dialog = getLatestAlertDialog();
        EditText input = control(dialog.getWindow().getDecorView(), EditText.class, null);
        if (value != null) input.setText(value);
        dialog.getButton(AlertDialog.BUTTON_POSITIVE).performClick();
        assertFalse("Apply refused: " + input.getError(), dialog.isShowing());
    }

    private static Spinner instructionPicker(View root) {
        if (root instanceof Spinner && "Instruction".equals(root.getContentDescription())) return (Spinner)root;
        if (root instanceof ViewGroup) {
            ViewGroup group=(ViewGroup)root;
            for(int i=0;i<group.getChildCount();i++){
                Spinner picker=instructionPicker(group.getChildAt(i));
                if(picker!=null)return picker;
            }
        }
        return null;
    }

    private static void shortcut(View pane, int key) {
        assertTrue(pane.dispatchKeyEvent(new KeyEvent(0,0,KeyEvent.ACTION_DOWN,key,0,KeyEvent.META_CTRL_ON)));
    }

    // Activity recreation drains the main looper. A frame must not post its successor at the same time.
    private static void useFrameClock() {
        org.robolectric.shadows.ShadowChoreographer.setPaused(true);
        org.robolectric.shadows.ShadowChoreographer.setFrameDelay(java.time.Duration.ofMillis(15));
    }

    private static void settle() {
        org.robolectric.shadows.ShadowLooper.idleMainLooper(200, java.util.concurrent.TimeUnit.MILLISECONDS);
    }

    @Test public void programWindowFollowsCalculator() throws Exception {
        useFrameClock();
        MainActivity a = ActivitySessionTest.prepared("15c", "41cx", "35", "12c").create().start().resume().visible().get();
        a.programMemory.show();
        AlertDialog old = getLatestAlertDialog();
        assertTrue(old.isShowing());
        a.onNewIntent(a.calculatorIntent("41cx"));
        settle();
        assertEquals("41cx", a.currentModel());
        AlertDialog now = org.robolectric.util.ReflectionHelpers.getField(a.programMemory, "dialog");
        assertTrue("program memory should follow the calculator", now != null && now.isShowing());
        assertFalse(old.isShowing());
        a.onNewIntent(a.calculatorIntent("35"));
        settle();
        assertEquals("35", a.currentModel());
        assertFalse(now.isShowing());
        a.onNewIntent(a.calculatorIntent("12c"));
        settle();
        assertEquals("12c", a.currentModel());
        now = org.robolectric.util.ReflectionHelpers.getField(a.programMemory, "dialog");
        assertFalse("closed tool reopened", now != null && now.isShowing());
    }

    @Test public void openStateAsksBeforeRebindingProgramPane() throws Exception {
        useFrameClock();
        MainActivity a = ActivitySessionTest.prepared("25c", "25", "35").create().start().resume().visible().get();
        for (int i = 0; i < 80; i++) MainActivity.tick(a.registerHandle(), 0.05);
        Path saved = a.getFilesDir().toPath().resolve("saved.nst");
        assertTrue(MainActivity.state(a.registerHandle(), saved.toString(), true));
        a.getPreferences(0).edit().putBoolean(MainActivity.SIDE_PANE, true)
                .putInt(MainActivity.SIDE_PANE_TOOL, MainActivity.PANE_PROGRAMS).commit();
        a.applySidePane();
        View pane = org.robolectric.util.ReflectionHelpers.getField(a, "sidePane");
        menu(pane, EDIT);
        accept("model: 25c\n01  07\n02  13 00\n");
        assertNotNull(a.programMemory.saveDraft());
        a.openState(saved.toFile());
        getLatestAlertDialog().getButton(AlertDialog.BUTTON_NEUTRAL).performClick();
        settle();
        assertNotNull("Cancel must retain edits", a.programMemory.saveDraft());
        a.openState(saved.toFile());
        getLatestAlertDialog().getButton(AlertDialog.BUTTON_NEGATIVE).performClick();
        settle();
        assertTrue(a.sidePaneShowing(MainActivity.PANE_PROGRAMS));
        assertNull(a.programMemory.saveDraft());
        a.onNewIntent(a.calculatorIntent("25"));
        settle();
        assertTrue(a.sidePaneShowing(MainActivity.PANE_PROGRAMS));
        a.onNewIntent(a.calculatorIntent("35"));
        settle();
        assertFalse("no unrelated tool should open", a.sidePaneOpen());
    }

    private static void boardKey(long handle, int code, int ticks) {
        MainActivity.key(handle, code, true);
        for (int i = 0; i < ticks; ++i) MainActivity.tick(handle, 0.01);
        MainActivity.key(handle, code, false);
        for (int i = 0; i < 45; ++i) MainActivity.tick(handle, 0.01);
    }

    @Test public void boardSwitchPreservesDrafts() throws Exception {
        useFrameClock();
        org.robolectric.android.controller.ActivityController<MainActivity> controller =
                ActivitySessionTest.prepared("25");
        String firmware = "calculators/25/25-lp.ncd";
        Files.copy(Paths.get(System.getProperty("np.test.payload"), firmware),
                controller.get().getFilesDir().toPath().resolve(firmware));
        MainActivity a = controller.create().start().resume().visible().get();
        long h = a.registerHandle();
        assertTrue(MainActivity.firmwareSelect(h, "25-lp"));
        for (int i = 0; i < 250; i++) MainActivity.tick(h, 0.01);
        // CLx is Backspace on the HP-25. Clear the power-up message first.
        boardKey(h, '\b', 18);
        boardKey(h, '\b', 18);
        org.robolectric.util.ReflectionHelpers.callInstanceMethod(a, "refreshActiveModel");
        menu(a.programMemory.paneContent(), EDIT);
        AlertDialog input = getLatestAlertDialog();
        control(input.getWindow().getDecorView(), EditText.class, null).setText("UNFINISHED");
        MainActivity.pause(h, false);
        boardKey(h, '1', 390);
        String menu = new String(MainActivity.displayText(h), StandardCharsets.UTF_8);
        assertTrue("LP firmware menu: " + menu, menu.contains("25E LP"));
        boardKey(h, '+', 18);
        String choice = new String(MainActivity.displayText(h), StandardCharsets.UTF_8);
        assertTrue("LP firmware selection: " + choice, choice.contains("27E LP"));
        boardKey(h, 13, 20);
        for (int i = 0; i < 400; i++) MainActivity.tick(h, 0.01);
        assertEquals(menu + " -> " + choice + " -> " + new String(MainActivity.displayText(h), StandardCharsets.UTF_8), "27", a.toolModel());
        org.robolectric.util.ReflectionHelpers.callInstanceMethod(a, "refreshActiveModel");
        AlertDialog draft = getLatestAlertDialog();
        EditText listing = control(draft.getWindow().getDecorView(), EditText.class, null);
        assertTrue(draft.isShowing());
        assertEquals("UNFINISHED", listing.getText().toString());
        assertNull(listing.getKeyListener());
    }

    private static void editableFields(View view, java.util.List<EditText> fields) {
        if (view instanceof EditText) fields.add((EditText)view);
        if (view instanceof ViewGroup) {
            ViewGroup group = (ViewGroup)view;
            for (int i = 0; i < group.getChildCount(); ++i) editableFields(group.getChildAt(i), fields);
        }
    }

    @Test public void inspectorKeepsAddressAndWordTogether() throws Exception {
        useFrameClock();
        MainActivity a = ActivitySessionTest.prepared("15c", "35").create().start().resume().visible().get();
        for (int i = 0; i < 100; ++i) MainActivity.tick(a.registerHandle(), 0.05);
        DebuggerListing listing = new DebuggerListing(a, false);
        listing.refresh(a.registerHandle());
        org.robolectric.util.ReflectionHelpers.callInstanceMethod(listing, "inspect");
        AlertDialog inspect = getLatestAlertDialog();
        java.util.List<EditText> inputs = new java.util.ArrayList<>();
        editableFields(inspect.getWindow().getDecorView(), inputs);
        assertTrue(inputs.size() >= 2);
        inputs.get(0).setText("002A");
        java.util.Set<String> names = new java.util.LinkedHashSet<>();
        org.robolectric.util.ReflectionHelpers.callInstanceMethod(a.dialogs, "collectEdits",
                org.robolectric.util.ReflectionHelpers.ClassParameter.from(java.util.Set.class, names));
        assertTrue("an address on its own is just navigation", names.isEmpty());
        inputs.get(1).setText("123");
        a.modulesChanged();
        a.onNewIntent(a.calculatorIntent("35"));
        AlertDialog question = getLatestAlertDialog();
        assertNotSame("shortcut silently discarded the inspector", inspect, question);
        String message = ((android.widget.TextView) question.findViewById(android.R.id.message)).getText().toString();
        assertTrue(message, message.contains("Inspect execution and memory"));
        question.getButton(AlertDialog.BUTTON_NEUTRAL).performClick();
        settle();
        assertEquals("15c", a.currentModel());
        assertTrue(inspect.isShowing());
        assertEquals("002A", inputs.get(0).getText().toString());
        assertEquals("123", inputs.get(1).getText().toString());
        a.onNewIntent(a.calculatorIntent("35"));
        getLatestAlertDialog().getButton(AlertDialog.BUTTON_NEGATIVE).performClick();
        settle();
        assertFalse(inspect.isShowing());
        assertEquals("35", a.currentModel());
        assertFalse(a.dialogs.current(inspect));
    }

    @Test public void allToolDraftsSurviveRefreshAndCancel() throws Exception {
        useFrameClock();
        MainActivity a = ActivitySessionTest.prepared("15c", "35").create().start().resume().visible().get();
        for (int i = 0; i < 100; ++i) MainActivity.tick(a.registerHandle(), 0.05);
        Path saved = a.getFilesDir().toPath().resolve("drafts.nst");
        assertTrue(MainActivity.state(a.registerHandle(), saved.toString(), true));
        a.getPreferences(0).edit().putBoolean(MainActivity.SIDE_PANE, true)
                .putInt(MainActivity.SIDE_PANE_TOOL, MainActivity.PANE_STACK).commit();
        a.applySidePane();
        assertTrue(a.sidePaneShowing(MainActivity.PANE_STACK));
        java.util.List<EditText> fields = org.robolectric.util.ReflectionHelpers.getField(a.stackValues, "values");
        EditText top = fields.get(0);
        top.setText("123");
        a.registerEditor.refresh();
        a.registerEditor.rows.values().iterator().next().draft = "456";
        menu(a.programMemory.paneContent(), EDIT);
        AlertDialog listing = getLatestAlertDialog();
        EditText text = control(listing.getWindow().getDecorView(), EditText.class, null);
        text.setText("UNFINISHED");
        String[] expected = {"Stack and registers", "Internal Debugger registers", "Program Memory"};
        a.modulesChanged();
        settle();
        for (boolean restore : new boolean[]{true, false}) {
            if (restore) a.openState(saved.toFile());
            else a.onNewIntent(a.calculatorIntent("35"));
            AlertDialog prompt = getLatestAlertDialog();
            assertNotSame(listing, prompt);
            String message = ((android.widget.TextView) prompt.findViewById(android.R.id.message)).getText().toString();
            for (String name : expected) assertTrue("missing " + name + " in " + message, message.contains(name));
            prompt.getButton(AlertDialog.BUTTON_NEUTRAL).performClick();
            settle();
            assertEquals("15c", a.currentModel());
            assertEquals("123", top.getText().toString());
            assertEquals("456", a.registerEditor.rows.values().iterator().next().draft);
            assertTrue(listing.isShowing());
            assertEquals("UNFINISHED", text.getText().toString());
        }
        a.openState(saved.toFile());
        getLatestAlertDialog().getButton(AlertDialog.BUTTON_NEGATIVE).performClick();
        settle();
        assertTrue(a.sidePaneShowing(MainActivity.PANE_STACK));
        assertFalse(listing.isShowing());
        assertFalse(a.registerEditor.dirty());
        fields = org.robolectric.util.ReflectionHelpers.getField(a.stackValues, "values");
        assertNotEquals("123", fields.get(0).getText().toString());
    }

    private static AlertDialog discardOnly(String editor) {
        settle();
        AlertDialog prompt = getLatestAlertDialog();
        String message = ((android.widget.TextView) prompt.findViewById(android.R.id.message)).getText().toString();
        Button apply = prompt.getButton(AlertDialog.BUTTON_POSITIVE);
        assertFalse("Apply would be erased: " + message, apply != null && apply.isShown());
        assertTrue(message, message.contains(editor));
        assertEquals("Discard edits", prompt.getButton(AlertDialog.BUTTON_NEGATIVE).getText().toString());
        Button cancel = prompt.getButton(AlertDialog.BUTTON_NEUTRAL);
        assertEquals("Cancel", cancel.getText().toString());
        assertTrue("Cancel should have focus", cancel.hasFocus());
        return prompt;
    }

    private static void clearWithProgramDraft(boolean firmware) throws Exception {
        useFrameClock();
        org.robolectric.android.controller.ActivityController<MainActivity> controller = ActivitySessionTest.prepared("15c");
        String file = "calculators/15c/15c-ce.ncd";
        Files.copy(Paths.get(System.getProperty("np.test.payload"), file),
                controller.get().getFilesDir().toPath().resolve(file));
        MainActivity a = controller.create().start().resume().visible().get();
        for (int i = 0; i < 80; i++) MainActivity.tick(a.registerHandle(), 0.05);
        a.getPreferences(0).edit().putBoolean(MainActivity.SIDE_PANE, true)
                .putInt(MainActivity.SIDE_PANE_TOOL, MainActivity.PANE_PROGRAMS).commit();
        a.applySidePane();
        settle();
        View pane = org.robolectric.util.ReflectionHelpers.getField(a, "sidePane");
        Spinner choices = instructionPicker(pane);
        for (int i = 1; i < choices.getCount(); i++)
            if (choices.getItemAtPosition(i).toString().matches("^0?7:.*")) choices.setSelection(i);
        control(pane, Button.class, "Insert step").performClick();
        assertTrue("insert step 7", a.programMemory.canApply());
        for (boolean discard : new boolean[]{false, true}) {
            if (firmware) {
                a.onOptionsItemSelected(new org.robolectric.fakes.RoboMenuItem(56));
                assertEquals("15c-ce", MainActivity.firmwareName(a.registerHandle(), 1));
                click(getLatestAlertDialog().getListView(), 1);
                getLatestAlertDialog().getButton(AlertDialog.BUTTON_POSITIVE).performClick(); // Switch
            } else a.onOptionsItemSelected(new org.robolectric.fakes.RoboMenuItem(MainActivity.MENU_FACTORY_RESET));
            discardOnly("Program Memory").getButton(discard ? AlertDialog.BUTTON_NEGATIVE : AlertDialog.BUTTON_NEUTRAL).performClick();
            settle();
            if (!discard) {
                assertEquals("15c", MainActivity.firmwareCurrent(a.registerHandle()));
                assertTrue("Cancel keeps step 7", a.programMemory.canApply());
            } else if (!firmware) {
                getLatestAlertDialog().getButton(AlertDialog.BUTTON_POSITIVE).performClick(); // Factory reset
                settle();
            }
        }
        assertFalse("confirmed clear left an edit", a.programMemory.hasEdits());
        assertEquals(firmware ? "15c-ce" : "15c", MainActivity.firmwareCurrent(a.registerHandle()));
    }

    @Test public void closingTypedListingKeepsTextUntilAnswered() throws Exception {
        useFrameClock();
        MainActivity a = ActivitySessionTest.prepared("25c").create().start().resume().visible().get();
        for (int i = 0; i < 80; i++) MainActivity.tick(a.registerHandle(), 0.05);
        View pane = a.programMemory.paneContent();
        menu(pane, EDIT);
        AlertDialog editor = getLatestAlertDialog();
        EditText text = control(editor.getWindow().getDecorView(), EditText.class, null);
        String raw = "01  incomplete line\n";  // Two spaces mark 01 as a step number, not a key code.
        text.setText(raw);
        editor.cancel();  // Back
        settle();
        AlertDialog question = getLatestAlertDialog();
        assertTrue("Back lost the listing", question != editor && editor.isShowing() && question.isShowing());
        assertEquals("Discard edits", question.getButton(AlertDialog.BUTTON_NEGATIVE).getText().toString());
        assertTrue(question.getButton(AlertDialog.BUTTON_NEUTRAL).hasFocus());
        question.getButton(AlertDialog.BUTTON_NEUTRAL).performClick();
        settle();
        assertEquals(raw, text.getText().toString());
        editor.getButton(AlertDialog.BUTTON_NEGATIVE).performClick();
        getLatestAlertDialog().getButton(AlertDialog.BUTTON_POSITIVE).performClick();
        settle();
        assertTrue("bad lines must remain editable", editor.isShowing() && a.programMemory.hasEdits());
        if (getLatestAlertDialog().isShowing()) getLatestAlertDialog().dismiss();  // listing errors
        editor.getButton(AlertDialog.BUTTON_NEGATIVE).performClick();
        getLatestAlertDialog().getButton(AlertDialog.BUTTON_NEGATIVE).performClick();
        settle();
        assertFalse(editor.isShowing());
        assertFalse(a.programMemory.hasEdits());
        menu(pane, EDIT);
        editor = getLatestAlertDialog();
        control(editor.getWindow().getDecorView(), EditText.class, null).setText("model: 25c\n01  07\n02  13 00\n");
        editor.getButton(AlertDialog.BUTTON_NEGATIVE).performClick();
        getLatestAlertDialog().getButton(AlertDialog.BUTTON_POSITIVE).performClick();
        settle();
        assertFalse(a.programMemory.lastMessage, editor.isShowing() || a.programMemory.hasEdits());
        menu(pane, EDIT);
        assertTrue(control(getLatestAlertDialog().getWindow().getDecorView(), EditText.class, null)
                .getText().toString().contains("7"));
    }

    @Test public void firmwareClearsProgramDraft() throws Exception { clearWithProgramDraft(true); }
    @Test public void factoryClearsProgramDraft() throws Exception { clearWithProgramDraft(false); }

    @Test public void newSessionClearsRegisterDraft() throws Exception {
        useFrameClock();
        MainActivity a = ActivitySessionTest.prepared("41cx").create().start().resume().visible().get();
        a.registerEditor.refresh();
        a.registerEditor.rows.values().iterator().next().draft = "123";
        for (boolean discard : new boolean[]{false, true}) {
            a.onOptionsItemSelected(new org.robolectric.fakes.RoboMenuItem(46));
            discardOnly("registers").getButton(discard ? AlertDialog.BUTTON_NEGATIVE : AlertDialog.BUTTON_NEUTRAL).performClick();
            settle();
            assertTrue(a.registerEditor.dirty());
        }
        getLatestAlertDialog().getButton(AlertDialog.BUTTON_NEUTRAL).performClick(); // Keep modules
        settle();
        assertFalse(a.registerEditor.dirty());
    }

    @Test public void oneQuestionForProgramAndRegisters() throws Exception {
        useFrameClock();
        MainActivity a = ActivitySessionTest.prepared("25c", "25").create().start().resume().visible().get();
        for (int i = 0; i < 80; i++) MainActivity.tick(a.registerHandle(), 0.05);
        menu(a.programMemory.paneContent(), EDIT);
        accept("model: 25c\n01  07\n02  13 00\n");
        a.registerEditor.refresh();
        a.registerEditor.rows.values().iterator().next().draft = "123";
        a.onNewIntent(a.calculatorIntent("25"));
        AlertDialog prompt = getLatestAlertDialog();
        String message = ((android.widget.TextView) prompt.findViewById(android.R.id.message)).getText().toString();
        assertTrue(message, message.contains("Program Memory") && message.contains("registers"));
        prompt.getButton(AlertDialog.BUTTON_NEUTRAL).performClick();
        settle();
        assertNotNull(a.programMemory.saveDraft());
        assertTrue(a.registerEditor.dirty());
        a.onNewIntent(a.calculatorIntent("25"));
        getLatestAlertDialog().getButton(AlertDialog.BUTTON_NEGATIVE).performClick();
        settle();
        assertEquals("25", a.currentModel());
    }

    @Test public void shortcutAsksBeforeClosingProgramDraft() throws Exception {
        useFrameClock();
        MainActivity a = ActivitySessionTest.prepared("25c", "25").create().start().resume().visible().get();
        for (int i = 0; i < 80; i++) MainActivity.tick(a.registerHandle(), 0.05);
        View pane = a.programMemory.paneContent();
        menu(pane, EDIT);
        accept("model: 25c\n01  07\n02  13 00\n");
        assertNotNull(a.programMemory.saveDraft());
        a.onNewIntent(a.calculatorIntent("25"));
        assertEquals("shortcut silently dropped program edits", "25c", a.currentModel());
        getLatestAlertDialog().getButton(AlertDialog.BUTTON_NEUTRAL).performClick();
        settle();
        assertNotNull("Cancel keeps draft", a.programMemory.saveDraft());
        a.onNewIntent(a.calculatorIntent("25"));
        getLatestAlertDialog().getButton(AlertDialog.BUTTON_POSITIVE).performClick();
        settle();
        assertEquals("25", a.currentModel());
        a.onNewIntent(a.calculatorIntent("25c"));
        ListView rows = control(a.programMemory.paneContent(), ListView.class, null);
        assertTrue("Apply before switch", rows.getItemAtPosition(0).toString().matches("^01  0?7\\s.*"));
    }

    @Test public void draftSurvivesActivityRecreation() throws Exception {
        useFrameClock();
        org.robolectric.android.controller.ActivityController<MainActivity> controller =
                ActivitySessionTest.prepared("25c").create().start().resume().visible();
        MainActivity a = controller.get();
        long h = a.registerHandle();
        for (int i = 0; i < 80; i++) MainActivity.tick(h, 0.05);
        assertEquals(MainActivity.programLoad(h, "model: 25c\n01  01\n02  13 00\n", true),
                0, MainActivity.programStatus());
        View pane = a.programMemory.paneContent();
        ListView rows = control(pane, ListView.class, null);
        rows.setItemChecked(0, true);
        Spinner picker = instructionPicker(pane);
        int digit = 1;
        while (digit < picker.getCount() && !picker.getItemAtPosition(digit).toString().startsWith("07:")) digit++;
        assertTrue(digit < picker.getCount());
        picker.setSelection(digit);
        control(pane, Button.class, "Change step").performClick();
        String draft = rows.getItemAtPosition(0).toString();
        assertTrue(draft, draft.matches("^01  0?7\\s.*"));
        controller = ActivitySessionTest.recreate(controller);
        AlertDialog visible = org.robolectric.util.ReflectionHelpers.getField(controller.get().programMemory, "dialog");
        assertTrue("show recovered draft before a model change", visible != null && visible.isShowing());
        pane = controller.get().programMemory.paneContent();
        rows = control(pane, ListView.class, null);
        assertEquals("edited first step", draft, rows.getItemAtPosition(0));
        control(pane, Button.class, "Apply").performClick();
        control(pane, Button.class, "Reload").performClick();
        assertEquals("applied first step", draft, rows.getItemAtPosition(0));
    }

    @Test public void unconvertedListingSurvivesShortcutAndRecreation() throws Exception {
        useFrameClock();
        org.robolectric.android.controller.ActivityController<MainActivity> controller =
                ActivitySessionTest.prepared("25c", "25").create().start().resume().visible();
        MainActivity a = controller.get();
        for (int i = 0; i < 80; i++) MainActivity.tick(a.registerHandle(), 0.05);
        menu(a.programMemory.paneContent(), EDIT);
        String raw = "01  incomplete line\n";
        AlertDialog editor = getLatestAlertDialog();
        control(editor.getWindow().getDecorView(), EditText.class, null).setText(raw);
        assertNotNull("text alone is a draft", a.programMemory.saveDraft());
        a.onNewIntent(a.calculatorIntent("25"));
        assertEquals("25c", a.currentModel());
        getLatestAlertDialog().getButton(AlertDialog.BUTTON_NEUTRAL).performClick();
        settle();
        for (int i = 0; i < 2; i++) {
            controller = ActivitySessionTest.recreate(controller);
            editor = getLatestAlertDialog();
            assertEquals(raw, control(editor.getWindow().getDecorView(), EditText.class, null).getText().toString());
            editor.getButton(AlertDialog.BUTTON_POSITIVE).performClick();
            assertTrue("invalid text still editable", editor.isShowing());
        }
    }

    @Test public void oversizedPasteKeepsTheLastAcceptedDraftSmallEnoughForHome() throws Exception {
        useFrameClock();
        org.robolectric.android.controller.ActivityController<MainActivity> controller =
                ActivitySessionTest.prepared("25c").create().start().resume().visible();
        MainActivity a = controller.get();
        for (int i = 0; i < 80; i++) MainActivity.tick(a.registerHandle(), 0.05);
        menu(a.programMemory.paneContent(), EDIT);
        EditText input = control(getLatestAlertDialog().getWindow().getDecorView(), EditText.class, null);
        String part = new String(new char[120000]).replace('\0', '7');
        input.setText(part);
        for (int i = 1; i < 10; i++) input.append(part);
        android.os.Parcel parcel = android.os.Parcel.obtain();
        try {
            parcel.writeBundle(a.programMemory.saveDraft());
            assertTrue("draft sent through Binder: " + parcel.dataSize(), parcel.dataSize() < 300000);
        } finally { parcel.recycle(); }
        settle();
        assertNotNull("oversized paste reported", input.getError());
        assertEquals(part + part, input.getText().toString());
        // Count UTF-8 bytes and leave selected text untouched when replacement is refused.
        input.getText().replace(0, 500, new String(new char[10000]).replace('\0', '中'));
        assertEquals(part + part, input.getText().toString());
        ActivitySessionTest.recreate(controller);
        EditText restored = control(getLatestAlertDialog().getWindow().getDecorView(), EditText.class, null);
        assertEquals(part + part, restored.getText().toString());
    }

    @Test public void readCardUpdatesProgramPaneBeforeExport() throws Exception {
        useFrameClock();
        MainActivity a = ActivitySessionTest.prepared("41cv").create().start().resume().visible().get();
        for (int i = 0; i < 80; i++) MainActivity.tick(a.registerHandle(), 0.05);
        Path card = a.getCacheDir().toPath().resolve("card.raw");
        byte[] bytes = {(byte)0xc0, 0, (byte)0xf2, 0, 'A', 0x11, (byte)0xc0, 0, 0x0d};
        a.finishReadCard41(Files.write(card, bytes).toFile());
        a.getPreferences(0).edit().putBoolean(MainActivity.SIDE_PANE, true)
                .putInt(MainActivity.SIDE_PANE_TOOL, MainActivity.PANE_PROGRAMS).commit();
        a.applySidePane();
        assertTrue(a.sidePaneShowing(MainActivity.PANE_PROGRAMS));
        View pane = org.robolectric.util.ReflectionHelpers.getField(a, "sidePane");
        Spinner names = org.robolectric.util.ReflectionHelpers.getField(a.programMemory, "programs");
        assertTrue(names.getSelectedItem().toString().startsWith("A ("));
        bytes[4] = 'B';
        bytes[5] = 0x12;
        a.finishReadCard41(Files.write(card, bytes).toFile());
        assertTrue("Read Card must update the selected program", names.getSelectedItem().toString().startsWith("B ("));
        export(pane);
        assertNotNull(org.robolectric.Shadows.shadowOf(a).getNextStartedActivity());
        assertTrue(new String(Files.readAllBytes(a.getCacheDir().toPath().resolve("progmem-export.txt")),
                StandardCharsets.UTF_8).contains("\"B\""));
        a.onActivityResult(ProgramMemory.SAVE_TEXT, Activity.RESULT_CANCELED, null);
        menu(pane, EXPORT);
        ListView formats = getLatestAlertDialog().getListView();
        click(formats, formats.getCount() - 1);
        Intent output = org.robolectric.Shadows.shadowOf(a).getNextStartedActivity();
        assertEquals("B.raw", output.getStringExtra(Intent.EXTRA_TITLE));
        byte[] raw = Files.readAllBytes(a.getCacheDir().toPath().resolve("progmem.raw"));
        assertEquals('B', raw[4]);
        assertEquals(0x12, raw[5]);
        a.onActivityResult(ProgramMemory.SAVE_RAW, Activity.RESULT_CANCELED, null);
        menu(pane, EDIT);
        EditText input = control(getLatestAlertDialog().getWindow().getDecorView(), EditText.class, null);
        input.setText("UNFINISHED");
        bytes[4] = 'C';
        a.finishReadCard41(Files.write(card, bytes).toFile());
        assertEquals("UNFINISHED", input.getText().toString());
        assertTrue(a.programMemory.hasEdits());
        assertTrue(a.programMemory.lastMessage.contains("Reload"));
        assertFalse(control(pane, Button.class, "Apply").isEnabled());
    }

    @Test public void newNamedDraftSurvivesRecreation() throws Exception {
        useFrameClock();
        org.robolectric.android.controller.ActivityController<MainActivity> controller =
                ActivitySessionTest.prepared("41cv").create().start().resume().visible();
        MainActivity a = controller.get();
        for (int i = 0; i < 80; i++) MainActivity.tick(a.registerHandle(), 0.05);
        View pane = a.programMemory.paneContent();
        control(pane, Button.class, "New...").performClick();
        settle();
        accept("ALPHA");
        controller = ActivitySessionTest.recreate(controller);
        a = controller.get();
        pane = a.programMemory.paneContent();
        Spinner catalog = org.robolectric.util.ReflectionHelpers.getField(a.programMemory, "programs");
        assertNotNull("named draft selected", catalog.getSelectedItem());
        assertEquals("ALPHA", catalog.getSelectedItem().toString());
        control(pane, Button.class, "Apply").performClick();
        assertTrue(java.util.Arrays.toString(MainActivity.progmemCatalog(a.registerHandle())).contains("ALPHA"));
    }

    @Test public void failedListingSnapshotDoesNotOpenPicker() throws Exception {
        MainActivity a = ActivitySessionTest.prepared("25c").create().start().resume().get();
        for (int i = 0; i < 80; i++) MainActivity.tick(a.registerHandle(), 0.05);
        assertEquals(MainActivity.programLoad(a.registerHandle(), "model: 25c\n01  01\n02  13 00\n", true),
                0, MainActivity.programStatus());
        Files.createDirectory(a.getCacheDir().toPath().resolve("progmem-export.txt"));
        a.programMemory.paneContent();
        org.robolectric.util.ReflectionHelpers.callInstanceMethod(a.programMemory,
                "document", org.robolectric.util.ReflectionHelpers.ClassParameter.from(boolean.class, true));
        assertNull("picker after incomplete export", org.robolectric.Shadows.shadowOf(a).getNextStartedActivity());
        assertTrue(a.programMemory.lastMessage.contains("listing"));
    }

    @Test public void missingRawSnapshotLeavesDestinationAlone() throws Exception {
        MainActivity a = ActivitySessionTest.prepared("41cv").create().start().resume().get();
        Path destination = Files.write(a.getFilesDir().toPath().resolve("old.raw"), new byte[]{1,2,3});
        a.onActivityResult(ProgramMemory.SAVE_RAW, Activity.RESULT_OK, new Intent().setData(Uri.fromFile(destination.toFile())));
        assertArrayEquals(new byte[]{1,2,3}, Files.readAllBytes(destination));
        assertNotNull("failure visible without editor", getLatestAlertDialog());
    }

    @Test public void changedProgramOffersDraftForCopy() throws Exception {
        useFrameClock();
        org.robolectric.android.controller.ActivityController<MainActivity> controller =
                ActivitySessionTest.prepared("25c").create().start().resume().visible();
        MainActivity a = controller.get();
        long h = a.registerHandle();
        for (int i = 0; i < 80; i++) MainActivity.tick(h, 0.05);
        assertEquals(MainActivity.programLoad(h, "model: 25c\n01  01\n02  13 00\n", true), 0, MainActivity.programStatus());
        View pane = a.programMemory.paneContent();
        menu(pane, EDIT);
        accept("model: 25c\n01  07\n02  13 00\n");
        AlertDialog oldEditor = getLatestAlertDialog();
        assertEquals(MainActivity.programLoad(h, "model: 25c\n01  03\n02  13 00\n", true), 0, MainActivity.programStatus());
        controller = ActivitySessionTest.recreate(controller);
        AlertDialog recovery = getLatestAlertDialog();
        assertNotSame("recovery belongs to the new activity", oldEditor, recovery);
        assertTrue(recovery.isShowing());
        EditText text = control(recovery.getWindow().getDecorView(), EditText.class, null);
        assertTrue("offer the old draft", text != null && text.getText().toString().contains("07"));
        recovery.getButton(AlertDialog.BUTTON_POSITIVE).performClick();
        settle();
        assertFalse(recovery.isShowing());
        controller.get().programMemory.show();
        AlertDialog editor = getLatestAlertDialog();
        assertNotSame(recovery, editor);
        assertTrue(editor.isShowing());
        pane = editor.getWindow().getDecorView();
        control(pane, Button.class, "Reload").performClick();
        assertTrue(control(pane, ListView.class, null).getItemAtPosition(0).toString().matches("^01  0?3\\s.*"));
    }

    @Test public void reloadProgramPaneAfterFactoryReset() throws Exception {
        useFrameClock();
        MainActivity a = ActivitySessionTest.prepared("25c").create().start().resume().visible().get();
        for (int i = 0; i < 80; i++) MainActivity.tick(a.registerHandle(), 0.05);
        a.getPreferences(0).edit().putBoolean(MainActivity.SIDE_PANE,true)
                .putInt(MainActivity.SIDE_PANE_TOOL,MainActivity.PANE_PROGRAMS).commit();
        a.applySidePane();
        settle();
        assertTrue(a.sidePaneShowing(MainActivity.PANE_PROGRAMS));
        View pane = org.robolectric.util.ReflectionHelpers.getField(a, "sidePane");
        Button before = control(pane, Button.class, "Reload");
        org.robolectric.util.ReflectionHelpers.callInstanceMethod(a, "factoryResetDialog");
        AlertDialog reset = getLatestAlertDialog();
        assertTrue(reset.getButton(AlertDialog.BUTTON_POSITIVE).performClick());
        settle();
        assertFalse(reset.isShowing());
        assertTrue("factory reset saved the fresh calculator", new java.io.File(a.getFilesDir(), "25c.nst").isFile());
        assertTrue(a.sidePaneShowing(MainActivity.PANE_PROGRAMS));
        // A reset replaces the whole calculator view, including its side pane.
        pane = org.robolectric.util.ReflectionHelpers.getField(a, "sidePane");
        Button reload = control(pane, Button.class, "Reload");
        assertTrue(reload.performClick());
        assertNotSame("rebuild controls after closing the old editor", before, reload);
        Spinner picker = instructionPicker(pane);
        assertTrue(picker.getCount() > 1);
        picker.setSelection(1);
        control(pane, Button.class, "Insert step").performClick();
        assertTrue(control(pane, Button.class, "Undo").isEnabled());
    }

    private void exercise(String model, String initial, int row) throws Exception {
        MainActivity activity = ActivitySessionTest.prepared(model).create().start().resume().get();
        boolean hp41 = !model.equals("95c");
        int copy = hp41 ? 4 : 3, paste = copy + 1;
        long core = activity.registerHandle();
        for (int i = 0; i < 80; i++) MainActivity.tick(core, 0.05);
        View pane = activity.programMemory.paneContent();
        activity.setContentView(pane);
        menu(pane, EDIT);
        accept(initial);
        Button apply = control(pane, Button.class, "Apply");
        apply.performClick();
        String baseline = MainActivity.progmemExportText(core, 0, "");
        ListView rows = control(pane, ListView.class, null);
        rows.setItemChecked(row,true);
        click(rows,row);
        Spinner picker = instructionPicker(pane);
        String code = model.equals("95c") ? "2" : "12";
        int choice = 1;
        while (choice < picker.getCount() && !picker.getItemAtPosition(choice).toString().startsWith(code + ": ")) choice++;
        assertTrue(choice < picker.getCount());
        picker.setSelection(choice);
        control(pane,Button.class,"Insert step").performClick();
        String afterInsert = rows.getItemAtPosition(row).toString();
        pane.measure(View.MeasureSpec.makeMeasureSpec(800,View.MeasureSpec.EXACTLY),
                     View.MeasureSpec.makeMeasureSpec(1000,View.MeasureSpec.EXACTLY));
        pane.layout(0,0,800,1000);
        assertTrue(pane.dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_DOWN,KeyEvent.KEYCODE_F2)));
        PopupWindow popup=ShadowApplication.getInstance().getLatestPopupWindow();
        EditText field=(EditText)popup.getContentView();
        field.setText(model.equals("95c")?"3":"13");
        field.onEditorAction(android.view.inputmethod.EditorInfo.IME_ACTION_DONE);
        assertTrue(rows.getItemAtPosition(row).toString().endsWith("3"));
        control(pane,Button.class,"Undo").performClick();
        assertTrue(rows.getOnItemLongClickListener().onItemLongClick(rows,rows,row,0));
        ListPopupWindow filterPopup=ShadowListPopupWindow.getLatestListPopupWindow();
        EditText filter=control((View)filterPopup.getListView().getParent(),EditText.class,null);
        filter.setText(model.equals("95c")?"JUMP C 1":"SIN");
        assertTrue(filterPopup.getListView().getCount()>0);
        click(filterPopup.getListView(),0);
        String afterChange = rows.getItemAtPosition(row).toString();
        assertNotEquals(afterInsert, afterChange);
        assertEquals(baseline, MainActivity.progmemExportText(core,0,""));
        Button undo=control(pane,Button.class,"Undo"), redo=control(pane,Button.class,"Redo");
        assertEquals("Undo replace step "+(row+1),undo.getTooltipText());
        shortcut(pane, KeyEvent.KEYCODE_Z);
        assertEquals(afterInsert,rows.getItemAtPosition(row));
        undo.performClick();
        assertFalse(undo.isEnabled());
        shortcut(pane, KeyEvent.KEYCODE_Y);
        redo.performClick();
        assertEquals(afterChange,rows.getItemAtPosition(row));
        control(pane,Button.class,"Remove step").performClick();
        apply.performClick();
        assertEquals(baseline,MainActivity.progmemExportText(core,0,""));
        menu(pane, copy);
        ClipboardManager clip = (ClipboardManager)activity.getSystemService(Context.CLIPBOARD_SERVICE);
        String draft = "# model: " + model + "\n"
                + (hp41 ? baseline : "A-001 1         1\n");
        assertEquals(draft, clip.getPrimaryClip().getItemAt(0).getText().toString());
        menu(pane, paste);
        Path file = Files.createTempFile(activity.getCacheDir().toPath(), "program-", ".txt");
        Intent result = new Intent().setData(Uri.fromFile(file.toFile()));
        export(pane);
        activity.onActivityResult(ProgramMemory.SAVE_TEXT, Activity.RESULT_OK, result);
        String listing = draft;
        assertEquals(listing, new String(Files.readAllBytes(file), StandardCharsets.UTF_8));
        String changedListing = hp41 ? listing.replace("02 1\n", "02 4\n")
                : listing.replace("A-001 1         1\n", "A-001 4         4\n");
        Files.write(file, changedListing.getBytes(StandardCharsets.UTF_8));
        menu(pane, IMPORT);
        activity.onActivityResult(ProgramMemory.OPEN_TEXT, Activity.RESULT_OK, result);
        apply.performClick();
        assertTrue(MainActivity.progmemExportText(core, 0, "").split("\n")[1].trim().endsWith(" 4"));
        menu(pane, paste);
        apply.performClick();
        assertEquals(baseline, MainActivity.progmemExportText(core, 0, ""));
        String other = hp41 ? "LBL \"EXTRA\"\nABS\nEND\n" : "model: 95c\nD-001 8\n";
        Files.write(file, other.getBytes(StandardCharsets.UTF_8));
        menu(pane, IMPORT);
        activity.onActivityResult(ProgramMemory.OPEN_TEXT, Activity.RESULT_OK, result);
        if (!hp41) assertTrue(rows.getItemAtPosition(0).toString().startsWith("D-001"));
        apply.performClick();
        assertEquals(baseline, MainActivity.progmemExportText(core, 0, ""));
        if (hp41) {
            assertTrue(MainActivity.progmemExportText(core, 1, "").contains("ABS"));
            Files.write(file, changedListing.getBytes(StandardCharsets.UTF_8));
            menu(pane, IMPORT);
            activity.onActivityResult(ProgramMemory.OPEN_TEXT, Activity.RESULT_OK, result);
            apply.performClick();
            assertTrue(MainActivity.progmemExportText(core, 0, "").split("\n")[1].trim().endsWith(" 4"));
            assertTrue(MainActivity.progmemExportText(core, 1, "").contains("ABS"));
        } else {
            assertTrue(MainActivity.progmemExportText(core, 3, "").contains("D-001  8"));
        }
        PopupMenu menu = new PopupMenu(activity, pane);
        activity.populateMenu(menu.getMenu(), true);
        activity.prepareMenu(menu.getMenu());
        assertNull(menu.getMenu().findItem(50));
        if (model.equals("95c")) {
            android.view.Menu cards = menu.getMenu().findItem(1000 + MainActivity.G_CARDS).getSubMenu();
            assertEquals("Blue print color", cards.findItem(76).getTitle());
            assertTrue(cards.findItem(76).isVisible());
        }
    }

    @Test public void editHp65WithoutCountingSteps() throws Exception {
        MainActivity activity = ActivitySessionTest.prepared("65").create().start().resume().get();
        long core = activity.registerHandle();
        for (int i = 0; i < 80; i++) MainActivity.tick(core, 0.05);
        View pane = activity.programMemory.paneContent();
        activity.setContentView(pane);
        menu(pane, EDIT);
        EditText input = control(getLatestAlertDialog().getWindow().getDecorView(), EditText.class, null);
        assertFalse(input.getText().toString().startsWith("PROG "));
        accept("01\n02\n");
        control(pane, Button.class, "Apply").performClick();
        assertEquals("PROG 2\n01\n02\n", MainActivity.progmemExportText(core, 0, ""));
        menu(pane, EDIT);
        accept("PROG 99\n03\n");
        control(pane, Button.class, "Apply").performClick();
        assertEquals("PROG 1\n03\n", MainActivity.progmemExportText(core, 0, ""));
    }

    @Test public void libraryKeepsOnlyTheSameHp65ProgramShown() throws Exception {
        MainActivity activity = ActivitySessionTest.prepared("65").create().start().resume().get();
        long core = activity.registerHandle();
        for (int i = 0; i < 80; i++) MainActivity.tick(core, 0.05);
        Path manifest = Paths.get(System.getProperty("np.test.payload"))
                .resolve("cards/cards-hp65-aviation/manifest.xml");
        long library = MainActivity.libraryOpen(manifest.toString());
        assertNotEquals(0, library);
        try {
            java.util.List<String> names = Arrays.asList(MainActivity.libraryNames(library));
            int first = names.indexOf("AV 1-11A1"), second = names.indexOf("AV 1-11A2");
            int next = names.indexOf("AV 1-12A");
            assertTrue(first >= 0 && second >= 0 && next >= 0);
            assertTrue(MainActivity.libraryShow(core, library, first));
            assertTrue(MainActivity.libraryLoad(core, library, second));
            assertEquals("AV1-11A1", MainActivity.cardSlot(core)[8]);
            assertTrue(MainActivity.libraryLoad(core, library, next));
            assertEquals("AV1-12A", MainActivity.cardSlot(core)[8]);
        } finally {
            MainActivity.libraryClose(library);
        }
    }

    @Test public void editHp41() throws Exception {
        exercise("41cv", "LBL \"EDIT\"\n1\nEND\n", 1);
    }

    @Test public void editHp95c() throws Exception {
        exercise("95c", "model: 95c\nA-001  1\n", 0);
    }
}
