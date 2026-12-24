/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

import static org.junit.Assert.*;
import android.view.MenuItem;
import android.widget.Button;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.annotation.Config;

@RunWith(RobolectricTestRunner.class)
@Config(sdk = 28)
public class DebuggerRegistersTest {
    @Test public void programMemoryPrecedesStackInBothToolLists() throws Exception {
        MainActivity activity = ActivitySessionTest.prepared("41cx").create().start().resume().get();
        activity.drawer.refresh();
        List<String> menu = new ArrayList<>();
        for (MenuItem item : activity.drawer.rows) menu.add(item.getTitle().toString());
        List<String> tabs = new ArrayList<>();
        for (SidePane.Tool tool : activity.sidePaneTools()) {
            if (tool.available()) tabs.add(tool.label());
        }
        for (List<String> labels : Arrays.asList(menu, tabs)) {
            int memory = labels.indexOf("Program memory");
            assertTrue(labels.toString(), memory >= 0);
            assertEquals(labels.toString(), memory + 1, labels.indexOf("Stack and registers"));
        }
    }

    @Test public void cpuFieldsAndChipSelection() throws Exception {
        MainActivity activity = ActivitySessionTest.prepared("41cx").create().start().resume().get();
        RegisterEditor editor = new RegisterEditor(activity, null);
        editor.paneContent();
        List<String> names = new ArrayList<>();
        for (RegisterEditor.Row row : editor.visible) names.add(editor.label(row));
        assertEquals(Arrays.asList("a","b","c","m","n","g","p","q","pointer","ST","carry","decimal",
                    "fo","FI","pc","ram_addr","key_buf","pf_addr","BK"), names);
        editor.allFields.performClick();
        assertTrue(editor.visible.size() > names.size());
        assertTrue(editor.visible.stream().anyMatch(r -> "stack[3]".equals(editor.label(r))));
        for (int i = 0; i < editor.chipTabs.getChildCount(); i++) {
            Button tab = (Button)editor.chipTabs.getChildAt(i);
            if ("Clock".contentEquals(tab.getText())) {
                tab.performClick();
                assertTrue(editor.visible.stream().anyMatch(r -> "clock[0]".equals(editor.label(r))));
                return;
            }
        }
        fail("HP-41CX Clock tab");
    }
}
