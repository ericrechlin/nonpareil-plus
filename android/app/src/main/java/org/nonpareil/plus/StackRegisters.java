/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.res.ColorStateList;
import android.text.Editable;
import android.text.TextWatcher;
import android.view.KeyEvent;
import android.view.inputmethod.EditorInfo;
import android.widget.Button;
import android.widget.EditText;
import android.widget.HorizontalScrollView;
import android.widget.TableLayout;
import android.widget.TableRow;
import android.content.res.Configuration;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.BaseAdapter;
import android.widget.CheckBox;
import android.widget.LinearLayout;
import android.widget.ListView;
import android.widget.ScrollView;
import android.widget.TextView;
import java.util.ArrayList;
import java.util.List;

/** A narrow pane scrolls as one list, including its stack/flags header.
 * A wide landscape pane keeps that header alongside the scrolling registers.
 * The stack fields, flags and registers are editable. */
final class StackRegisters extends LinearLayout {
    private final MainActivity activity;
    private final List<String[]> levels = new ArrayList<>(), flags = new ArrayList<>(), registers = new ArrayList<>();
    private final List<EditText> values = new ArrayList<>();
    private final List<Button> undos = new ArrayList<>(), sets = new ArrayList<>();
    private final List<Boolean> dirty = new ArrayList<>();
    private final List<CheckBox> checks = new ArrayList<>();
    /* The HP-15C's matrices, M and E rows in report order;
       cells has a view for each, the title for an M row. */
    private final List<String[]> matrices = new ArrayList<>();
    private final List<TextView> cells = new ArrayList<>();
    private String element = "";
    private boolean elementDirty;
    private TextView elementName;
    private EditText elementEdit;
    private Button elementUndo, elementSet;
    private TextView noteView;
    private String report, shape, note, writable = "";
    private long handle;
    private boolean updating;
    private int selected = -1;
    private boolean registerDirty;
    private EditText registerEdit;
    private Button registerSet;
    private String storage = "";
    private boolean wide, narrow;
    private ListView list;
    private RegisterAdapter adapter;

    StackRegisters(MainActivity activity) {
        super(activity);
        this.activity = activity;
        setBackgroundColor(activity.getColor(R.color.tool_surface));
    }

    boolean hasEdits() {
        return registerDirty || elementDirty || dirty.contains(true);
    }

    // A changed layout would delete the field being edited. Wait for Set
    // or Undo, then rebuild from the current report.
    private boolean layoutChanged(String next) {
        StringBuilder layout = new StringBuilder();
        boolean storage = false;
        for (String line : next.split("\n")) {
            String[] row = line.split("\t", 3);
            if (row.length != 3) continue;
            if ("R".equals(row[0])) storage = true;
            else layout.append(row[0]).append(row[1]).append('\n');
        }
        return !layout.append(!storage).toString().equals(shape);
    }

    void refresh(long h) {
        handle = h;
        refresh(MainActivity.userRegisters(h));
    }

    private void reread() {
        report = null;
        refresh(handle);
    }

    /** Write a value; show why it was refused. */
    private boolean set(char kind, String label, String value) {
        String why = MainActivity.registerSet(handle, kind, label, value);
        if (why.isEmpty()) return true;
        activity.dialogs.builder().setTitle("Stack and registers").setMessage(why)
            .setPositiveButton("OK", null).show();
        return false;
    }

    private void copy() {
        String text = MainActivity.registerClipboard(handle).replace("\r\n", "\n");
        ClipboardManager clipboard = (ClipboardManager)activity.getSystemService(Context.CLIPBOARD_SERVICE);
        if (clipboard != null && !text.isEmpty())
            clipboard.setPrimaryClip(ClipData.newPlainText("Stack and registers", text));
    }

    private boolean writable(int record) {
        return record < writable.length() && writable.charAt(record) == '1';
    }

    void refresh(String next) {
        if (next.equals(report) || (hasEdits() && layoutChanged(next))) return;
        writable = MainActivity.registerWritable(handle);
        // R rows form a suffix. Keystrokes usually change just the stack.
        int start = next.indexOf("\nR\t");
        String nextStorage = start < 0 ? "" : next.substring(start+1);
        boolean storageChanged = !storage.equals(nextStorage);
        report = next;
        if (storageChanged) {
            storage = nextStorage;
            registers.clear();
            if (!storage.isEmpty())
                for (String line : storage.split("\n")) registers.add(line.split("\t",3));
        }
        levels.clear();
        flags.clear();
        matrices.clear();
        note = null;
        StringBuilder layout = new StringBuilder();
        String left = start >= 0 ? report.substring(0,start) : report;
        for (String line : left.split("\n")) {
            String[] row = line.split("\t", 3);
            if (row.length != 3) continue;
            switch (row[0]) {
            case "S": levels.add(row); break;
            case "F": flags.add(row); break;
            case "N": note = row[2]; break;
            case "M": case "E": matrices.add(row); break;
            }
            layout.append(row[0]).append(row[1]).append('\n');
        }
        layout.append(registers.isEmpty());
        if (!layout.toString().equals(shape)) {
            shape = layout.toString();
            build();
        } else if (storageChanged) {
            adapter.notifyDataSetChanged();
        }
        updateFields();
    }

    private void updateFields() {
        updating = true;
        if (note != null && !note.contentEquals(noteView.getText())) noteView.setText(note);
        for (int i = 0; i < levels.size(); i++) {
            String value = levels.get(i)[2];
            EditText field = values.get(i);
            /* The HP-41's X is the display, not a register, during entry. */
            boolean editable = writable(i);
            if (!levels.get(i)[1].equals("Alpha")) {
                field.setFocusableInTouchMode(editable);
                field.setFocusable(editable);
            }
            sets.get(i).setEnabled(editable);
            if (!dirty.get(i) && !value.contentEquals(field.getText())) field.setText(value);
        }
        for (int i = 0; i < flags.size(); i++) {
            CheckBox check = checks.get(i);
            check.setChecked(flags.get(i)[2].equals("1"));
            check.setEnabled(writable(levels.size() + (note != null ? 1 : 0) + i));
            check.jumpDrawablesToCurrentState();
        }
        showRegister();
        for (int i = 0; i < matrices.size(); i++) {
            String value = matrices.get(i)[2];
            if (!value.contentEquals(cells.get(i).getText())) cells.get(i).setText(value);
        }
        showElement();
        updating = false;
    }

    /** The record of matrix row i in the writable mask. */
    private int matrixRecord(int i) {
        return levels.size() + flags.size() + (note != null ? 1 : 0) + i;
    }

    private void showElement() {
        if (elementEdit == null) return;
        int at = -1;
        for (int i = 0; i < matrices.size(); i++) {
            if (!matrices.get(i)[0].equals("E")) continue;
            boolean on = matrices.get(i)[1].equals(element);
            if (on) at = i;
            cells.get(i).setBackgroundColor(on ? activity.getColor(R.color.tool_rule) : 0);
        }
        if (at < 0) elementDirty = false;
        boolean editable = at >= 0 && writable(matrixRecord(at));
        boolean was = updating;
        updating = true;
        String value = at < 0 ? "" : matrices.get(at)[2];
        if (!elementDirty && !value.contentEquals(elementEdit.getText())) elementEdit.setText(value);
        updating = was;
        ((View)elementEdit.getParent()).setVisibility(at < 0 ? GONE : VISIBLE);
        elementName.setText(at < 0 ? "" : element);
        elementEdit.setEnabled(editable);
        elementSet.setEnabled(editable);
        elementUndo.setVisibility(elementDirty ? VISIBLE : INVISIBLE);
    }

    /** Records before the registers: their indexes in the writable mask. */
    private int registerRecord(int i) {
        return matrixRecord(matrices.size()) + i;
    }

    private void showRegister() {
        if (registerEdit == null) return;
        boolean valid = selected >= 0 && selected < registers.size();
        boolean editable = valid && writable(registerRecord(selected));
        boolean was = updating;
        updating = true;
        if (!registerDirty) registerEdit.setText(valid ? registers.get(selected)[2] : "");
        updating = was;
        registerEdit.setEnabled(editable);
        registerSet.setEnabled(editable);
    }

    @Override protected void onMeasure(int w, int h) {
        boolean sideBySide = getResources().getConfiguration().orientation == Configuration.ORIENTATION_LANDSCAPE
                && MeasureSpec.getSize(w) >= activity.dp(560);
        // The full page and the 440 dp stack column have room for one line.
        boolean split = activity.stackValues == this && activity.sidePaneShowing(MainActivity.PANE_STACK)
                && MeasureSpec.getSize(w) < activity.dp(440);
        if (shape != null && (wide != sideBySide || narrow != split)) {
            wide = sideBySide;
            narrow = split;
            reflow();
        }
        super.onMeasure(w, h);
    }

    // A splitter drag changes only the layout. Keep edits that have not yet
    // reached the calculator, including the selected register or matrix cell.
    private void reflow() {
        String[] drafts = new String[values.size()];
        for (int i = 0; i < drafts.length; i++)
            if (dirty.get(i)) drafts[i] = values.get(i).getText().toString();
        int row = selected;
        String register = registerDirty ? registerEdit.getText().toString() : null;
        String cell = elementDirty ? elementEdit.getText().toString() : null;
        build();
        selected = row;
        updateFields();
        for (int i = 0; i < drafts.length; i++)
            if (drafts[i] != null) values.get(i).setText(drafts[i]);
        if (register != null) registerEdit.setText(register);
        if (cell != null) elementEdit.setText(cell);
    }

    private TextView text(String caption, boolean heading) {
        TextView view = new TextView(activity);
        view.setText(caption);
        view.setTextSize(heading ? 16 : 15);
        view.setTextColor(activity.getColor(R.color.tool_text));
        if (heading) {
            view.setTypeface(Typeface.DEFAULT_BOLD);
            view.setPadding(0,activity.dp(8),0,activity.dp(4));
        }
        return view;
    }

    private LinearLayout column() {
        LinearLayout box = new LinearLayout(activity);
        box.setOrientation(VERTICAL);
        return box;
    }

    private void build() {
        removeAllViews();
        values.clear();
        undos.clear();
        sets.clear();
        dirty.clear();
        checks.clear();
        cells.clear();
        elementEdit = null;
        elementDirty = false;
        selected = -1;
        registerDirty = false;
        setOrientation(wide ? HORIZONTAL : VERTICAL);
        int pad = activity.dp(12);
        LinearLayout fields = column();
        fields.setPadding(pad,pad,pad,pad);
        for (String[] row : levels) {
            LinearLayout line = new LinearLayout(activity);
            line.setGravity(Gravity.CENTER_VERTICAL);
            TextView label = text(row[1],false);
            line.addView(label,narrow ? new LayoutParams(0,-2,1) : new LayoutParams(activity.dp(60),-2));
            EditText value = new EditText(activity);
            value.setText(row[2]);
            value.setTextSize(15);
            value.setTextColor(activity.getColor(R.color.tool_text));
            value.setSingleLine(true);
            value.setImeOptions(EditorInfo.IME_ACTION_DONE);
            value.setId(View.generateViewId());
            label.setLabelFor(value.getId());
            value.setTypeface(Typeface.MONOSPACE);
            GradientDrawable box = new GradientDrawable();
            box.setColor(activity.getColor(R.color.module_card));
            box.setCornerRadius(activity.dp(4));
            box.setStroke(activity.dp(1),activity.getColor(R.color.tool_rule));
            value.setBackground(box);
            value.setPadding(activity.dp(8),activity.dp(4),activity.dp(8),activity.dp(4));
            if (!narrow) line.addView(value,new LayoutParams(0,-2,1));
            final int index = values.size();
            final String name = row[1];
            Button undo = new Button(activity);
            undo.setText("Undo");
            int hidden = narrow ? GONE : INVISIBLE;
            undo.setVisibility(hidden);
            Button set = new Button(activity);
            set.setText("Set");
            if (narrow) for (Button button : new Button[]{undo, set}) {
                button.setMinWidth(activity.dp(48));
                button.setMinimumWidth(activity.dp(48));
                button.setPadding(activity.dp(8),0,activity.dp(8),0);
            }
            if (name.equals("Alpha")) {
                value.setSingleLine(false);
                value.setHorizontallyScrolling(false);
                value.setKeyListener(null);
                value.setTextIsSelectable(true);
                set.setVisibility(GONE);
                undo.setVisibility(GONE);
            }
            line.addView(undo,-2,-2);
            line.addView(set,-2,-2);
            value.addTextChangedListener(new TextWatcher() {
                public void beforeTextChanged(CharSequence t, int a, int b, int c) {}
                public void onTextChanged(CharSequence t, int a, int b, int c) {}
                public void afterTextChanged(Editable t) {
                    if (updating) return;
                    dirty.set(index, true);
                    undo.setVisibility(VISIBLE);
                }
            });
            undo.setOnClickListener(v -> {
                dirty.set(index, false);
                undo.setVisibility(hidden);
                reread();
            });
            set.setOnClickListener(v -> {
                if (set('S', name, value.getText().toString())) {
                    dirty.set(index, false);
                    undo.setVisibility(hidden);
                    reread();
                }
            });
            value.setOnEditorActionListener((v, action, event) -> {
                if (action == EditorInfo.IME_ACTION_DONE ||
                    (event != null && event.getKeyCode() == KeyEvent.KEYCODE_ENTER && event.getAction() == KeyEvent.ACTION_DOWN)) {
                    set.performClick();
                    return true;
                }
                return false;
            });
            if (narrow) {
                fields.addView(line);
                fields.addView(value,new LayoutParams(-1,-2));
            } else {
                line.setPadding(0,0,0,activity.dp(4));
                fields.addView(line);
            }
            values.add(value);
            undos.add(undo);
            sets.add(set);
            dirty.add(false);
        }
        if (note != null) fields.addView(noteView = text(note,false));
        if (!flags.isEmpty()) addFlags(fields);
        if (!matrices.isEmpty()) addMatrices(fields);
        Button copy = new Button(activity);
        copy.setText("Copy to clipboard");
        copy.setOnClickListener(v -> copy());
        LinearLayout.LayoutParams copyAt = new LinearLayout.LayoutParams(-2,-2);
        copyAt.topMargin = activity.dp(8);
        fields.addView(copy,copyAt);

        list = new ListView(activity);
        list.setContentDescription("Stack and registers");
        list.setDividerHeight(0);
        LinearLayout right = column();
        if (wide) {
            ScrollView scroll = new ScrollView(activity);
            scroll.addView(fields);
            addView(scroll,registers.isEmpty() ? new LayoutParams(-1,-1) : new LayoutParams(activity.dp(440),-1));
            if (!registers.isEmpty()) addView(right,new LayoutParams(0,-1,1));
        }
        if (!registers.isEmpty()) {
            TextView title = text("Registers",true);
            title.setPadding(wide ? pad : 0,activity.dp(8),pad,activity.dp(6));
            (wide ? right : fields).addView(title);
        }
        LinearLayout editor = null;
        registerEdit = null;
        registerSet = null;
        if (!registers.isEmpty()) {
            editor = new LinearLayout(activity);
            editor.setGravity(Gravity.CENTER_VERTICAL);
            editor.setPadding(pad,activity.dp(4),pad,activity.dp(4));
            registerEdit = new EditText(activity);
            registerEdit.setHint("Tap a register");
            registerEdit.setSingleLine(true);
            registerEdit.setTypeface(Typeface.MONOSPACE);
            registerEdit.setTextColor(activity.getColor(R.color.tool_text));
            registerEdit.setImeOptions(EditorInfo.IME_ACTION_DONE);
            registerEdit.setContentDescription("Selected register's value");
            registerSet = new Button(activity);
            registerSet.setText("Set");
            editor.addView(registerEdit,new LayoutParams(0,-2,1));
            editor.addView(registerSet,-2,-2);
            registerEdit.addTextChangedListener(new TextWatcher() {
                public void beforeTextChanged(CharSequence t, int a, int b, int c) {}
                public void onTextChanged(CharSequence t, int a, int b, int c) {}
                public void afterTextChanged(Editable t) { if (!updating) registerDirty = true; }
            });
            registerSet.setOnClickListener(v -> {
                if (selected >= 0 && selected < registers.size() &&
                    set('R', registers.get(selected)[1], registerEdit.getText().toString())) {
                    registerDirty = false;
                    reread();
                }
            });
            registerEdit.setOnEditorActionListener((v, action, event) -> {
                if (action == EditorInfo.IME_ACTION_DONE) { registerSet.performClick(); return true; }
                return false;
            });
        }
        LinearLayout elements = matrices.isEmpty() ? null : elementEditor();
        if (wide) {
            right.addView(list,new LayoutParams(-1,0,1));
            if (elements != null) right.addView(elements,new LayoutParams(-1,-2));
            if (editor != null) right.addView(editor,new LayoutParams(-1,-2));
        } else {
            list.addHeaderView(fields,null,false);
            setOrientation(VERTICAL);
            addView(list,new LayoutParams(-1,0,1));
            if (elements != null) addView(elements,new LayoutParams(-1,-2));
            if (editor != null) addView(editor,new LayoutParams(-1,-2));
        }
        adapter = new RegisterAdapter();
        list.setAdapter(adapter);
        final int headers = wide ? 0 : 1;
        list.setOnItemClickListener((parent, view, position, id) -> {
            selected = position - headers;
            registerDirty = false;
            element = "";
            showElement();
            showRegister();
            adapter.notifyDataSetChanged();
        });
    }

    private TextView cell(String caption, boolean heading) {
        TextView view = text(caption,false);
        view.setTypeface(Typeface.MONOSPACE);
        view.setSingleLine(true);
        if (heading) view.setTextColor(activity.getColor(R.color.tool_secondary));
        view.setPadding(activity.dp(8),activity.dp(6),activity.dp(8),activity.dp(6));
        return view;
    }

    /* A grid for each matrix that scrolls sideways (the screen scrolls it
       up and down). */
    private void addMatrices(LinearLayout fields) {
        fields.addView(text("Matrices",true));
        TableLayout table = null;
        TableRow line = null;
        int columns = 1, filled = 0;
        for (String[] row : matrices) {
            if (row[0].equals("M")) {
                columns = Integer.parseInt(row[1]);
                filled = 0;
                TextView title = text(row[2],false);
                title.setPadding(0,activity.dp(6),0,activity.dp(2));
                fields.addView(title);
                cells.add(title);
                table = new TableLayout(activity);
                TableRow head = new TableRow(activity);
                head.addView(cell("",true));
                for (int c = 1; c <= columns; c++) head.addView(cell(Integer.toString(c),true));
                table.addView(head);
                HorizontalScrollView scroll = new HorizontalScrollView(activity);
                scroll.addView(table);
                fields.addView(scroll);
                continue;
            }
            if (table == null) continue;
            if (filled % columns == 0) {
                line = new TableRow(activity);
                line.addView(cell(Integer.toString(filled / columns + 1),true));
                table.addView(line);
            }
            filled++;
            final String name = row[1];
            TextView value = cell(row[2],false);
            value.setContentDescription("Element " + name);
            value.setOnClickListener(v -> {
                element = name;
                elementDirty = false;
                showElement();
                if (elementEdit.isEnabled()) elementEdit.selectAll();
            });
            line.addView(value);
            cells.add(value);
        }
    }

    /* The box for the selected element, pinned at the bottom like the
       registers' box, so it stays in sight above the keyboard. */
    private LinearLayout elementEditor() {
        LinearLayout editor = new LinearLayout(activity);
        editor.setGravity(Gravity.CENTER_VERTICAL);
        elementName = text("",false);
        editor.addView(elementName,activity.dp(48),-2);
        elementEdit = new EditText(activity);
        elementEdit.setHint("Tap an element");
        elementEdit.setSingleLine(true);
        elementEdit.setTextSize(15);
        elementEdit.setTypeface(Typeface.MONOSPACE);
        elementEdit.setTextColor(activity.getColor(R.color.tool_text));
        elementEdit.setImeOptions(EditorInfo.IME_ACTION_DONE);
        elementEdit.setContentDescription("Selected element's value");
        elementUndo = new Button(activity);
        elementUndo.setText("Undo");
        elementSet = new Button(activity);
        elementSet.setText("Set");
        editor.addView(elementEdit,new LayoutParams(0,-2,1));
        editor.addView(elementUndo,-2,-2);
        editor.addView(elementSet,-2,-2);
        elementEdit.addTextChangedListener(new TextWatcher() {
            public void beforeTextChanged(CharSequence t, int a, int b, int c) {}
            public void onTextChanged(CharSequence t, int a, int b, int c) {}
            public void afterTextChanged(Editable t) {
                if (updating) return;
                elementDirty = true;
                elementUndo.setVisibility(VISIBLE);
            }
        });
        elementUndo.setOnClickListener(v -> {
            elementDirty = false;
            reread();
        });
        elementSet.setOnClickListener(v -> {
            if (set('E', element, elementEdit.getText().toString())) {
                elementDirty = false;
                reread();
            }
        });
        elementEdit.setOnEditorActionListener((v, action, event) -> {
            if (action == EditorInfo.IME_ACTION_DONE ||
                (event != null && event.getKeyCode() == KeyEvent.KEYCODE_ENTER && event.getAction() == KeyEvent.ACTION_DOWN)) {
                elementSet.performClick();
                return true;
            }
            return false;
        });
        editor.setPadding(activity.dp(12),activity.dp(4),activity.dp(12),0);
        editor.setVisibility(GONE);
        return editor;
    }

    private void addFlags(LinearLayout fields) {
        fields.addView(text("Flags",true));
        boolean matrix = flags.get(0)[1].length() == 2;
        int columns = matrix ? 10 : 5;
        if (matrix) {
            LinearLayout header = new LinearLayout(activity);
            header.addView(new View(activity),activity.dp(24),1);
            for (int i = 0; i < columns; i++) {
                TextView digit = text(Integer.toString(i),false);
                digit.setGravity(Gravity.CENTER);
                header.addView(digit,new LayoutParams(0,-2,1));
            }
            fields.addView(header);
        }
        ColorStateList tint = new ColorStateList(
                new int[][]{new int[]{android.R.attr.state_checked},new int[0]},
                new int[]{activity.getColor(R.color.tool_text),activity.getColor(R.color.tool_secondary)});
        /* What each flag is for (tooltip) and the Yes/No
           question before changing one with side effects (flag_info.h). */
        java.util.Map<Integer, String[]> flagInfo = new java.util.HashMap<>();
        for (String row : MainActivity.flagTable(handle).split("\n")) {
            String[] parts = row.split("\t", -1);
            if (parts.length >= 5) flagInfo.put(Integer.parseInt(parts[0]), parts);
        }
        for (int start = 0; start < flags.size(); start += columns) {
            LinearLayout line = new LinearLayout(activity);
            line.setGravity(Gravity.CENTER_VERTICAL);
            if (matrix) line.addView(text(flags.get(start)[1],false),activity.dp(24),-2);
            for (int i = start; i < start + columns; i++) {
                LinearLayout cell = new LinearLayout(activity);
                cell.setGravity(matrix ? Gravity.CENTER : Gravity.START|Gravity.CENTER_VERTICAL);
                line.addView(cell,new LayoutParams(0,-2,1));
                if (i >= flags.size()) continue;
                String name = flags.get(i)[1];
                CheckBox check = new CheckBox(activity);
                check.setMinWidth(0);
                check.setMinimumWidth(0);
                check.setPadding(0,0,0,0);
                final int record = levels.size() + (note != null ? 1 : 0) + i;
                check.setEnabled(writable(record));
                String[] info = flagInfo.get(Integer.parseInt(name));
                if (info != null) check.setTooltipText(info[2]);
                check.setOnClickListener(v -> {
                    boolean on = check.isChecked();
                    String question = info == null ? "" : info[on ? 3 : 4].replace('\r', '\n');
                    if (question.isEmpty()) {
                        set('F', name, on ? "1" : "0");
                        reread();
                        return;
                    }
                    check.setChecked(!on); /* unchanged until the answer */
                    activity.dialogs.builder().setTitle("Stack and registers").setMessage(question)
                        .setPositiveButton("Yes", (d, w) -> { set('F', name, on ? "1" : "0"); reread(); })
                        .setNegativeButton("No", null).show();
                });
                check.setButtonTintList(tint);
                check.setTextColor(activity.getColor(R.color.tool_text));
                check.setContentDescription("Flag " + name);
                if (!matrix) check.setText(name);
                cell.addView(check,-2,activity.dp(28));
                checks.add(check);
            }
            fields.addView(line);
        }
    }

    private final class RegisterAdapter extends BaseAdapter {
        public int getCount() { return registers.size(); }
        public String[] getItem(int i) { return registers.get(i); }
        public long getItemId(int i) { return i; }
        @Override public boolean areAllItemsEnabled() { return true; }
        @Override public boolean isEnabled(int i) { return true; }
        public View getView(int i, View recycled, ViewGroup parent) {
            LinearLayout row = (LinearLayout)recycled;
            if (row == null) {
                row = new LinearLayout(activity);
                int pad = activity.dp(12);
                row.setPadding(pad,activity.dp(4),pad,activity.dp(4));
                row.addView(text("",false),activity.dp(100),-2);
                TextView value = text("",false);
                value.setTypeface(Typeface.MONOSPACE);
                row.addView(value,new LayoutParams(0,-2,1));
            }
            String[] entry = getItem(i);
            ((TextView)row.getChildAt(0)).setText(entry[1]);
            ((TextView)row.getChildAt(1)).setText(entry[2]);
            row.setBackgroundColor(activity.getColor(i == selected ? R.color.tool_rule
                                                     : i%2 == 0 ? R.color.module_card : R.color.tool_surface));
            return row;
        }
    }
}
