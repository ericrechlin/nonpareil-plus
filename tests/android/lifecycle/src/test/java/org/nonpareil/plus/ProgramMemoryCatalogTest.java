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
