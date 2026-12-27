/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

import android.graphics.Color;
import android.graphics.Typeface;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.*;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/** A virtualized, selectable program or CPU listing, backed by the live core. */
final class DebuggerListing extends LinearLayout {
    private final MainActivity activity;
    private final boolean program;
    private final Button[] actions = new Button[7];
    private final Spinner catalog;
    private final CheckBox master;
    private final StackRegisters stack;
    private final ListView list;
    private final TextView status;
    private LinearLayout heading;
    private final Rows adapter = new Rows();
    private final List<String[]> rows = new ArrayList<>(), programs = new ArrayList<>();
    private final Map<Integer, String> marks = new HashMap<>();
    private String version = "", rowText = "", position = "", markText = "";
    private static final int[] KEYS = {KeyEvent.KEYCODE_F5, KeyEvent.KEYCODE_F11, KeyEvent.KEYCODE_F7,
        KeyEvent.KEYCODE_F8, KeyEvent.KEYCODE_F9, KeyEvent.KEYCODE_F6, KeyEvent.KEYCODE_F2};
    @Override public boolean dispatchKeyEvent(KeyEvent event) {
        if (event.hasNoModifiers()) {
            for (int i = 0; i < KEYS.length; i++) if (event.getKeyCode() == KEYS[i]) {
                if (event.getAction() == KeyEvent.ACTION_DOWN && event.getRepeatCount() == 0 && actions[i].isEnabled())
                    actions[i].performClick();
                return true;
            }
            if (!program && list.hasFocus() && (event.getKeyCode() == KeyEvent.KEYCODE_MOVE_HOME ||
                    event.getKeyCode() == KeyEvent.KEYCODE_ENTER)) {
                if (event.getAction() == KeyEvent.ACTION_DOWN && event.getRepeatCount() == 0) {
                    if (event.getKeyCode() == KeyEvent.KEYCODE_MOVE_HOME) browse(-1);
                    else for (String[] row : rows)
                        if (Integer.parseInt(row[0]) == cursor && Integer.parseInt(row[5]) == cursorBank &&
                                Integer.parseInt(row[7]) >= 0) { browse(Integer.parseInt(row[7])); break; }
                }
                return true;
            }
        }
        return super.dispatchKeyEvent(event);
    }
    private void browse(int address) {
        origin = address;
        if (origin < 0) position = "";
        rowText = "";
        cursor = -1;
        refresh(handle);
    }
    private long handle;
    private int scope, origin = -1, cursor = -1, cursorBank, pc, bank;

    DebuggerListing(MainActivity activity, boolean program) {
        super(activity);
        this.activity = activity;
        this.program = program;
        setOrientation(VERTICAL);
        setBackgroundColor(activity.getColor(R.color.tool_surface));
        catalog = new Spinner(activity);
        addView(catalog);
        catalog.setVisibility(GONE);
        catalog.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            public void onNothingSelected(AdapterView<?> parent) {}
            public void onItemSelected(AdapterView<?> parent, View v, int i, long id) {
                if (i >= programs.size() || i != catalog.getSelectedItemPosition())
                    return;
                int key = Integer.parseInt(programs.get(i)[0]);
                if (scope != key) {
                    scope = key;
                    cursor = -1;
                    version = "";
                    refresh(handle);
                }
            }
        });
        String[] names = {"Run", "Break", "Into", "Over", "Out", "To cursor", "Breakpoint"};
        LinearLayout bar = null;
        for (int i = 0; i < actions.length; i++) {
            if (i == 0 || i == 4) {
                bar = new LinearLayout(activity);
                addView(bar);
            }
            final int action = i;
            Button b = actions[i] = new Button(activity);
            b.setAllCaps(false);
            b.setText(names[i]);
            b.setTooltipText(names[i] + " F" + (KEYS[i] - KeyEvent.KEYCODE_F1 + 1));
            b.setTextSize(13);
            b.setMinWidth(0);
            b.setPadding(0, 0, 0, 0);
            bar.addView(b, new LayoutParams(0, activity.dp(48), 1));
            b.setOnClickListener(v -> execute(action, cursor));
        }
        if (!program) {
            Button inspect = new Button(activity);
            inspect.setAllCaps(false);
            inspect.setText("Inspect");
            bar.addView(inspect, new LayoutParams(0, activity.dp(48), 1));
            inspect.setOnClickListener(v -> inspect());
        }
        LinearLayout switches = new LinearLayout(activity);
        addView(switches);
        master = new CheckBox(activity);
        master.setText("Enable breakpoints");
        master.setTextColor(activity.getColor(R.color.tool_text));
        switches.addView(master);
        master.setOnClickListener(v -> execute(7, master.isChecked() ? 1 : 0));
        CheckBox showStack = new CheckBox(activity);
        showStack.setText("Stack and registers");
        showStack.setTextColor(activity.getColor(R.color.tool_text));
        switches.addView(showStack);
        status = new TextView(activity);
        status.setTextColor(activity.getColor(R.color.tool_text));
        addView(status);
        if (program) addView(heading = ProgramSteps.heading(activity, true));
        list = new ListView(activity);
        list.setAdapter(adapter);
        addView(list, new LayoutParams(-1, 0, 2));
        list.setOnItemClickListener((parent, view, index, id) -> {
            String[] row = rows.get(index);
            cursor = "1".equals(row[4]) ? Integer.parseInt(row[0]) : -1;
            cursorBank = program ? scope : Integer.parseInt(row[5]);
            adapter.notifyDataSetChanged();
            refresh(handle);
        });
        stack = new StackRegisters(activity);
        addView(stack, new LayoutParams(-1, 0, 1));
        stack.setVisibility(GONE);
        showStack.setOnClickListener(v -> {
            stack.setVisibility(showStack.isChecked() ? VISIBLE : GONE);
            refresh(handle);
        });
    }

    private EditText hexField(LinearLayout content, String hint, String initial) {
        EditText field = new EditText(activity);
        field.setSingleLine();
        field.setHint(hint);
        field.setText(initial);
        field.setContentDescription(hint);
        content.addView(field);
        return field;
    }
    /* hex, or on the HP-75 a name the debugger knows (EDFILE, DISP) */
    private int hex(EditText field) {
        return MainActivity.debugResolve(handle, field.getText().toString().trim());
    }
    private void inspect() {
        ScrollView scroll = new ScrollView(activity);
        LinearLayout content = new LinearLayout(activity);
        content.setPadding(activity.dp(12), 0, activity.dp(12), 0);
        content.setOrientation(VERTICAL);
        scroll.addView(content);
        String[] options = report(9).split("\t");
        /* a page is 16 words, or the HP-75's 256 bytes */
        final int pageSize = options.length > 4 ? Integer.parseInt(options[4]) : 16;
        final boolean bytes = pageSize > 16;
        EditText address = hexField(content, bytes ? "Address (hex or name)" : "Address (hex)",
            String.format(java.util.Locale.ROOT, "%04X", cursor >= 0 ? cursor : pc));
        address.setTag(CalculatorDialogs.DESTINATION);
        Spinner format = new Spinner(activity);
        format.setAdapter(new ArrayAdapter<>(activity, android.R.layout.simple_spinner_dropdown_item,
            activity.registerEditor.supportedFormats()));
        format.setSelection(activity.registerEditor.format);
        format.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            public void onNothingSelected(AdapterView<?> parent) {}
            public void onItemSelected(AdapterView<?> parent, View view, int i, long id) {
                activity.registerEditor.selectFormat(i);
            }
        });
        if (!bytes)
            content.addView(format);
        EditText value = hexField(content, bytes ? "RAM bytes (hex)" : "RAM word (hex)", "");
        android.app.AlertDialog dialog = activity.dialogs.builder()
            .setTitle("Inspect execution and memory").setView(scroll).create();
        TextView output = new TextView(activity);
        output.setTypeface(Typeface.MONOSPACE);
        output.setTextIsSelectable(true);
        boolean recording = "1".equals(options[2]);
        String[] labels = {"Go to code", "Show PC", "Follow target", "Set PC at cursor", "Show RAM",
            "Write RAM", "Last instructions", "Calls and returns", recording ? "Stop profile" : "Start profile",
            "View profile", "Return addresses"};
        String[] selected = null;
        for (String[] row : rows)
            if (Integer.parseInt(row[0]) == cursor && Integer.parseInt(row[5]) == cursorBank)
                selected = row;
        final int target = selected == null ? -1 : Integer.parseInt(selected[7]);
        LinearLayout buttons = null;
        for (int i = 0; i < labels.length; i++) {
            if (i % 2 == 0) {
                buttons = new LinearLayout(activity);
                content.addView(buttons);
            }
            final int action = i;
            Button b = new Button(activity);
            b.setText(labels[i]);
            b.setAllCaps(false);
            buttons.addView(b, new LayoutParams(0, -2, 1));
            if (i == 2)
                b.setEnabled(target >= 0);
            if (i == 3 || i == 5)
                b.setEnabled(!MainActivity.running(handle) && (i != 3 || selected != null));
            b.setOnClickListener(v -> {
                if (!activity.dialogs.current(dialog)) return;
                int at = hex(address);
                if ((action == 0 || action == 4 || action == 5) && at < 0) {
                    address.setError(bytes ? "Enter a hexadecimal address or a known name" : "Enter a hexadecimal address");
                    return;
                }
                if (action <= 3) {
                    if (action == 3 && !MainActivity.debugAction(handle, false, 8, cursorBank, cursor)) {
                        output.setText("PC write rejected");
                        return;
                    }
                    origin = action == 0 ? at : action == 2 ? target : -1;
                    if (origin < 0)
                        position = "";
                    cursor = -1;
                    rowText = "";
                    dialog.dismiss();
                    refresh(handle);
                    return;
                }
                if (action == 4 || action == 5) {
                    if (action == 5 && !MainActivity.debugWriteRam(handle, at, value.getText().toString())) {
                        value.setError(bytes ? "Write rejected. Enter hexadecimal bytes for installed RAM (8000 up), with the calculator stopped."
                                             : "Write rejected. Check the address and hexadecimal word.");
                        return;
                    }
                    if (action == 5) value.setText("");
                    output.setText(MainActivity.debugViewText(
                        handle, false, 8, at, format.getSelectedItemPosition(), true));
                } else if (action == 8) {
                    MainActivity.debugAction(handle, false, 9, 0, recording ? 0 : 1);
                    dialog.dismiss();
                    inspect();
                } else if (action == 6 || action == 7) {
                    if (MainActivity.running(handle))
                        MainActivity.debugAction(handle, false, 1, 0, -1);
                    activity.debuggerExecuted();
                    int kind = action == 6 ? 5 : 6;
                    String snapshot = report(kind);
                    activity.dialogs.builder()
                        .setTitle(labels[action])
                        .setItems(snapshot.split("\n"),
                            (d, index) -> {
                                String addr = MainActivity.debugViewText(
                                    handle, false, 10, action == 7 ? 1 : 0, index, true);
                                if (addr != null && !addr.isEmpty() && snapshot.equals(report(kind))) {
                                    origin = Integer.parseInt(addr);
                                    cursor = -1;
                                    rowText = "";
                                    dialog.dismiss();
                                    refresh(handle);
                                } else
                                    output.setText("Recorded instruction is outside the current mapping.");
                            })
                        .show();
                } else
                    output.setText(report(action == 10 ? 11 : 7));
            });
        }
        if (bytes) {
            /* the HP-75's write watches: the address field takes an address or
               name with +count or -last, or a register (R52) */
            LinearLayout watches = new LinearLayout(activity);
            content.addView(watches);
            for (String command : new String[]{"Watch writes", "Clear watches"}) {
                Button b = new Button(activity);
                b.setText(command);
                b.setAllCaps(false);
                watches.addView(b, new LayoutParams(0, -2, 1));
                b.setOnClickListener(v -> {
                    if (activity.dialogs.current(dialog)) output.setText(MainActivity.debugWatch(handle,
                        command.equals("Clear watches") ? "clear" : address.getText().toString().trim()));
                });
            }
        }
        int pages = (Integer.parseInt(options[3]) + pageSize - 1) / pageSize;
        if (pages > 0) {
            EditText page = hexField(content, "RAM page (1–" + pages + ")", "1");
            page.setInputType(android.text.InputType.TYPE_CLASS_NUMBER);
            LinearLayout navigation = new LinearLayout(activity);
            content.addView(navigation);
            for (String command : new String[]{"Previous", "Go to page", "Next"}) {
                Button b = new Button(activity);
                b.setText(command);
                b.setAllCaps(false);
                navigation.addView(b, new LayoutParams(0,-2,1));
                b.setOnClickListener(v -> {
                    if (!activity.dialogs.current(dialog)) return;
                    int index;
                    try { index = Integer.parseInt(page.getText().toString()); }
                    catch (NumberFormatException ex) { page.setError("Enter a decimal page"); return; }
                    if (command.equals("Previous")) index--;
                    if (command.equals("Next")) index++;
                    if (index < 1 || index > pages) { page.setError("Page outside data memory"); return; }
                    if (value.length() != 0) { value.setError("Finish the RAM edit before changing pages."); return; }
                    int start = (index - 1) * pageSize;
                    page.setText(String.valueOf(index));
                    address.setText(Integer.toHexString(start));
                    output.setText(MainActivity.debugViewText(handle,false,8,start,format.getSelectedItemPosition(),true));
                });
            }
        }
        String[] events = {"41 interval timer", "41 clock alarm", "Watch alarm", "Watch wake"};
        for (int i = 0; i < events.length; i++) {
            final int bit = 1 << i;
            if ((Integer.parseInt(options[0]) & bit) == 0)
                continue;
            CheckBox box = new CheckBox(activity);
            box.setText(events[i]);
            box.setChecked((Integer.parseInt(options[1]) & bit) != 0);
            box.setOnClickListener(v -> {
                if (activity.dialogs.current(dialog))
                    MainActivity.debugAction(handle, false, 10, bit, box.isChecked() ? 1 : 0);
            });
            content.addView(box);
        }
        String[] tools = {"RAM listing", "Stack and registers", "Program memory", "HP-41 memory editor", "ROM pages"};
        for (int i = 0; i < tools.length; i++) {
            /* the RAM listing is of register words; the HP-75's bytes are in Show RAM */
            if ((i == 0 && (Integer.parseInt(options[3]) == 0 || bytes)) ||
                (i == 2 && !MainActivity.progmemSupported(handle)) ||
                (i >= 3 && (MainActivity.capabilities(handle) & 1) == 0)) continue;
            final int tool = i;
            Button button = new Button(activity);
            button.setAllCaps(false);
            button.setText(tools[i]);
            button.setOnClickListener(v -> { dialog.dismiss(); activity.inspectTool(tool); });
            content.addView(button);
        }
        content.addView(output);
        /* the output is below every button: bring it into view when it changes */
        output.addTextChangedListener(new android.text.TextWatcher() {
            public void beforeTextChanged(CharSequence t, int a, int b, int c) {}
            public void onTextChanged(CharSequence t, int a, int b, int c) {}
            public void afterTextChanged(android.text.Editable e) {
                scroll.post(() -> scroll.smoothScrollTo(0, output.getTop()));
            }
        });
        dialog.setButton(android.app.AlertDialog.BUTTON_NEGATIVE, "Close", (d, w) -> d.dismiss());
        dialog.show();
    }

    private void execute(int action, int address) {
        if (!MainActivity.debugAction(handle, program, action, program ? scope : cursorBank, address))
            Toast.makeText(activity, "Debugger command unavailable", Toast.LENGTH_SHORT).show();
        activity.debuggerExecuted();
        refresh(handle);
    }
    private String report(int kind) {
        return MainActivity.debugViewText(handle, program, kind, scope, cursor, !rows.isEmpty());
    }
    private static void parse(List<String[]> output, String data) {
        output.clear();
        if (data != null && !data.isEmpty())
            for (String line : data.split("\n")) output.add(line.split("\t", -1));
    }
    private void catalog() {
        parse(programs, report(2));
        List<String> names = new ArrayList<>();
        for (String[] entry : programs) names.add(entry[1]);
        ArrayAdapter<String> choices =
            new ArrayAdapter<>(activity, android.R.layout.simple_spinner_dropdown_item, names);
        catalog.setAdapter(choices);
        catalog.setVisibility(names.isEmpty() ? GONE : VISIBLE);
    }
    boolean hasEdits() { return stack.hasEdits(); }

    void refresh(long nextHandle) {
        if (nextHandle == 0)
            return;
        if (handle != nextHandle) {
            handle = nextHandle;
            origin = -1;
            version = position = rowText = "";
            cursor = -1;
        }
        String state = report(0);
        if (state == null)
            return;
        String[] fields = state.split("\t", -1);
        String here = fields[0] + "/" + fields[1];
        boolean moved = !here.equals(position), edited = !version.equals(fields[2]);
        int previousScope = scope;
        bank = Integer.parseInt(fields[0]);
        pc = Integer.parseInt(fields[1]);
        if (moved) {
            origin = -1;
            position = here;
            scope = cursorBank = bank;
            cursor = pc;
        }
        boolean readRows = !program || edited || previousScope != scope;
        version = fields[2];
        if (program && edited)
            catalog();
        if (program && (edited || moved))
            for (int i = 0; i < programs.size(); i++)
                if (Integer.parseInt(programs.get(i)[0]) == scope)
                    catalog.setSelection(i);
        boolean changed = moved;
        if (readRows) {
            String data = !program && origin >= 0
                ? MainActivity.debugViewText(handle, false, 4, origin, -1, true)
                : report(1);
            if (data == null)
                data = "";
            if (changed || !data.equals(rowText)) {
                parse(rows, data);
                rowText = data;
                changed = true;
            }
        }
        if (program) {
            String data = report(3);
            if (data != null && !data.equals(markText)) {
                markText = data;
                marks.clear();
                changed = true;
                if (!data.isEmpty())
                    for (String line : data.split("\n")) {
                        String[] pair = line.split("\t");
                        marks.put(Integer.parseInt(pair[0]), pair[1]);
                    }
            }
        }
        if (changed) {
            boolean valid = false;
            for (int i = 0; i < rows.size(); i++) {
                String[] row = rows.get(i);
                if (Integer.parseInt(row[0]) == cursor && (program || cursorBank == Integer.parseInt(row[5]))) {
                    valid = "1".equals(row[4]);
                    if (moved && (i < list.getFirstVisiblePosition() || i > list.getLastVisiblePosition()))
                        list.setSelection(i);
                    break;
                }
            }
            if (!valid)
                cursor = -1;
            adapter.notifyDataSetChanged();
        }
        if (program) ProgramSteps.name(heading, (MainActivity.capabilities(handle) & 1) != 0);
        int mask = Integer.parseInt(report(0).split("\t")[3]);
        for (int i = 0; i < actions.length; i++) actions[i].setEnabled((mask & (1 << i)) != 0);
        master.setChecked("1".equals(fields[4]));
        master.setEnabled((mask & (1 << 7)) != 0);
        String location = program
            ? "Step " + ProgramSteps.number(pc, rows.isEmpty() ? "" : rows.get(0)[1]) + (pc == 0 ? " (top of program)" : "") + " · " + fields[10]
            : (fields.length > 10 && !fields[10].isEmpty() ? fields[10]
                   : String.format(java.util.Locale.ROOT, "%d#%04X", bank + 1, pc))
                  + " · Cycle " + fields[7] + " (+" + fields[8] + ")";
        status.setText(program && rows.isEmpty() ? "No stored steps"
                                                 : ("1".equals(fields[5]) ? "Running" : "Stopped") + " · "
                    + location + (fields[9].isEmpty() ? "" : " · " + fields[9]));
        if (stack.getVisibility() == VISIBLE)
            stack.refresh(handle);
    }
    private final class Rows extends BaseAdapter {
        public int getCount() {
            return rows.size();
        }
        public Object getItem(int i) {
            return rows.get(i);
        }
        public long getItemId(int i) {
            return i;
        }
        public View getView(int i, View convert, ViewGroup parent) {
            LinearLayout line = (LinearLayout) convert;
            if (line == null && program) {
                line = ProgramSteps.row(activity, true);
                line.setMinimumHeight(activity.dp(48));
            } else if (line == null) {
                line = new LinearLayout(activity);
                line.setGravity(Gravity.CENTER_VERTICAL);
                line.setMinimumHeight(activity.dp(48));
                int[] widths = {20, 20, 72, 0, 72};
                for (int j = 0; j < widths.length; j++) {
                    TextView cell = new TextView(activity);
                    if (j == 2 || j == 4) {
                        cell.setTypeface(Typeface.MONOSPACE);
                        cell.setGravity(Gravity.END);
                    }
                    if (j == 3)
                        cell.setPadding(activity.dp(8), 0, 0, 0);
                    line.addView(cell, new LayoutParams(activity.dp(widths[j]), -2, j == 3 ? 1 : 0));
                }
            }
            String[] row = rows.get(i);
            int address = Integer.parseInt(row[0]), rowBank = program ? scope : Integer.parseInt(row[5]);
            String mark = program ? marks.get(address) : row[6];
            String[] values = {address == pc && bank == rowBank ? "▶︎" : "",
                "*".equals(mark)       ? "⬤"
                    : "-".equals(mark) ? "◯"
                                         : "",
                row[1], row[program ? 3 : 2], row[program ? 2 : 3]};
            for (int j = 0; j < values.length; j++) {
                TextView cell = (TextView) line.getChildAt(j);
                cell.setText(values[j]);
                cell.setTextColor(j == 0 ? 0xff23814d
                        : j == 1         ? 0xffb52b3e
                                         : activity.getColor(R.color.tool_text));
            }
            line.setBackgroundColor(
                cursor == address && cursorBank == rowBank ? 0x443f94cc : Color.TRANSPARENT);
            return line;
        }
    }
}
