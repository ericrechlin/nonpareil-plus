/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

import android.graphics.Typeface;
import android.text.Editable;
import android.text.InputFilter;
import android.text.TextWatcher;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.BaseAdapter;
import android.widget.Button;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ListView;
import android.widget.PopupMenu;
import android.widget.TextView;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.HashMap;

/** A page or side pane for the same paper keyboard as the desktop. */
final class WandPanel extends LinearLayout {
    private final MainActivity activity;
    private final HashMap<String, Boolean> expanded = new HashMap<>();
    private final HashMap<String, Boolean> matches = new HashMap<>();
    private int first, offset;
    private boolean filtered, expandMatches;
    private final ArrayList<String[]> visible = new ArrayList<>();
    private final Rows rows = new Rows();
    private final boolean superscripts;
    private static final String HINT = "Tap a key or function to scan it.";
    private final TextView status, shortStatus, display, prompt, label;
    private final Runnable clearFeedback = this::clearStatus;
    private final Button number;
    private boolean menu;
    private int buttonWidth;
    private final LinearLayout search;
    final LinearLayout buttons;
    final Button compact;
    final EditText entry;
    final FrameLayout listArea;
    final ListView list;
    private String catalog = "";

    WandPanel(MainActivity owner, boolean pane) {
        super(owner);
        activity = owner;
        android.graphics.Paint paint = new android.graphics.Paint();
        superscripts = paint.hasGlyph("⁻") && paint.hasGlyph("¹") && paint.hasGlyph("²")
                && paint.hasGlyph("³") && paint.hasGlyph("⁴");
        setOrientation(VERTICAL);
        setBackgroundColor(owner.getColor(R.color.tool_surface));
        int pad = owner.dp(8);
        setPadding(pad, pad, pad, pad);
        display = pane ? new TextView(owner) : null;
        if (pane) {
            display.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
            display.setTextColor(owner.getColor(R.color.tool_text));
            display.setTextSize(18);
            display.setMaxLines(1);
            display.setMinHeight(display.getLineHeight());
            display.setAutoSizeTextTypeUniformWithConfiguration(8, 18, 1, android.util.TypedValue.COMPLEX_UNIT_SP);
            addView(display);
        }
        entry = new EditText(owner);
        entry.setId(View.generateViewId());
        label = new TextView(owner);
        label.setText("Search, or type your own data");
        label.setTextColor(owner.getColor(R.color.tool_text));
        label.setLabelFor(entry.getId());
        addView(label);
        entry.setSingleLine();
        entry.setImeOptions(entry.getImeOptions() | android.view.inputmethod.EditorInfo.IME_FLAG_NO_EXTRACT_UI);
        entry.setMinHeight(owner.dp(48));
        entry.setFilters(new InputFilter[]{new InputFilter.LengthFilter(128)});
        entry.setText(owner.wandInput);
        entry.addTextChangedListener(new TextWatcher() {
            public void beforeTextChanged(CharSequence s, int start, int count, int after) {}
            public void onTextChanged(CharSequence s, int start, int before, int count) {}
            public void afterTextChanged(Editable value) {
                owner.wandInput = value.toString();
                updateActions();
                clearStatus();
                matches.clear();
                expandMatches = value.length() > 0;
                refresh(true);
            }
        });
        search = new LinearLayout(owner);
        search.addView(entry, new LayoutParams(-1, owner.dp(48)));
        addView(search);
        prompt = new TextView(owner);
        prompt.setText("Scan what you typed as:");
        prompt.setTextColor(owner.getColor(R.color.tool_text));
        addView(prompt);
        buttons = new LinearLayout(owner);
        number = button(buttons, "Number", "number");
        button(buttons, "ALPHA text", "text");
        button(buttons, "Append to ALPHA", "append");
        addView(buttons, new LayoutParams(-1, owner.dp(52)));
        // A portrait phone's side pane can be less than 180 dp wide.
        compact = new Button(owner);
        compact.setText("Scan as…");
        compact.setAllCaps(false);
        compact.setMinHeight(owner.dp(48));
        compact.setOnClickListener(v -> {
            PopupMenu popup = new PopupMenu(owner, v);
            for (int i = 0; i < buttons.getChildCount(); i++) {
                Button target = (Button) buttons.getChildAt(i);
                popup.getMenu().add(target.getText()).setEnabled(target.isEnabled())
                        .setOnMenuItemClickListener(item -> target.isEnabled() && target.performClick());
            }
            popup.show();
        });
        search.addView(compact, new LayoutParams(-1, owner.dp(48)));
        updateActions();
        status = new TextView(owner);
        status.setEllipsize(android.text.TextUtils.TruncateAt.END);
        status.setTextColor(owner.getColor(R.color.tool_secondary));
        status.setText(HINT);
        status.setAccessibilityLiveRegion(ACCESSIBILITY_LIVE_REGION_POLITE);
        addView(status);
        list = new ListView(owner);
        list.setAdapter(rows);
        list.setOnItemClickListener((parent, view, index, id) -> {
            String[] row = (String[]) view.getTag();
            if (row[3].equals("-")) {
                clearStatus();
                (filtered ? matches : expanded).put(row[0] + row[1], !open(row));
                rebuild(false);
            } else if (!row[3].equals("!")) scan(row[3], row[1]);
        });
        listArea = new FrameLayout(owner);
        listArea.addView(list);
        // When the keyboard leaves no room for the hint, overlay the list instead.
        shortStatus = new TextView(owner);
        shortStatus.setBackgroundColor(owner.getColor(R.color.tool_surface));
        shortStatus.setTextColor(owner.getColor(R.color.tool_text));
        shortStatus.setAccessibilityLiveRegion(ACCESSIBILITY_LIVE_REGION_POLITE);
        shortStatus.setVisibility(GONE);
        listArea.addView(shortStatus, new FrameLayout.LayoutParams(-1, -2, Gravity.BOTTOM));
        addView(listArea, new LayoutParams(-1, 0, 1));
        refresh();
    }

    private void updateActions() {
        int visibility = entry.length() == 0 ? GONE : VISIBLE;
        prompt.setVisibility(menu ? GONE : visibility);
        buttons.setVisibility(menu ? GONE : visibility);
        compact.setVisibility(menu ? visibility : GONE);
        number.setEnabled(MainActivity.wandNumberValid(entry.getText().toString()));
    }

    @Override protected void onMeasure(int width, int height) {
        int w = MeasureSpec.getSize(width);
        int h = MeasureSpec.getSize(height);
        boolean shortPane = h < activity.dp(280);
        boolean narrow = w < activity.dp(280) || shortPane ||
                w - getPaddingLeft() - getPaddingRight() < buttonWidth;
        if (menu != narrow) {
            menu = narrow;
            updateActions();
        }
        // Leave room for the list above the keyboard and in landscape.
        // A landscape phone with the keyboard up can have just 89 dp left.
        boolean typing = h < activity.dp(140);
        boolean inline = shortPane && (w >= activity.dp(220) || typing);
        if (display != null) display.setVisibility(typing ? GONE : VISIBLE);
        status.setVisibility(h < activity.dp(200) ? GONE : VISIBLE);
        shortStatus.setVisibility(status.getVisibility() == GONE && shortStatus.length() > 0 ? VISIBLE : GONE);
        // A scan replaces the hint in place, even when the result is longer.
        int lines = w < activity.dp(150) ? 3 : w < activity.dp(260) ? 2 : 1;
        if (status.getMaxLines() != lines) status.setLines(lines);
        if ((label.getVisibility() == GONE) != typing) {
            label.setVisibility(typing ? GONE : VISIBLE);
            entry.setHint(typing ? label.getText() : null);
            entry.setContentDescription(typing ? label.getText() : null);
        }
        search.setOrientation(inline ? HORIZONTAL : VERTICAL);
        LayoutParams field = (LayoutParams) entry.getLayoutParams();
        field.width = inline ? 0 : LayoutParams.MATCH_PARENT;
        field.weight = inline ? 1 : 0;
        compact.getLayoutParams().width = inline ? Math.min(activity.dp(100), w / 2) : LayoutParams.MATCH_PARENT;
        super.onMeasure(width, height);
    }

    private Button button(LinearLayout bar, String title, String action) {
        Button button = new Button(activity);
        button.setMinHeight(activity.dp(48));
        button.setPadding(activity.dp(4), 0, activity.dp(4), 0);
        button.setText(title);
        button.setAllCaps(false);
        button.setOnClickListener(v -> scan(action, title));
        // Fit each label first, then share spare space. Larger system fonts
        // can switch to the menu even when the usual three buttons would fit.
        int width = Math.max(activity.dp(48), (int) Math.ceil(button.getPaint().measureText(title)) + activity.dp(12));
        buttonWidth += width;
        bar.addView(button, new LayoutParams(width, -2, 1));
        return button;
    }

    private void clearStatus() {
        removeCallbacks(clearFeedback);
        status.setText(HINT);
        shortStatus.setText("");
        shortStatus.setVisibility(GONE);
    }

    private void scan(String action, String title) {
        if (activity.wandPanel != this || activity.registerHandle() == 0) return;
        String error = MainActivity.wandSend(activity.registerHandle(), action, entry.getText().toString());
        removeCallbacks(clearFeedback);
        String message = error.isEmpty() ? "Scanned " + title : error;
        status.setText(message);
        if (status.getVisibility() == GONE) shortStatus.setVisibility(VISIBLE);
        shortStatus.setText(message);
        if (error.isEmpty()) postDelayed(clearFeedback, 3000);
    }

    void refresh() {
        refresh(false);
    }

    private void refresh(boolean edited) {
        long h = activity.registerHandle();
        if (h == 0 || (MainActivity.capabilities(h) & MainActivity.CAP_WAND) == 0) return;
        if (display != null) {
            String lcd = new String(MainActivity.displayText(h), StandardCharsets.UTF_8);
            if (!lcd.contentEquals(display.getText())) display.setText(lcd);
        }
        String data = MainActivity.wandTree(h, entry.getText().toString(), superscripts);
        boolean searching = entry.length() != 0;
        if (!edited && data.equals(catalog) && filtered == searching) return;
        if (!filtered && searching && list.getChildCount() > 0) {
            int start = list.getFirstVisiblePosition();
            first = list.getSelectedItemPosition();
            if (first < start || first > list.getLastVisiblePosition()) first = start;
            offset = list.getChildAt(first - start).getTop();
        }
        boolean restore = filtered && !searching;
        filtered = searching;
        catalog = data;
        rebuild(edited);
        if (restore) list.setSelectionFromTop(Math.min(first, visible.size() - 1), offset);
    }

    private boolean open(String[] row) {
        Boolean choice = (filtered ? matches : expanded).get(row[0] + row[1]);
        return choice != null ? choice : filtered && expandMatches;
    }

    private void rebuild(boolean edited) {
        visible.clear();
        int limit = 0;
        for (String line : catalog.split("\n")) {
            if (line.isEmpty()) continue;
            String[] row = line.split("\t", -1);
            int depth = Integer.parseInt(row[0]);
            if (depth > limit) continue;
            visible.add(row);
            if (row[3].equals("-")) limit = depth + (open(row) ? 1 : 0);
        }
        // A data change alone makes ListView reuse the old first row on its next layout.
        if (edited) list.setAdapter(rows);
        else rows.notifyDataSetChanged();
    }

    private final class Rows extends BaseAdapter {
        public int getCount() { return visible.size(); }
        public String[] getItem(int pos) { return visible.get(pos); }
        public long getItemId(int pos) { return pos; }
        public boolean areAllItemsEnabled() { return false; }
        public boolean isEnabled(int pos) { return !getItem(pos)[3].equals("!"); }

        public View getView(int pos, View old, ViewGroup parent) {
            TextView view = old == null ? new TextView(activity) : (TextView) old;
            String[] row = getItem(pos);
            view.setTag(row);
            boolean group = row[3].equals("-");
            view.setMinHeight(activity.dp(48));
            view.setGravity(Gravity.CENTER_VERTICAL);
            view.setTextSize(15);
            int y = activity.dp(10);
            boolean narrow = parent.getWidth() < activity.dp(280);
            int indent = narrow ? 7 : 14;
            view.setPadding(activity.dp(4 + indent * Integer.parseInt(row[0])), y, activity.dp(4), y);
            view.setTextColor(activity.getColor(R.color.tool_text));
            view.setAlpha(isEnabled(pos) ? 1f : .55f);
            view.setTypeface(group ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT);
            String prefix = group ? (open(row) ? "▾  " : "▸  ") : "";
            String gap = narrow || (!group && row[0].equals("2")) ? "\n" : "    ";
            view.setText(prefix + row[1] + (row[2].isEmpty() ? "" : gap + row[2]));
            return view;
        }
    }
}
