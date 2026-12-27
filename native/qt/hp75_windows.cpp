// SPDX-License-Identifier: GPL-2.0-or-later
#include "settings.h"
#include "hp75_windows.h"
#include "face_widget.h"
#include <QDir>
#include <cstdio>
#include <cstring>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QMenu>
#include <QSettings>
#include <QStandardPaths>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QMessageBox>
#include <QVBoxLayout>

namespace npq {
namespace {
const char *const kTitle = "HP-75 Modules";
}

Hp75ModulesWindow::Hp75ModulesWindow(FaceWidget *face, QWidget *parent) : QDialog(parent), face_(face) {
  setWindowTitle(tr(kTitle));
  auto *top = new QVBoxLayout(this);
  top->addWidget(new QLabel(tr("The HP-75C's three front ports, left to right.")));
  auto *ports = new QGridLayout;
  for (int p = 0; p < 3; p++) {
    auto *box = new QGroupBox(tr("Port %1").arg(p + 1));
    auto *l = new QVBoxLayout(box);
    labels_[p] = new QLabel(tr("Empty"));
    choices_[p] = new QComboBox;
    load_[p] = new QPushButton(tr("Load"));
    remove_[p] = new QPushButton(tr("Remove"));
    l->addWidget(labels_[p]);
    l->addWidget(choices_[p]);
    auto *row = new QHBoxLayout;
    row->addWidget(load_[p]);
    row->addWidget(remove_[p]);
    l->addLayout(row);
    ports->addWidget(box, 0, p);
    connect(load_[p], &QPushButton::clicked, this, [this, p] { ask(p + 1); });
    connect(remove_[p], &QPushButton::clicked, this, [this, p] {
      char label[96];
      npq_hp75_port_label(face_->app(), p + 1, label, sizeof label);
      const bool diag = npq_hp75_diagnostic(face_->app(), p + 1, nullptr);
      if (QMessageBox::question(this, tr(kTitle), tr("Remove %1 from port %2?\n\n%3").arg(label).arg(p + 1)
              .arg(diag ? tr("The HP-75 restarts in normal mode.")
                        : tr("The HP-75 is turned off for the change and on again, as a real one must be. Its memory is kept."))) == QMessageBox::Yes) {
        const QString why = remove(p + 1);
        if (!why.isEmpty()) QMessageBox::critical(this, tr(kTitle), why);
      }
    });
  }
  top->addLayout(ports);
  auto *mem = new QGroupBox(tr("Memory slot: 8 KB memory module"));
  auto *ml = new QHBoxLayout(mem);
  memory_ = new QLabel;
  memoryButton_ = new QPushButton;
  ml->addWidget(memory_, 1);
  ml->addWidget(memoryButton_);
  top->addWidget(mem);
  auto *pod = new QGroupBox(tr("Expansion Pod (HP 82718A)"));
  auto *pl = new QHBoxLayout(pod);
  pod_ = new QLabel;
  podSize_ = new QComboBox;
  podSize_->addItems({tr("32 KB"), tr("64 KB")});
  podButton_ = new QPushButton;
  pl->addWidget(pod_, 1);
  pl->addWidget(podSize_);
  pl->addWidget(podButton_);
  top->addWidget(pod);
  status_ = new QLabel(tr("Changes are made with the HP-75 off, as on a real one: it is turned off (SHIFT ATTN) for the change and on again. "
                          "Its memory is kept, unless the memory module comes out."));
  status_->setWordWrap(true);
  top->addWidget(status_);
  connect(memoryButton_, &QPushButton::clicked, this, [this] {
    const bool in = !npq_hp75_ram_module(face_->app());
    if (!in && QMessageBox::warning(this, tr(kTitle), tr("Take the 8 KB memory module out?\n\nThe HP-75 loses its memory, as a real one does: its programs and files are cleared, and it starts again and asks for the time."),
                                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
    const QString why = memoryModule(in);
    if (!why.isEmpty()) QMessageBox::critical(this, tr(kTitle), why);
  });
  connect(podButton_, &QPushButton::clicked, this, [this] {
    if (npq_hp75_pod(face_->app())) {
      if (QMessageBox::warning(this, tr(kTitle), tr("Take the Expansion Pod away?\n\nThe files on its electronic disc (\":XMEM\") are lost. The HP-75's own memory is kept."),
                               QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
      const QString why = expansionPod(0);
      if (!why.isEmpty()) QMessageBox::critical(this, tr(kTitle), why);
    } else {
      const QString why = expansionPod(podSize_->currentIndex() == 1 ? 64 : 32);
      if (!why.isEmpty()) QMessageBox::critical(this, tr(kTitle), why);
    }
  });
  resize(760, 400);
  refresh();
}

void Hp75ModulesWindow::fill() {
  npq_app *a = face_->app();
  for (int p = 0; p < 3; p++) {
    choices_[p]->clear();
    choices_[p]->addItem(tr("Choose..."), QString());
    for (unsigned i = 0; i < npq_hp75_module_count(); i++)
      if (npq_hp75_module_available(a, i)) choices_[p]->addItem(QString::fromUtf8(npq_hp75_module_name(i)), QString::fromUtf8(npq_hp75_module_file(i)));
    choices_[p]->addItem(tr("From file..."), QString("*"));
  }
}

QString Hp75ModulesWindow::choiceFile(int i) const {
  const QString f = choices_[0]->itemData(i).toString();
  return f == "*" ? QString() : f;
}

void Hp75ModulesWindow::refresh() {
  npq_app *a = face_->app();
  if (!a) return;
  fill();
  const int pod = npq_hp75_pod(a);
  for (int p = 1; p <= 3; p++) {
    char label[96];
    npq_hp75_port_label(a, p, label, sizeof label);
    labels_[p - 1]->setText(QString::fromUtf8(label));
    const bool present = strcmp(label, "Empty") != 0, podPort = p == NPQ_HP75_POD_PORT && pod;
    load_[p - 1]->setText(present ? tr("Replace") : tr("Load"));
    load_[p - 1]->setEnabled(!podPort);
    choices_[p - 1]->setEnabled(!podPort);
    remove_[p - 1]->setEnabled(present && !podPort);
  }
  pod_->setText(pod ? tr("Attached, in port 3: its ROM and %1 KB of electronic disc (\":XMEM\").").arg(pod)
                : !npq_hp75_pod_available(a) ? tr("Not attached. Its ROM (EXPPOD.BIN) is not in the ROM folder.")
                                             : tr("Not attached. It takes port 3, which must be empty."));
  podButton_->setText(pod ? tr("Take Away") : tr("Attach"));
  podButton_->setEnabled(pod || npq_hp75_pod_available(a));
  podSize_->setEnabled(!pod);
  if (pod) podSize_->setCurrentIndex(pod == 64 ? 1 : 0);
  const bool in = npq_hp75_ram_module(a);
  memory_->setText(in ? tr("In: 24 KB of memory (16 KB built in and the 8 KB module).") : tr("Empty: 16 KB of memory, built in."));
  memoryButton_->setText(in ? tr("Remove") : tr("Add"));
}

void Hp75ModulesWindow::ask(int port) {
  QComboBox *c = choices_[port - 1];
  QString file = c->currentData().toString();
  if (c->currentIndex() == 0 || file.isEmpty()) { status_->setText(tr("Choose a module for port %1 first.").arg(port)); return; }
  QString name = c->currentText();
  if (file == "*") {
    file = QFileDialog::getOpenFileName(this, tr(kTitle), QString(), tr("HP-75 ROM image (*.bin);;All files (*)"));
    if (file.isEmpty()) return;
    name = file;
  }
  char label[96];
  npq_hp75_port_label(face_->app(), port, label, sizeof label);
  const bool replacing = strcmp(label, "Empty") != 0;
  if (npq_hp75_diagnostic(face_->app(), port, file.toUtf8().constData())) {
    if (QMessageBox::warning(this, tr(kTitle), tr("Start the Diagnostic ROM? It takes over the calculator and uses its memory for tests. Removing it restores the memory from before the tests."),
                             QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
  } else if (replacing && !npq_hp75_diagnostic(face_->app(), port, nullptr)) {
    if (QMessageBox::question(this, tr(kTitle), tr("Replace %1 in port %2 with %3?\n\nThe HP-75 is turned off for the change and on again, as a real one must be. Its memory is kept.")
                                  .arg(label).arg(port).arg(name)) != QMessageBox::Yes) return;
  }
  const QString why = plug(port, file);
  if (!why.isEmpty()) QMessageBox::critical(this, tr(kTitle), why);
}

QString Hp75ModulesWindow::plug(int port, const QString &file) {
  char why[400] = "";
  if (!npq_hp75_port_change(face_->app(), port, file.toUtf8().constData(), why, sizeof why)) {
    status_->setText(QString::fromUtf8(why));
    refresh();
    return QString::fromUtf8(why);
  }
  char label[96];
  npq_hp75_port_label(face_->app(), port, label, sizeof label);
  refresh();
  status_->setText(tr("%1 is in port %2.").arg(label).arg(port));
  return QString();
}

QString Hp75ModulesWindow::remove(int port) {
  char why[400] = "";
  if (!npq_hp75_port_change(face_->app(), port, nullptr, why, sizeof why)) { status_->setText(QString::fromUtf8(why)); return QString::fromUtf8(why); }
  refresh();
  status_->setText(tr("Port %1 is empty.").arg(port));
  return QString();
}

QString Hp75ModulesWindow::memoryModule(bool in) {
  char why[400] = "";
  if (!npq_hp75_ram_change(face_->app(), in, why, sizeof why)) { status_->setText(QString::fromUtf8(why)); refresh(); return QString::fromUtf8(why); }
  refresh();
  status_->setText(in ? tr("The 8 KB memory module is in: the HP-75 has 24 KB of memory.") : tr("The memory module is out: the HP-75 has 16 KB of memory, cleared."));
  return QString();
}

QString Hp75ModulesWindow::expansionPod(int kb) {
  char why[400] = "";
  if (!npq_hp75_pod_change(face_->app(), kb, why, sizeof why)) { status_->setText(QString::fromUtf8(why)); refresh(); return QString::fromUtf8(why); }
  refresh();
  status_->setText(kb ? tr("The Expansion Pod is attached with %1 KB. INITIALIZE \":XMEM\" prepares its disc.").arg(kb) : tr("The Expansion Pod is away: port 3 is empty."));
  return QString();
}

// ---- Load Program ----
Hp75LoadWindow::Hp75LoadWindow(FaceWidget *face, const QString &path, QWidget *parent) : QDialog(parent), face_(face) {
  setWindowTitle(tr("Load Program"));
  char why[600] = "";
  set_ = npq_hp75_load_read(path.toUtf8().constData(), why, sizeof why);
  if (!set_) error_ = QString::fromUtf8(why);
  auto *top = new QVBoxLayout(this);
  top->addWidget(new QLabel(set_ ? tr("%1, %2: check the files to load into the HP-75's memory.").arg(QFileInfo(path).fileName(), QString::fromUtf8(npq_hp75_load_source(set_)))
                                 : error_));
  tree_ = new QTreeWidget;
  tree_->setRootIsDecorated(false);
  tree_->setHeaderLabels({tr("Name"), tr("Type"), tr("Bytes"), tr("Date"), tr("Note")});
  top->addWidget(tree_, 1);
  top->addWidget(new QLabel(tr("Only the HP-75's files can be loaded; the others are listed unchecked.")));
  auto *row = new QHBoxLayout;
  auto *load = new QPushButton(tr("Load")), *cancel = new QPushButton(tr("Cancel"));
  row->addStretch(1);
  row->addWidget(load);
  row->addWidget(cancel);
  top->addLayout(row);
  connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
  connect(load, &QPushButton::clicked, this, [this] { accept(); });
  const size_t n = npq_hp75_load_count(set_);
  for (size_t i = 0; i < n; i++) {
    npq_hp75_file f;
    if (!npq_hp75_load_file(face_->app(), set_, i, &f)) continue;
    auto *item = new QTreeWidgetItem(tree_, {QString::fromUtf8(f.name), QString::fromUtf8(f.type), f.type[0] == '-' ? QString() : QString::number(f.bytes),
                                              QString::fromUtf8(f.date), QString::fromUtf8(f.note)});
    item->setData(0, Qt::UserRole, f.loadable);
    item->setData(0, Qt::UserRole + 1, QString::fromUtf8(f.name));
    item->setFlags(f.loadable ? item->flags() | Qt::ItemIsUserCheckable : item->flags() & ~Qt::ItemIsUserCheckable);
    item->setCheckState(0, f.loadable ? Qt::Checked : Qt::Unchecked);
  }
  for (int c = 0; c < 5; c++) tree_->resizeColumnToContents(c);
  resize(640, 380);
}
Hp75LoadWindow::~Hp75LoadWindow() { npq_hp75_load_free(set_); }
bool Hp75LoadWindow::isChecked(int row) const { return tree_->topLevelItem(row)->checkState(0) == Qt::Checked; }
bool Hp75LoadWindow::isLoadable(int row) const { return tree_->topLevelItem(row)->data(0, Qt::UserRole).toBool(); }
void Hp75LoadWindow::setChecked(int row, bool on) {
  if (isLoadable(row)) tree_->topLevelItem(row)->setCheckState(0, on ? Qt::Checked : Qt::Unchecked);
}

QString Hp75LoadWindow::loadChecked(const std::function<bool(const QString &)> &replace, int *loadedOut) {
  const size_t n = npq_hp75_load_count(set_);
  bool *chosen = new bool[n ? n : 1]();
  size_t count = 0;
  for (size_t i = 0; i < n; i++) {
    chosen[i] = isLoadable(int(i)) && isChecked(int(i));
    npq_hp75_file f;
    if (chosen[i] && npq_hp75_load_file(face_->app(), set_, i, &f) && f.present) chosen[i] = replace(QString::fromUtf8(f.name));
    count += chosen[i];
  }
  if (!count) { delete[] chosen; if (loadedOut) *loadedOut = 0; return QString(); }
  char message[600] = "";
  const int loaded = npq_hp75_load_files(face_->app(), set_, chosen, message, sizeof message);
  delete[] chosen;
  if (loadedOut) *loadedOut = loaded;
  face_->update();
  return QString::fromUtf8(message);
}

// ---- Tools > HP-75 HP-IL Devices ----
static QSettings &hpilSettings() { return npq::settings(); }
static void copyPath(char *to, const QString &from) { std::snprintf(to, NPQ_HPIL_PATH, "%s", from.toUtf8().constData()); }

// What every HP-75 gets: the printer, and (with the folder of the program's data) HDRIVE1.DAT and DOSLINK's EMU_IN.DAT and EMU_OUT.DAT; the
// files the user chose in the window replace them. Never changed: the folder's files.
void Hp75HpilWindow::loadSettings(npq_hpil_devices *h) {
  std::memset(h, 0, sizeof *h);
  h->devices = NPQ_HPIL_PRINTER;
  const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/HP-75";
  if (QDir().mkpath(dir)) {
    h->devices |= NPQ_HPIL_DISC | NPQ_HPIL_DOSLINK;
    copyPath(h->disc[0], dir + "/HDRIVE1.DAT");
    copyPath(h->dos_in, dir + "/EMU_IN.DAT");
    copyPath(h->dos_out, dir + "/EMU_OUT.DAT");
  }
  QSettings &q = hpilSettings();
  if (!q.contains("hp75/HpilDevices")) return;
  h->devices = q.value("hp75/HpilDevices").toUInt();
  copyPath(h->disc[0], q.value("hp75/HpilDisc1").toString());
  copyPath(h->disc[1], q.value("hp75/HpilDisc2").toString());
  h->read_only[0] = q.value("hp75/HpilDisc1ReadOnly").toBool();
  h->read_only[1] = q.value("hp75/HpilDisc2ReadOnly").toBool();
  copyPath(h->dos_in, q.value("hp75/HpilDosIn").toString());
  copyPath(h->dos_out, q.value("hp75/HpilDosOut").toString());
}

void Hp75HpilWindow::startup() {
  npq_hpil_devices h;
  loadSettings(&h);
  npq_hpil_devices_defaults(&h);
}

void Hp75HpilWindow::save(const npq_hpil_devices &h) {
  QSettings &q = hpilSettings();
  q.setValue("hp75/HpilDevices", h.devices);
  q.setValue("hp75/HpilDisc1", QString::fromUtf8(h.disc[0]));
  q.setValue("hp75/HpilDisc2", QString::fromUtf8(h.disc[1]));
  q.setValue("hp75/HpilDisc1ReadOnly", h.read_only[0]);
  q.setValue("hp75/HpilDisc2ReadOnly", h.read_only[1]);
  q.setValue("hp75/HpilDosIn", QString::fromUtf8(h.dos_in));
  q.setValue("hp75/HpilDosOut", QString::fromUtf8(h.dos_out));
  q.sync();
}

Hp75HpilWindow::Hp75HpilWindow(FaceWidget *face, QWidget *parent) : QDialog(parent), face_(face) {
  setWindowTitle(tr("HP-75 HP-IL Devices"));
  setModal(false);
  auto *top = new QVBoxLayout(this);
  top->addWidget(new QLabel(tr("The HP-IL loop in order, after any Large Screen. ASSIGN IO names the devices, for example D1, D2, PR and DL.")));
  for (int i = 0; i < 2; i++) {
    auto *box = new QGroupBox(i ? tr("HDRIVE2: a drive") : tr("HDRIVE1: a drive"));
    auto *grid = new QGridLayout(box);
    path_[i] = new QLabel(tr("No medium"));
    path_[i]->setTextInteractionFlags(Qt::TextSelectableByMouse);
    about_[i] = new QLabel;
    drive_[i] = new QCheckBox(tr("On the loop"));
    drive_[i]->setObjectName(QString("drive%1").arg(i + 1));
    choose_[i] = new QPushButton(tr("Choose..."));
    new_[i] = new QPushButton(tr("New..."));
    eject_[i] = new QPushButton(tr("Eject"));
    protect_[i] = new QCheckBox(tr("Write protected"));
    grid->addWidget(path_[i], 0, 0, 1, 4);
    grid->addWidget(drive_[i], 0, 4);
    grid->addWidget(about_[i], 1, 0, 1, 5);
    grid->addWidget(choose_[i], 2, 0);
    grid->addWidget(new_[i], 2, 1);
    grid->addWidget(eject_[i], 2, 2);
    grid->addWidget(protect_[i], 2, 3);
    top->addWidget(box);
    connect(drive_[i], &QCheckBox::clicked, this, [this, i](bool on) { setOnLoop(i ? NPQ_HPIL_DISC2 : NPQ_HPIL_DISC, on); });
    connect(choose_[i], &QPushButton::clicked, this, [this, i] {
      const QString path = QFileDialog::getOpenFileName(this, tr("HDRIVE%1").arg(i + 1), QString(), tr("LIF disc images (*.dat *.lif);;All files (*)"));
      if (path.isEmpty()) return;
      const QString why = chooseImage(i, path);
      if (!why.isEmpty()) QMessageBox::critical(this, windowTitle(), why);
    });
    connect(new_[i], &QPushButton::clicked, this, [this, i] {
      char names[40][96];
      unsigned fallback = 0;
      const size_t count = npq_hpil_media(&names[0][0], sizeof names[0], 40, &fallback);
      QMenu menu;
      for (size_t m = 0; m < count; m++) menu.addAction(QString::fromUtf8(names[m]))->setData(int(m));
      QAction *chosen = menu.exec(new_[i]->mapToGlobal(QPoint(0, new_[i]->height())));
      if (!chosen) return;
      const QString path = QFileDialog::getSaveFileName(this, tr("HDRIVE%1").arg(i + 1), QString(), tr("LIF disc images (*.dat);;All files (*)"));
      if (path.isEmpty()) return;
      const QString why = newImage(i, unsigned(chosen->data().toInt()), path);
      if (!why.isEmpty()) QMessageBox::critical(this, windowTitle(), why);
    });
    connect(eject_[i], &QPushButton::clicked, this, [this, i] { eject(i); });
    connect(protect_[i], &QCheckBox::clicked, this, [this, i](bool on) { setWriteProtected(i, on); });
  }
  auto *printerBox = new QGroupBox(tr("LPRTER1: the printer"));
  auto *printerLayout = new QVBoxLayout(printerBox);
  printer_ = new QCheckBox(tr("On the loop: it prints on the printer paper"));
  printer_->setObjectName("printerOn");
  printerLayout->addWidget(printer_);
  top->addWidget(printerBox);
  connect(printer_, &QCheckBox::clicked, this, [this](bool on) { setOnLoop(NPQ_HPIL_PRINTER, on); });
  auto *dosBox = new QGroupBox(tr("DOSLINK: files on this computer"));
  auto *dosGrid = new QGridLayout(dosBox);
  dos_ = new QCheckBox(tr("On the loop"));
  dos_->setObjectName("dosOn");
  dosGrid->addWidget(new QLabel(tr("PRINTER IS sends to the output file; the I/O ROM's ENTER reads the input file.")), 0, 0, 1, 3);
  dosGrid->addWidget(dos_, 0, 3);
  dosIn_ = new QLabel;
  dosOut_ = new QLabel;
  inChoose_ = new QPushButton(tr("Choose..."));
  inNone_ = new QPushButton(tr("None"));
  outChoose_ = new QPushButton(tr("Choose..."));
  outNone_ = new QPushButton(tr("None"));
  clear_ = new QPushButton(tr("Clear pointer"));
  dosGrid->addWidget(new QLabel(tr("In:")), 1, 0);
  dosGrid->addWidget(dosIn_, 1, 1);
  dosGrid->addWidget(inChoose_, 1, 2);
  dosGrid->addWidget(inNone_, 1, 3);
  dosGrid->addWidget(new QLabel(tr("Out:")), 2, 0);
  dosGrid->addWidget(dosOut_, 2, 1);
  dosGrid->addWidget(outChoose_, 2, 2);
  dosGrid->addWidget(outNone_, 2, 3);
  dosGrid->addWidget(clear_, 3, 1);
  dosGrid->setColumnStretch(1, 1);
  top->addWidget(dosBox);
  connect(dos_, &QCheckBox::clicked, this, [this](bool on) { setOnLoop(NPQ_HPIL_DOSLINK, on); });
  connect(inChoose_, &QPushButton::clicked, this, [this] {
    const QString path = QFileDialog::getOpenFileName(this, tr("DOSLINK input"), QString(), tr("All files (*)"));
    if (path.isEmpty()) return;
    const QString why = chooseDosIn(path);
    if (!why.isEmpty()) QMessageBox::critical(this, windowTitle(), why);
  });
  connect(outChoose_, &QPushButton::clicked, this, [this] {
    const QString path = QFileDialog::getSaveFileName(this, tr("DOSLINK output"), QString(), tr("Data files (*.dat *.txt);;All files (*)"));
    if (path.isEmpty()) return;
    const QString why = chooseDosOut(path);
    if (!why.isEmpty()) QMessageBox::critical(this, windowTitle(), why);
  });
  connect(inNone_, &QPushButton::clicked, this, [this] { chooseDosIn(QString()); });
  connect(outNone_, &QPushButton::clicked, this, [this] { chooseDosOut(QString()); });
  connect(clear_, &QPushButton::clicked, this, [this] { clearPointer(); });
  status_ = new QLabel(tr("A change applies at once, to this HP-75 and every one opened after."));
  status_->setWordWrap(true);
  auto *bottom = new QHBoxLayout;
  bottom->addWidget(status_, 1);
  auto *close = new QPushButton(tr("Close"));
  connect(close, &QPushButton::clicked, this, &QDialog::close);
  bottom->addWidget(close);
  top->addLayout(bottom);
  refresh();
  connect(&timer_, &QTimer::timeout, this, [this] {
    if (!face_->app()) return;
    for (int i = 0; i < 2; i++) refreshDrive(i, false);
  });
}

bool Hp75HpilWindow::onLoop(unsigned device) const {
  npq_hpil_devices h;
  npq_hpil_devices_get(face_->app(), &h);
  return h.devices & device;
}

void Hp75HpilWindow::refreshDrive(int i, bool opening) {
  const auto stamp = npq_hp75_disc_stamp(face_->app(), i);
  if (!opening && (!stamp || stamp == seen_[i])) return;
  seen_[i] = stamp;
  npq_hpil_devices h;
  npq_hpil_devices_get(face_->app(), &h);
  char about[300] = "";
  if (npq_hpil_devices_refused(face_->app()) & (i ? NPQ_HPIL_DISC2 : NPQ_HPIL_DISC))
    about_[i]->setText(tr("In use by another window: this HP-75 has no HDRIVE%1.").arg(i + 1));
  else if (!stamp) about_[i]->setText(tr("Drive busy"));
  else if (h.disc[i][0] && !npq_hpil_check_image(h.disc[i], about, sizeof about))
    about_[i]->setText(tr("Not a LIF disc image"));
  else about_[i]->setText(QString::fromUtf8(about));
}

void Hp75HpilWindow::refresh() {
  if (!face_->app()) return;
  npq_hpil_devices h;
  npq_hpil_devices_get(face_->app(), &h);
  const unsigned refused = npq_hpil_devices_refused(face_->app());
  for (int i = 0; i < 2; i++) {
    const unsigned bit = i ? NPQ_HPIL_DISC2 : NPQ_HPIL_DISC;
    const bool on = h.devices & bit;
    path_[i]->setText(h.disc[i][0] ? QString::fromUtf8(h.disc[i]) : tr("No medium"));
    refreshDrive(i, true);
    drive_[i]->setChecked(on);
    protect_[i]->setChecked(h.read_only[i]);
    choose_[i]->setEnabled(on);
    new_[i]->setEnabled(on);
    eject_[i]->setEnabled(on && h.disc[i][0]);
    protect_[i]->setEnabled(on && h.disc[i][0]);
  }
  printer_->setChecked(h.devices & NPQ_HPIL_PRINTER);
  const bool dos = h.devices & NPQ_HPIL_DOSLINK;
  dos_->setChecked(dos);
  dosIn_->setText(h.dos_in[0] ? QString::fromUtf8(h.dos_in) : tr("None: the HP-75 reads nothing"));
  dosOut_->setText((h.dos_out[0] ? QString::fromUtf8(h.dos_out) : tr("None: what the HP-75 sends is dropped")) +
                   ((refused & NPQ_HPIL_DOSLINK) ? tr(" (output file in use: no DOSLINK here)") : QString()));
  inNone_->setEnabled(h.dos_in[0]);
  outNone_->setEnabled(h.dos_out[0]);
  clear_->setEnabled(dos);
}

void Hp75HpilWindow::apply(const npq_hpil_devices &h, const QString &status) {
  npq_hpil_devices_set(face_->app(), &h);
  save(h);
  refresh();
  status_->setText(status);
  face_->update();
}

QString Hp75HpilWindow::setOnLoop(unsigned device, bool on) {
  if (!face_->app()) return tr("No calculator is open.");
  npq_hpil_devices h;
  npq_hpil_devices_get(face_->app(), &h);
  if (on) h.devices |= device; else h.devices &= ~device;
  QString line;
  switch (device) {
    case NPQ_HPIL_DISC: line = on ? tr("HDRIVE1 is on the loop, first.") : tr("HDRIVE1 is off the loop."); break;
    case NPQ_HPIL_DISC2: line = on ? tr("HDRIVE2 is on the loop, after HDRIVE1.") : tr("HDRIVE2 is off the loop."); break;
    case NPQ_HPIL_PRINTER: line = on ? tr("The printer is on the loop.") : tr("The printer is off the loop."); break;
    default: line = on ? tr("DOSLINK is on the loop.") : tr("DOSLINK is off the loop."); break;
  }
  apply(h, line + tr(" ASSIGN IO names the devices again."));
  return QString();
}

static bool sameFile(const QString &path, const char *other) {
  return *other && (path.compare(QString::fromUtf8(other), Qt::CaseInsensitive) == 0 ||
                    npq_same_file(path.toUtf8().constData(), other));
}

QString Hp75HpilWindow::chooseImage(int drive, const QString &path) {
  if (!face_->app()) return tr("No calculator is open.");
  if (path.toUtf8().size() >= NPQ_HPIL_PATH) return tr("The path of that file is too long.");
  char about[300];
  if (!npq_hpil_check_image(path.toUtf8().constData(), about, sizeof about)) {
    status_->setText(QString::fromUtf8(about));
    return QString::fromUtf8(about);
  }
  npq_hpil_devices h;
  npq_hpil_devices_get(face_->app(), &h);
  if (sameFile(path, h.dos_out)) return tr("That file is the DOSLINK output.");
  copyPath(h.disc[drive], path);
  apply(h, tr("HDRIVE%1 holds %2 (%3).").arg(drive + 1).arg(path, QString::fromUtf8(about)));
  return QString();
}

QString Hp75HpilWindow::newImage(int drive, unsigned medium, const QString &path) {
  if (!face_->app()) return tr("No calculator is open.");
  if (path.toUtf8().size() >= NPQ_HPIL_PATH) return tr("The path of that file is too long.");
  npq_hpil_devices h;
  npq_hpil_devices_get(face_->app(), &h);
  if (sameFile(path, h.dos_out)) return tr("That file is the DOSLINK output.");
  for (int d = 0; d < 2; d++)
    if (sameFile(path, h.disc[d]) && (d != drive || h.read_only[d]))
      return tr("That image is in a drive already: eject it first.");
  char error[400];
  if (!npq_hpil_new_image(path.toUtf8().constData(), medium, error, sizeof error)) {
    status_->setText(QString::fromUtf8(error));
    return QString::fromUtf8(error);
  }
  char names[40][96];
  unsigned fallback = 0;
  const size_t count = npq_hpil_media(&names[0][0], sizeof names[0], 40, &fallback);
  copyPath(h.disc[drive], path);
  h.read_only[drive] = false;
  apply(h, tr("HDRIVE%1 holds a new, empty %2: %3.").arg(drive + 1).arg(medium < count ? QString::fromUtf8(names[medium]) : QString(), path));
  return QString();
}

QString Hp75HpilWindow::eject(int drive) {
  if (!face_->app()) return tr("No calculator is open.");
  npq_hpil_devices h;
  npq_hpil_devices_get(face_->app(), &h);
  h.disc[drive][0] = 0;
  h.read_only[drive] = false;
  apply(h, tr("HDRIVE%1 has no medium.").arg(drive + 1));
  return QString();
}

QString Hp75HpilWindow::setWriteProtected(int drive, bool on) {
  if (!face_->app()) return tr("No calculator is open.");
  npq_hpil_devices h;
  npq_hpil_devices_get(face_->app(), &h);
  h.read_only[drive] = on;
  apply(h, on ? tr("HDRIVE%1 is write protected: the HP-75 reads it, and cannot change it.").arg(drive + 1)
              : tr("HDRIVE%1 can be written.").arg(drive + 1));
  return QString();
}

QString Hp75HpilWindow::chooseDosIn(const QString &path) {
  if (!face_->app()) return tr("No calculator is open.");
  if (path.toUtf8().size() >= NPQ_HPIL_PATH) return tr("The path of that file is too long.");
  npq_hpil_devices h;
  npq_hpil_devices_get(face_->app(), &h);
  if (sameFile(path, h.dos_out)) return tr("That file is the DOSLINK output.");
  copyPath(h.dos_in, path);
  apply(h, path.isEmpty() ? tr("DOSLINK has no input file.") : tr("DOSLINK reads this file from its start."));
  return QString();
}

QString Hp75HpilWindow::chooseDosOut(const QString &path) {
  if (!face_->app()) return tr("No calculator is open.");
  if (path.toUtf8().size() >= NPQ_HPIL_PATH) return tr("The path of that file is too long.");
  npq_hpil_devices h;
  npq_hpil_devices_get(face_->app(), &h);
  if (sameFile(path, h.dos_in) || sameFile(path, h.disc[0]) || sameFile(path, h.disc[1]))
    return tr("DOSLINK cannot write a file it reads or a drive's image.");
  copyPath(h.dos_out, path);
  apply(h, path.isEmpty() ? tr("DOSLINK has no output file.") : tr("DOSLINK writes this file, from its start, when the HP-75 next sends."));
  return QString();
}

void Hp75HpilWindow::clearPointer() {
  if (!face_->app()) return;
  npq_hpil_doslink_clear(face_->app());
  status_->setText(tr("Clear pointer: the next read starts the input file again, and the next write starts the output file over (CLEAR LOOP does the same)."));
}

}  // namespace npq
