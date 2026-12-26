/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

import android.graphics.Typeface;
import android.view.Gravity;
import android.widget.LinearLayout;
import android.widget.TextView;

/** The columns that Program Memory and the Program Debugger share: the step, its key code and its
 * mnemonic. The debugger has two narrow ones before them, for the current step and a breakpoint. */
final class ProgramSteps {
    private ProgramSteps() {}

    static LinearLayout row(MainActivity activity, boolean marks) {
        LinearLayout line = new LinearLayout(activity);
        line.setGravity(Gravity.CENTER_VERTICAL);
        int[] widths = marks ? new int[]{20, 20, 52, 0, 0} : new int[]{52, 0, 0};
        for (int i = 0; i < widths.length; i++) {
            TextView cell = new TextView(activity);
            int step = i - (marks ? 2 : 0);
            if (step == 0 || step == 1) cell.setTypeface(Typeface.MONOSPACE);
            if (step >= 0) cell.setPadding(activity.dp(4), 0, activity.dp(4), 0);
            cell.setTextColor(activity.getColor(R.color.tool_text));
            line.addView(cell, new LinearLayout.LayoutParams(activity.dp(widths[i]), -2, step == 1 ? 2 : step == 2 ? 3 : 0));
        }
        return line;
    }

    static LinearLayout heading(MainActivity activity, boolean marks) {
        LinearLayout line = row(activity, marks);
        for (int i = 0; i < line.getChildCount(); i++)
            ((TextView) line.getChildAt(i)).setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        name(line, false);
        return line;
    }

    static void name(LinearLayout heading, boolean hp41) {
        String[] names = {"Step", hp41 ? "Opcode (hex)" : "Key code", "Mnemonic"};
        int first = heading.getChildCount() - names.length;
        for (int i = 0; i < names.length; i++) ((TextView) heading.getChildAt(first + i)).setText(names[i]);
    }

    /** A step number with as many digits as LISTED, a number from the list such as 07 or A-007. */
    static String number(int step, String listed) {
        int digits = listed.length() - (listed.lastIndexOf('-') + 1);
        return digits < 1 ? String.valueOf(step) : String.format(java.util.Locale.ROOT, "%0" + digits + "d", step);
    }
}
