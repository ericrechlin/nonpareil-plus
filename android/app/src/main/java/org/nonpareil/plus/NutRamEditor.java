/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

import android.graphics.Typeface;
import android.text.InputType;
import android.view.KeyEvent;
import android.view.View;
import android.view.inputmethod.EditorInfo;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import java.util.HashMap;
import java.util.Map;

/** The Nut RAM Editor, the calculator's RAM as a tree
 *  grouped by use (native/nut_ram.h), highest address first. Tapping a
 *  register edits its bytes in place: Done or tapping away saves, Back or
 *  Esc cancels. Runs of empty registers start collapsed; each branch keeps
 *  its open state across refreshes. Module RAM pages
 *  ('M') follow, collapsed, in rows of eight words ('W', address
 *  "block:address"), edited the same way. */
final class NutRamEditor extends LinearLayout {
    private final MainActivity activity;
    private final LinearLayout rows;
    private final ScrollView scroll;
    private final Map<String, Boolean> open = new HashMap<>();
    private long handle;
    private String text = "";
    private boolean editing;
    private Runnable pendingSave;

    NutRamEditor(MainActivity activity) {
        super(activity);
        this.activity = activity;
        setOrientation(VERTICAL);
        setBackgroundColor(activity.getColor(R.color.tool_surface));
        TextView hint = new TextView(activity);
        hint.setText("Tap a row to edit it. Done or tapping away saves; Back cancels.");
        hint.setTextColor(activity.getColor(R.color.tool_secondary));
        hint.setPadding(activity.dp(12), activity.dp(8), activity.dp(12), activity.dp(8));
        addView(hint);
        rows = new LinearLayout(activity);
        rows.setOrientation(VERTICAL);
        rows.setPadding(activity.dp(8), 0, activity.dp(8), activity.dp(8));
        scroll = new ScrollView(activity);
        scroll.setFillViewport(true);
        scroll.addView(rows);
        addView(scroll, new LayoutParams(-1, 0, 1));
        rows.setOnClickListener(v -> tapAway());
        hint.setOnClickListener(v -> tapAway());
    }

    boolean hasEdits() { return editing; }
    void discard() {
        pendingSave = null;
        editing = false;
        handle = 0;
    }

    void refresh(long h) {
        if (editing || h == 0) return;
        handle = h;
        String data = MainActivity.nutRamText(h);
        if (data.equals(text)) return;
        text = data;
        rebuild();
    }

    private void rebuild() {
        int y = scroll.getScrollY();
        rows.removeAllViews();
        String group = "";
        int hiddenBelow = Integer.MAX_VALUE; // depth under a closed branch
        for (String line : text.split("\n")) {
            if (line.isEmpty()) continue;
            String[] f = line.split("\t", 5);
            if (f.length < 5) continue;
            int depth = Integer.parseInt(f[0]);
            if (depth > hiddenBelow) continue;
            hiddenBelow = Integer.MAX_VALUE;
            char kind = f[1].charAt(0);
            String address = f[2], bytes = f[3], label = f[4];
            if (kind == 'G' || kind == 'M' || kind == 'E') {
                if (kind != 'E') group = label;
                String key = kind != 'E' ? label : group + "/" + label.replaceFirst("^\\d+ ", "");
                boolean isOpen = open.containsKey(key) ? open.get(key) : kind == 'G';
                TextView head = row(depth, (isOpen ? "▾ " : "▸ ") + label);
                if (kind != 'E') head.setTypeface(Typeface.create(Typeface.MONOSPACE, Typeface.BOLD));
                head.setOnClickListener(v -> { if (tapAway()) return; open.put(key, !isOpen); rebuild(); });
                rows.addView(head);
                if (!isOpen) hiddenBelow = depth;
            } else {
                String shown = address.replaceFirst("^\\d+:", "");
                TextView value = row(depth, "  " + shown + ": " + bytes + (label.isEmpty() ? "" : "   " + label));
                value.setOnClickListener(v -> { if (!tapAway()) edit(value, depth, address, bytes); });
                rows.addView(value);
            }
        }
        scroll.post(() -> scroll.scrollTo(0, y));
    }

    /** Tapping anywhere else saves the register being edited. */
    private boolean tapAway() {
        if (pendingSave == null) return false;
        pendingSave.run();
        return true;
    }

    private TextView row(int depth, String content) {
        TextView t = new TextView(activity);
        t.setTypeface(Typeface.MONOSPACE);
        t.setTextColor(activity.getColor(R.color.tool_text));
        t.setText(content);
        t.setMinHeight(activity.dp(32));
        t.setGravity(android.view.Gravity.CENTER_VERTICAL);
        t.setPadding(activity.dp(16 * depth), 0, 0, 0);
        return t;
    }

    private void edit(TextView value, int depth, String address, String bytes) {
        if (editing) return;
        editing = true;
        int at = rows.indexOfChild(value);
        LinearLayout line = new LinearLayout(activity);
        line.setPadding(activity.dp(16 * depth), 0, 0, 0);
        TextView name = new TextView(activity);
        name.setTypeface(Typeface.MONOSPACE);
        name.setTextColor(activity.getColor(R.color.tool_text));
        name.setText("  " + address.replaceFirst("^\\d+:", "") + ": ");
        EditText field = new EditText(activity);
        field.setTypeface(Typeface.MONOSPACE);
        field.setSingleLine(true);
        field.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS |
                           InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        field.setImeOptions(EditorInfo.IME_ACTION_DONE);
        field.setText(bytes);
        field.setSelectAllOnFocus(true);
        line.addView(name);
        line.addView(field, new LayoutParams(0, -2, 1));
        rows.removeViewAt(at);
        rows.addView(line, at);
        boolean[] done = {false};
        Runnable cancel = () -> { if (!done[0]) { done[0] = true; finish(null, address); } };
        Runnable save = () -> { if (!done[0]) { done[0] = true; finish(field.getText().toString(), address); } };
        pendingSave = save;
        field.setOnEditorActionListener((v, action, event) -> { save.run(); return true; });
        field.setOnKeyListener((v, code, event) -> {
            if (event.getAction() != KeyEvent.ACTION_UP) return false;
            if (code == KeyEvent.KEYCODE_ESCAPE || code == KeyEvent.KEYCODE_BACK) { cancel.run(); return true; }
            if (code == KeyEvent.KEYCODE_ENTER) { save.run(); return true; }
            return false;
        });
        field.setOnFocusChangeListener((v, focused) -> { if (!focused) save.run(); });
        field.requestFocus();
        activity.getSystemService(android.view.inputmethod.InputMethodManager.class)
            .showSoftInput(field, 0);
    }

    private void finish(String value, String address) {
        if (!editing || handle == 0 || handle != activity.registerHandle()) return;
        pendingSave = null;
        String why = "";
        int colon = address.indexOf(':');
        if (value != null)
            why = colon < 0 ? MainActivity.nutRamSet(handle, Integer.parseInt(address, 16), value)
                : MainActivity.nutRamSetWords(handle, Integer.parseInt(address.substring(0, colon)),
                                              Integer.parseInt(address.substring(colon + 1), 16), value);
        editing = false;
        text = "";
        refresh(handle);
        if (!why.isEmpty())
            activity.dialogs.builder().setTitle("Nut RAM editor").setMessage(why)
                .setPositiveButton("OK", null).show();
    }
}
