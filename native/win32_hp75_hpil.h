/* SPDX-License-Identifier: GPL-2.0-or-later
 * The HP-75 HP-IL Devices window. Included by win32.c after
 * the HP-75 Modules window (win32_hp75_modules.h), whose look it shares. It
 * is laid out as ILPer's window is: a box for each device on the HP-75's
 * loop, in loop order (HDRIVE1, HDRIVE2, the printer, DOSLINK), each drive
 * with On the loop, its image file, Choose..., New..., Eject and Write
 * protected, and
 * DOSLINK with its input and output files and Clear pointer (ILPer's "C").
 * A change applies at once, to the HP-75 that is open and to every one
 * opened after, and is kept in the registry (HP75_SETTINGS_KEY). The
 * devices are ILPer 2.43's (src/hp75/hp75_ilper.c); the media and the image
 * check are in hp75_hpil.c.
 */
enum { HP75IL_DRIVE_PATH = 500, HP75IL_DRIVE_ABOUT = 502, HP75IL_DRIVE_CHOOSE = 504,
       HP75IL_DRIVE_NEW = 506, HP75IL_DRIVE_EJECT = 508, HP75IL_DRIVE_PROTECT = 510,
       HP75IL_DRIVE2_ON = 512, HP75IL_DRIVE1_ON = 513, HP75IL_PRINTER_ON = 520, HP75IL_DOS_ON = 530,
       HP75IL_DOS_IN = 531, HP75IL_DOS_IN_CHOOSE = 532, HP75IL_DOS_IN_NONE = 533,
       HP75IL_DOS_OUT = 534, HP75IL_DOS_OUT_CHOOSE = 535, HP75IL_DOS_OUT_NONE = 536,
       HP75IL_DOS_CLEAR = 537, HP75IL_STATUS = 540, HP75IL_CLOSE = 541,
       HP75IL_MEDIUM_MENU = 600 };
static HWND hp75_hpil_window;
static const char hp75_hpil_title[] = "HP-75 HP-IL Devices";

/* the settings, kept for every HP-75 */
static void hp75_hpil_settings_load(np_hp75_hpil *h) {
  char value[NP_HP75_HPIL_PATH];
  hp75_setting_text("HpilDevices", value, sizeof value);
  if (!value[0]) return;   /* never changed: the folder's files, as before */
  h->devices = (unsigned)strtoul(value, NULL, 10);
  hp75_setting_text("HpilDisc1", h->disc[0], sizeof h->disc[0]);
  hp75_setting_text("HpilDisc2", h->disc[1], sizeof h->disc[1]);
  hp75_setting_text("HpilDisc1ReadOnly", value, sizeof value); h->read_only[0] = value[0] == '1';
  hp75_setting_text("HpilDisc2ReadOnly", value, sizeof value); h->read_only[1] = value[0] == '1';
  hp75_setting_text("HpilDosIn", h->dos_in, sizeof h->dos_in);
  hp75_setting_text("HpilDosOut", h->dos_out, sizeof h->dos_out);
}
static void hp75_hpil_settings_save(const np_hp75_hpil *h) {
  char value[16];
  snprintf(value, sizeof value, "%u", h->devices);
  hp75_setting_set("HpilDevices", value);
  hp75_setting_set("HpilDisc1", h->disc[0]);
  hp75_setting_set("HpilDisc2", h->disc[1]);
  hp75_setting_set("HpilDisc1ReadOnly", h->read_only[0] ? "1" : "0");
  hp75_setting_set("HpilDisc2ReadOnly", h->read_only[1] ? "1" : "0");
  hp75_setting_set("HpilDosIn", h->dos_in);
  hp75_setting_set("HpilDosOut", h->dos_out);
}

static void hp75_hpil_status(HWND w, const char *text) { SetDlgItemTextA(w, HP75IL_STATUS, text); }
static void hp75_drive_about(HWND w, int i, bool opening) {
  static uint64_t seen[2];
  uint64_t stamp = np_hp75_disc_stamp(app, i);
  if (!opening && (!stamp || stamp == seen[i])) return;
  seen[i] = stamp;
  char about[200] = "";
  np_hp75_hpil h;
  np_hp75_get_hpil(app, &h);
  if (np_hp75_hpil_refused(app) & (i ? NP_HP75_DISC2 : NP_HP75_DISC))
    snprintf(about, sizeof about, "In use by another window: this HP-75 has no HDRIVE%d.", i + 1);
  else if (!stamp) strcpy(about, "Drive busy");
  else if (*h.disc[i] && !np_hp75_check_image(h.disc[i], about, sizeof about)) strcpy(about, "Not a LIF disc image");
  SetDlgItemTextA(w, HP75IL_DRIVE_ABOUT + i, about);
}
static void hp75_hpil_refresh(HWND w) {
  np_hp75_hpil h;
  np_hp75_get_hpil(app, &h);
  for (int i = 0; i < 2; i++) {
    bool on = (h.devices & (i ? NP_HP75_DISC2 : NP_HP75_DISC)) != 0;
    SetDlgItemTextA(w, HP75IL_DRIVE_PATH + i, h.disc[i][0] ? h.disc[i] : "No medium");
    hp75_drive_about(w, i, true);
    CheckDlgButton(w, HP75IL_DRIVE_PROTECT + i, h.read_only[i] ? BST_CHECKED : BST_UNCHECKED);
    EnableWindow(GetDlgItem(w, HP75IL_DRIVE_EJECT + i), h.disc[i][0] != 0);
    EnableWindow(GetDlgItem(w, HP75IL_DRIVE_PROTECT + i), h.disc[i][0] != 0);
    for (int id = HP75IL_DRIVE_CHOOSE; id <= HP75IL_DRIVE_PROTECT; id += 2)
      if (!on) EnableWindow(GetDlgItem(w, id + i), FALSE);
      else if (id == HP75IL_DRIVE_CHOOSE || id == HP75IL_DRIVE_NEW) EnableWindow(GetDlgItem(w, id + i), TRUE);
  }
  CheckDlgButton(w, HP75IL_DRIVE1_ON, h.devices & NP_HP75_DISC ? BST_CHECKED : BST_UNCHECKED);
  CheckDlgButton(w, HP75IL_DRIVE2_ON, h.devices & NP_HP75_DISC2 ? BST_CHECKED : BST_UNCHECKED);
  CheckDlgButton(w, HP75IL_PRINTER_ON, h.devices & NP_HP75_PRINTER ? BST_CHECKED : BST_UNCHECKED);
  bool dos = (h.devices & NP_HP75_DOSLINK) != 0;
  CheckDlgButton(w, HP75IL_DOS_ON, dos ? BST_CHECKED : BST_UNCHECKED);
  SetDlgItemTextA(w, HP75IL_DOS_IN, h.dos_in[0] ? h.dos_in : "None: the HP-75 reads nothing");
  char out_text[NP_HP75_HPIL_PATH + 80];
  snprintf(out_text, sizeof out_text, "%s%s", h.dos_out[0] ? h.dos_out : "None: what the HP-75 sends is dropped",
           np_hp75_hpil_refused(app) & NP_HP75_DOSLINK ? " (output file in use: no DOSLINK here)" : "");
  SetDlgItemTextA(w, HP75IL_DOS_OUT, out_text);
  EnableWindow(GetDlgItem(w, HP75IL_DOS_IN_NONE), h.dos_in[0] != 0);
  EnableWindow(GetDlgItem(w, HP75IL_DOS_OUT_NONE), h.dos_out[0] != 0);
  EnableWindow(GetDlgItem(w, HP75IL_DOS_CLEAR), dos);
}
/* a change to the devices: the HP-75 open now, every one opened after, the registry */
static void hp75_hpil_apply(HWND w, const np_hp75_hpil *h, const char *status) {
  np_hp75_hpil_defaults(h);
  np_hp75_set_hpil(app, h);
  hp75_hpil_settings_save(h);
  hp75_hpil_refresh(w);
  hp75_hpil_status(w, status);
  InvalidateRect(GetWindow(w, GW_OWNER), NULL, FALSE);
}
static bool hp75_hpil_pick(HWND w, char *out, bool save, const char *filter) {
  char path[4096] = "";
  if (!choose(w, path, save, filter)) return false;
  if (strlen(path) >= NP_HP75_HPIL_PATH) {
    MessageBoxA(w, "The path of that file is too long.", hp75_hpil_title, MB_ICONERROR);
    return false;
  }
  snprintf(out, NP_HP75_HPIL_PATH, "%s", path);
  return true;
}
static bool hp75_hpil_is_output(HWND w, const char *path, const np_hp75_hpil *h) {
  if (!np_same_file(path, h->dos_out)) return false;
  MessageBoxA(w, "That file is the DOSLINK output.", hp75_hpil_title, MB_ICONERROR);
  return true;
}
static const char hp75_hpil_lif_filter[] = "LIF disc images (*.dat;*.lif)\0*.dat;*.lif\0All files\0*.*\0\0";
static void hp75_hpil_drive_choose(HWND w, int i) {
  np_hp75_hpil h; np_hp75_get_hpil(app, &h);
  char path[NP_HP75_HPIL_PATH], about[300], message[400];
  if (!hp75_hpil_pick(w, path, false, hp75_hpil_lif_filter)) return;
  if (hp75_hpil_is_output(w, path, &h)) return;
  if (!np_hp75_check_image(path, about, sizeof about)) {
    MessageBoxA(w, about, hp75_hpil_title, MB_ICONERROR);
    hp75_hpil_status(w, about);
    return;
  }
  snprintf(h.disc[i], sizeof h.disc[i], "%s", path);
  snprintf(message, sizeof message, "HDRIVE%d holds %s (%s).", i + 1, path, about);
  hp75_hpil_apply(w, &h, message);
}
static void hp75_hpil_drive_new(HWND w, int i) {
  HMENU media = CreatePopupMenu();
  for (unsigned m = 0; m < np_hp75_medium_count; m++)
    AppendMenuA(media, MF_STRING | (m == NP_HP75_MEDIUM_DEFAULT ? MF_DEFAULT : 0),
                HP75IL_MEDIUM_MENU + m, np_hp75_media[m].name);
  RECT r; GetWindowRect(GetDlgItem(w, HP75IL_DRIVE_NEW + i), &r);
  int chosen = (int)TrackPopupMenu(media, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, r.left, r.bottom, 0, w, NULL);
  DestroyMenu(media);
  if (chosen < HP75IL_MEDIUM_MENU) return;
  unsigned medium = (unsigned)(chosen - HP75IL_MEDIUM_MENU);
  np_hp75_hpil h; np_hp75_get_hpil(app, &h);
  char path[NP_HP75_HPIL_PATH], error[400], message[400];
  if (!hp75_hpil_pick(w, path, true, "LIF disc images (*.dat)\0*.dat\0All files\0*.*\0\0")) return;
  if (hp75_hpil_is_output(w, path, &h)) return;
  for (int d = 0; d < 2; d++)
    if (np_same_file(path, h.disc[d]) && (d != i || h.read_only[d])) {
      MessageBoxA(w, "That image is in a drive already: eject it first.", hp75_hpil_title, MB_ICONERROR);
      return;
    }
  if (!np_hp75_new_image(path, medium, error, sizeof error)) {
    MessageBoxA(w, error, hp75_hpil_title, MB_ICONERROR);
    hp75_hpil_status(w, error);
    return;
  }
  snprintf(h.disc[i], sizeof h.disc[i], "%s", path);
  h.read_only[i] = false;
  snprintf(message, sizeof message, "HDRIVE%d holds a new, empty %s: %s.", i + 1, np_hp75_media[medium].name, path);
  hp75_hpil_apply(w, &h, message);
}
static void hp75_hpil_command(HWND w, int id) {
  np_hp75_hpil h; np_hp75_get_hpil(app, &h);
  char message[400];
  for (int i = 0; i < 2; i++) {
    if (id == HP75IL_DRIVE_CHOOSE + i) { hp75_hpil_drive_choose(w, i); return; }
    if (id == HP75IL_DRIVE_NEW + i) { hp75_hpil_drive_new(w, i); return; }
    if (id == HP75IL_DRIVE_EJECT + i) {
      h.disc[i][0] = 0; h.read_only[i] = false;
      snprintf(message, sizeof message, "HDRIVE%d has no medium.", i + 1);
      hp75_hpil_apply(w, &h, message); return;
    }
    if (id == HP75IL_DRIVE_PROTECT + i) {
      h.read_only[i] = IsDlgButtonChecked(w, id) == BST_CHECKED;
      snprintf(message, sizeof message, h.read_only[i] ? "HDRIVE%d is write protected: the HP-75 reads it, and "
               "cannot change it." : "HDRIVE%d can be written.", i + 1);
      hp75_hpil_apply(w, &h, message); return;
    }
  }
  const char *assign = " ASSIGN IO names the devices again.";
  switch (id) {
  case HP75IL_DRIVE1_ON:
    h.devices ^= NP_HP75_DISC;
    snprintf(message, sizeof message, "%s%s", h.devices & NP_HP75_DISC ? "HDRIVE1 is on the loop, first." :
             "HDRIVE1 is off the loop.", assign);
    hp75_hpil_apply(w, &h, message); return;
  case HP75IL_DRIVE2_ON:
    h.devices ^= NP_HP75_DISC2;
    snprintf(message, sizeof message, "%s%s", h.devices & NP_HP75_DISC2 ? "HDRIVE2 is on the loop, after HDRIVE1." :
             "HDRIVE2 is off the loop.", assign);
    hp75_hpil_apply(w, &h, message); return;
  case HP75IL_PRINTER_ON:
    h.devices ^= NP_HP75_PRINTER;
    snprintf(message, sizeof message, "%s%s", h.devices & NP_HP75_PRINTER ? "The printer is on the loop." :
             "The printer is off the loop.", assign);
    hp75_hpil_apply(w, &h, message); return;
  case HP75IL_DOS_ON:
    h.devices ^= NP_HP75_DOSLINK;
    snprintf(message, sizeof message, "%s%s", h.devices & NP_HP75_DOSLINK ? "DOSLINK is on the loop." :
             "DOSLINK is off the loop.", assign);
    hp75_hpil_apply(w, &h, message); return;
  case HP75IL_DOS_IN_CHOOSE:
    if (!hp75_hpil_pick(w, h.dos_in, false, "All files\0*.*\0\0")) return;
    if (hp75_hpil_is_output(w, h.dos_in, &h)) return;
    hp75_hpil_apply(w, &h, "DOSLINK reads this file from its start."); return;
  case HP75IL_DOS_OUT_CHOOSE:
    if (!hp75_hpil_pick(w, h.dos_out, true, "Data files (*.dat;*.txt)\0*.dat;*.txt\0All files\0*.*\0\0")) return;
    if (np_same_file(h.dos_out, h.dos_in) || np_same_file(h.dos_out, h.disc[0]) || np_same_file(h.dos_out, h.disc[1])) {
      MessageBoxA(w, "DOSLINK cannot write a file it reads or a drive's image.", hp75_hpil_title, MB_ICONERROR);
      return;
    }
    hp75_hpil_apply(w, &h, "DOSLINK writes this file, from its start, when the HP-75 next sends."); return;
  case HP75IL_DOS_IN_NONE:
    h.dos_in[0] = 0;
    hp75_hpil_apply(w, &h, "DOSLINK has no input file."); return;
  case HP75IL_DOS_OUT_NONE:
    h.dos_out[0] = 0;
    hp75_hpil_apply(w, &h, "DOSLINK has no output file."); return;
  case HP75IL_DOS_CLEAR:
    np_hp75_doslink_clear(app);
    hp75_hpil_status(w, "Clear pointer: the next read starts the input file again, and the next write "
                        "starts the output file over (CLEAR LOOP does the same).");
    return;
  }
}
static LRESULT CALLBACK hp75_hpilproc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_CREATE) {
    modules_control(w, "STATIC", "The HP-IL loop in order, after any Large Screen. ASSIGN IO names the devices, for "
                    "example D1, D2, PR and DL.", 0, 12, 8, 692, 24, 0);
    static const int drive_y[2] = {36, 138};
    for (int i = 0; i < 2; i++) {
      int y = drive_y[i];
      modules_control(w, "BUTTON", i ? "HDRIVE2: a drive" : "HDRIVE1: a drive", BS_GROUPBOX, 12, y, 692, 96, 0);
      modules_control(w, "BUTTON", "On the loop", BS_AUTOCHECKBOX | WS_TABSTOP, 560, y + 22, 132, 22,
                      i ? HP75IL_DRIVE2_ON : HP75IL_DRIVE1_ON);
      modules_control(w, "STATIC", "No medium", SS_PATHELLIPSIS | SS_NOPREFIX, 24, y + 24, 524, 20, HP75IL_DRIVE_PATH + i);
      modules_control(w, "STATIC", "", SS_ENDELLIPSIS | SS_NOPREFIX, 24, y + 44, 668, 18, HP75IL_DRIVE_ABOUT + i);
      modules_control(w, "BUTTON", "Choose...", WS_TABSTOP, 24, y + 62, 96, 26, HP75IL_DRIVE_CHOOSE + i);
      modules_control(w, "BUTTON", "New...", WS_TABSTOP, 128, y + 62, 96, 26, HP75IL_DRIVE_NEW + i);
      modules_control(w, "BUTTON", "Eject", WS_TABSTOP, 232, y + 62, 96, 26, HP75IL_DRIVE_EJECT + i);
      modules_control(w, "BUTTON", "Write protected", BS_AUTOCHECKBOX | WS_TABSTOP, 344, y + 64, 180, 22, HP75IL_DRIVE_PROTECT + i);
    }
    modules_control(w, "BUTTON", "LPRTER1: the printer", BS_GROUPBOX, 12, 240, 692, 52, 0);
    modules_control(w, "BUTTON", "On the loop: it prints on the printer paper", BS_AUTOCHECKBOX | WS_TABSTOP, 24, 262, 400, 22, HP75IL_PRINTER_ON);
    modules_control(w, "BUTTON", "DOSLINK: files on this computer", BS_GROUPBOX, 12, 298, 692, 158, 0);
    modules_control(w, "BUTTON", "On the loop", BS_AUTOCHECKBOX | WS_TABSTOP, 560, 320, 132, 22, HP75IL_DOS_ON);
    modules_control(w, "STATIC", "PRINTER IS sends to the output file; the I/O ROM's ENTER reads the input file.", 0, 24, 322, 524, 20, 0);
    modules_control(w, "STATIC", "In:", 0, 24, 352, 36, 20, 0);
    modules_control(w, "STATIC", "", SS_PATHELLIPSIS | SS_NOPREFIX, 60, 352, 424, 20, HP75IL_DOS_IN);
    modules_control(w, "BUTTON", "Choose...", WS_TABSTOP, 492, 347, 96, 26, HP75IL_DOS_IN_CHOOSE);
    modules_control(w, "BUTTON", "None", WS_TABSTOP, 596, 347, 96, 26, HP75IL_DOS_IN_NONE);
    modules_control(w, "STATIC", "Out:", 0, 24, 384, 36, 20, 0);
    modules_control(w, "STATIC", "", SS_PATHELLIPSIS | SS_NOPREFIX, 60, 384, 424, 20, HP75IL_DOS_OUT);
    modules_control(w, "BUTTON", "Choose...", WS_TABSTOP, 492, 379, 96, 26, HP75IL_DOS_OUT_CHOOSE);
    modules_control(w, "BUTTON", "None", WS_TABSTOP, 596, 379, 96, 26, HP75IL_DOS_OUT_NONE);
    modules_control(w, "BUTTON", "Clear pointer", WS_TABSTOP, 60, 414, 140, 26, HP75IL_DOS_CLEAR);
    modules_control(w, "STATIC", "A change applies at once, to this HP-75 and every one opened after.", 0, 12, 466, 596, 40, HP75IL_STATUS);
    modules_control(w, "BUTTON", "Close", WS_TABSTOP, 616, 470, 88, 30, HP75IL_CLOSE);
    hp75_hpil_refresh(w);
    SetTimer(w, 1, 250, NULL);
    return 0;
  }
  if (msg == WM_TIMER && IsWindowVisible(w) && np_is_hp75(app)) {
    for (int i = 0; i < 2; i++) hp75_drive_about(w, i, false);
    return 0;
  }
  if (msg == WM_SHOWWINDOW && wp) hp75_hpil_refresh(w);
  if (msg == WM_COMMAND && app && np_is_hp75(app)) {
    int id = LOWORD(wp);
    if (id == HP75IL_CLOSE || id == IDCANCEL) { DestroyWindow(w); return 0; }
    if (HIWORD(wp) == BN_CLICKED) { hp75_hpil_command(w, id); return 0; }
  }
  if (msg == WM_DESTROY) { hp75_hpil_window = NULL; return 0; }
  return DefWindowProc(w, msg, wp, lp);
}
static void hp75_hpil_show(HWND owner) {
  if (!IsWindow(hp75_hpil_window)) {
    RECT r = {0, 0, 716, 512};
    AdjustWindowRectEx(&r, (DWORD)np_ux_tool_style(np_ux_tools[NP_UX_HP75_HPIL].frame), FALSE, (DWORD)np_ux_tool_ex_style());
    hp75_hpil_window = tool_create(owner, NP_UX_HP75_HPIL, "NonpareilHp75Hpil", NULL, 180, 160,
                                   r.right - r.left, r.bottom - r.top, WS_VISIBLE, NULL);
  }
  ShowWindow(hp75_hpil_window, SW_SHOW);
  SetForegroundWindow(hp75_hpil_window);
  SetFocus(GetNextDlgTabItem(hp75_hpil_window, NULL, FALSE));
}
