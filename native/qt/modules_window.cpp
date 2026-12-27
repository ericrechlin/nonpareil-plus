// SPDX-License-Identifier: GPL-2.0-or-later
#include "settings.h"
#include "modules_window.h"
#include "face_widget.h"
#include <QAccessible>
#include <QSignalBlocker>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QSettings>
#include <QSplitter>
#include <QScrollBar>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QVBoxLayout>
#include <QShortcut>
#include <QTreeWidgetItemIterator>
#include <QTimer>

namespace npq {
namespace {
QSettings &store() { return npq::settings(); }
}  // namespace

ModuleBrowser::ModuleBrowser(QWidget *parent) : QDialog(parent) {
  setWindowTitle(tr("HP-41 Modules Browser"));
  resize(900, 560);
  auto *layout = new QVBoxLayout(this);
  auto *top = new QHBoxLayout;
  filter_ = new QComboBox(this);
  filter_->addItems({tr("All modules"), tr("HP's modules"), tr("Third-party modules")});
  search_ = new QLineEdit(this);
  search_->setPlaceholderText(tr("Search name, author, description, functions"));
  search_->setClearButtonEnabled(true);
  top->addWidget(filter_);
  top->addWidget(search_, 1);
  layout->addLayout(top);
  list_ = new QTreeWidget(this);
  list_->setColumnCount(4);
  list_->setHeaderLabels({tr("Module"), tr("Kind"), tr("Author"), tr("Description")});
  list_->setRootIsDecorated(false);
  list_->setSelectionBehavior(QAbstractItemView::SelectRows);
  list_->header()->setSectionResizeMode(3, QHeaderView::Stretch);
  details_ = new QPlainTextEdit(this);
  details_->setReadOnly(true);
  auto *split = new QSplitter(Qt::Vertical, this);
  split->addWidget(list_);
  split->addWidget(details_);
  split->setSizes({320, 200});
  layout->addWidget(split, 1);
  auto *buttons = new QHBoxLayout;
  select_ = new QPushButton(tr("Select"), this);
  select_->setEnabled(false);
  auto *close = new QPushButton(tr("Close"), this);
  buttons->addStretch(1);
  buttons->addWidget(select_);
  buttons->addWidget(close);
  layout->addLayout(buttons);
  connect(filter_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { fill(); });
  connect(search_, &QLineEdit::textChanged, this, [this] { fill(); });
  connect(list_, &QTreeWidget::itemSelectionChanged, this, [this] { showDetails(); });
  connect(list_, &QTreeWidget::itemDoubleClicked, this, [this] { pick(); });
  connect(select_, &QPushButton::clicked, this, [this] { pick(); });
  connect(close, &QPushButton::clicked, this, &QDialog::reject);
  fill();
}

void ModuleBrowser::fill() {
  list_->clear();
  const QByteArray search = search_->text().toUtf8();
  const int filter = filter_->currentIndex();
  for (size_t i = 0; i < npq_module_catalog_count(); i++) {
    npq_module_info_row row;
    if (!npq_module_catalog_shows(i, filter, search.constData()) || !npq_module_catalog_row(i, &row)) continue;
    auto *item = new QTreeWidgetItem({QString::fromUtf8(row.name),
                                      row.hp ? tr("HP") : tr("Third party"),
                                      QString::fromUtf8(row.author), QString::fromUtf8(row.description)});
    item->setData(0, Qt::UserRole, int(i));
    item->setData(0, Qt::UserRole + 1, QString::fromUtf8(row.file));
    item->setData(0, Qt::UserRole + 2, row.available);
    if (!row.available) item->setForeground(0, palette().brush(QPalette::Disabled, QPalette::Text));   // known, but no file here
    list_->addTopLevelItem(item);
  }
  list_->resizeColumnToContents(0);
  details_->clear();
  select_->setEnabled(false);
}

int ModuleBrowser::rowCount() const { return list_->topLevelItemCount(); }
QString ModuleBrowser::fileOfRow(int row) const { return list_->topLevelItem(row) ? list_->topLevelItem(row)->data(0, Qt::UserRole + 1).toString() : QString(); }
void ModuleBrowser::selectRow(int row) {
  if (QTreeWidgetItem *item = list_->topLevelItem(row)) list_->setCurrentItem(item);
  showDetails();
}

void ModuleBrowser::showDetails() {
  QTreeWidgetItem *item = list_->currentItem();
  if (!item) { details_->clear(); select_->setEnabled(false); return; }
  QByteArray text(8192, '\0');
  const size_t n = npq_module_catalog_details(size_t(item->data(0, Qt::UserRole).toInt()), text.data(), size_t(text.size()));
  details_->setPlainText(QString::fromUtf8(text.constData(), int(qMin<size_t>(n, size_t(text.size() - 1)))));
  select_->setEnabled(item->data(0, Qt::UserRole + 2).toBool());
}

bool ModuleBrowser::pick() {
  QTreeWidgetItem *item = list_->currentItem();
  if (!item || !item->data(0, Qt::UserRole + 2).toBool()) return false;
  chosen_ = item->data(0, Qt::UserRole + 1).toString();
  accept();
  return true;
}

ModulesWindow::ModulesWindow(FaceWidget *face, const QString &root, QWidget *parent)
    : QDialog(parent), face_(face), root_(root) {
  setWindowTitle(tr("HP-41 Modules"));
  auto *layout = new QVBoxLayout(this);
  auto *grid = new QGridLayout;
  layout->addLayout(grid);
  for (int p = 1; p <= 4; p++) {
    auto *box = new QGroupBox(tr("Port %1").arg(p), this);
    auto *column = new QVBoxLayout(box);
    labels_[p - 1] = new QLabel(box);
    choices_[p - 1] = new QComboBox(box);
    column->addWidget(labels_[p - 1]);
    column->addWidget(choices_[p - 1]);
    auto *buttons = new QHBoxLayout;
    load_[p - 1] = new QPushButton(tr("Load"), box);
    remove_[p - 1] = new QPushButton(tr("Remove"), box);
    buttons->addWidget(load_[p - 1]);
    buttons->addWidget(remove_[p - 1]);
    column->addLayout(buttons);
    auto *moving = new QHBoxLayout;
    targets_[p - 1] = new QComboBox(box);
    move_[p - 1] = new QPushButton(tr("Move to port"), box);
    moving->addWidget(move_[p - 1]);
    moving->addWidget(targets_[p - 1]);
    column->addLayout(moving);
    grid->addWidget(box, (p - 1) / 2, (p - 1) % 2);   // 1 and 2 above 3 and 4, as on the calculator
    connect(choices_[p - 1], qOverload<int>(&QComboBox::activated), this, [this, p](int) {
      const QString what = choices_[p - 1]->currentData().toString();
      if (what == "*browse") browser(p);
    });
    connect(load_[p - 1], &QPushButton::clicked, this, [this, p] { loadFromBox(p); });
    connect(remove_[p - 1], &QPushButton::clicked, this, [this, p] { if (confirmed(NPQ_MODULE_REMOVE, p, 0, QString())) remove(p); });
    connect(move_[p - 1], &QPushButton::clicked, this, [this, p] {
      const int to = targets_[p - 1]->currentData().toInt();
      if (confirmed(NPQ_MODULE_MOVE, p, to, QString())) move(p, to);
    });
  }
  status_ = new QLabel(this);
  status_->setWordWrap(true);
  layout->addWidget(status_);
  auto *close = new QPushButton(tr("Close"), this);
  connect(close, &QPushButton::clicked, this, &QDialog::close);
  layout->addWidget(close, 0, Qt::AlignRight);
  refresh();
}

QString ModulesWindow::recents() const { return store().value("modules/recents").toString(); }

// The list as Windows has it: Browse Modules... first, HP's modules the port takes, the module in the port, the recent third-party
// modules, From file... last, and nothing picked, so the closed list is blank.
void ModulesWindow::fill(int p) {
  QComboBox *box = choices_[p - 1];
  const QSignalBlocker blocker(box);
  box->clear();
  npq_app *a = face_->app();
  static npq_module_choice list[128];
  const QByteArray recent = recents().toUtf8(), pending = pending_[p].toUtf8();
  const size_t n = a ? npq_module_choices(a, root_.toUtf8().constData(), p, recent.constData(), pending.constData(), list, 128) : 0;
  box->addItem(tr("Browse Modules..."), QStringLiteral("*browse"));
  int picked = -1;
  for (size_t i = 0; i < n; i++) {
    box->addItem(QString::fromUtf8(list[i].label), QString::fromUtf8(list[i].path));
    if (!pending_[p].isEmpty() && QFileInfo(QString::fromUtf8(list[i].path)).fileName().compare(pending_[p], Qt::CaseInsensitive) == 0)
      picked = box->count() - 1;
  }
  box->addItem(tr("From file..."), QStringLiteral("*file"));
  box->setCurrentIndex(picked);
}

QStringList ModulesWindow::choicePaths(int port) const {
  QStringList paths;
  const QComboBox *box = choices_[port - 1];
  for (int i = 1; i < box->count() - 1; i++) paths << box->itemData(i).toString();
  return paths;
}

ModuleBrowser *ModulesWindow::browser(int port) {
  if (!browser_) browser_ = new ModuleBrowser(this);
  browserPort_ = port;
  browser_->disconnect(this);
  connect(browser_, &QDialog::accepted, this, [this] {
    // A picked module is in the port's list from now on, and the most recent one.
    const QString file = browser_->chosen();
    char out[1024];
    npq_module_recents_file(file.toUtf8().constData(), recents().toUtf8().constData(), out, sizeof out);
    store().setValue("modules/recents", QString::fromUtf8(out));
    pending_[browserPort_] = file;
    fill(browserPort_);
  });
  browser_->show();
  return browser_;
}

void ModulesWindow::calculatorChanged(bool available) {
  for (auto &file : pending_) file.clear();
  status_->clear();
  if (!available) {
    if (browser_) browser_->hide();
    hide();
  } else refresh();
}

void ModulesWindow::refresh() {
  npq_app *a = face_->app();
  npq_port ports[4];
  const bool have = a && npq_module_ports(a, ports);
  for (int p = 1; p <= 4; p++) {
    const bool present = have && ports[p - 1].present;
    labels_[p - 1]->setText(have ? QString::fromUtf8(ports[p - 1].label) : QString());
    load_[p - 1]->setText(present ? tr("Replace") : tr("Load"));
    remove_[p - 1]->setEnabled(present);
    move_[p - 1]->setEnabled(present);
    targets_[p - 1]->setEnabled(present);
    targets_[p - 1]->clear();
    for (int q = 1; q <= 4; q++) if (q != p) targets_[p - 1]->addItem(tr("Port %1").arg(q), q);
    fill(p);
  }
}

QString ModulesWindow::report(const QString &why, const QString &done) {
  if (!why.isEmpty()) status_->setText(why);
  else { status_->setText(done); emit changed(); }
  refresh();
  return why;
}

// A change of modules turns the HP-41 off and can cost memory: say what is lost and ask first, as on Windows.
QString ModulesWindow::question(int op, int port, int to, const QString &path, bool *allowed) {
  char text[1200] = "";
  const bool ok = npq_module_question(face_->app(), op, port, to, path.toUtf8().constData(), text, sizeof text);
  if (allowed) *allowed = ok;
  return QString::fromUtf8(text);
}
bool ModulesWindow::confirmed(int op, int port, int to, const QString &path) {
  bool allowed = false;
  const QString text = question(op, port, to, path, &allowed);
  if (!allowed) {
    status_->setText(text);
    QMessageBox::warning(this, tr("Modules"), text);
    return false;
  }
  return text.isEmpty() || QMessageBox::question(this, tr("Modules"), text, QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes;
}

QString ModulesWindow::load(int port, const QString &path) {
  char why[512] = "";
  npq_app *a = face_->app();
  if (!a) return tr("No calculator.");
  if (!npq_module_install(a, path.toUtf8().constData(), port, why, sizeof why))
    return report(*why ? QString::fromUtf8(why) : tr("Cannot load module. Select a MOD1 or MOD2 file for an HP-41 with a free port."), QString());
  useModule(path);
  pending_[port].clear();
  return report(QString(), tr("Module loaded."));
}

QString ModulesWindow::remove(int port) {
  char why[512] = "";
  if (!face_->app()) return tr("No calculator.");
  if (!npq_module_remove(face_->app(), port, why, sizeof why))
    return report(*why ? QString::fromUtf8(why) : tr("The module cannot be removed."), QString());
  return report(QString(), tr("Module removed."));
}

QString ModulesWindow::move(int port, int target) {
  char why[512] = "";
  if (!face_->app()) return tr("No calculator.");
  if (!npq_module_move_to(face_->app(), port, target, why, sizeof why))
    return report(*why ? QString::fromUtf8(why) : tr("The module cannot be moved there."), QString());
  return report(QString(), tr("Module moved."));
}

int ModulesWindow::choiceCount(int port) { return choices_[port - 1]->count() - 2; }   // without Browse Modules... and From file...
QString ModulesWindow::choicePath(int port, int index) { return choices_[port - 1]->itemData(index + 1).toString(); }

// A third-party module that was loaded is the most recent one in every list.
void ModulesWindow::useModule(const QString &path) {
  char out[1024];
  npq_module_recents_add(face_->app(), path.toUtf8().constData(), recents().toUtf8().constData(), out, sizeof out);
  store().setValue("modules/recents", QString::fromUtf8(out));
}

void ModulesWindow::loadFromBox(int p) {
  const QString path = choices_[p - 1]->currentData().toString();
  if (path == "*file") { loadFromFile(p); return; }
  if (path == "*browse") { browser(p); return; }
  if (path == "*inport") { status_->setText(tr("That module is already in the port.")); return; }
  if (path.isEmpty()) { status_->setText(tr("Pick a module in the list first.")); return; }
  if (!confirmed(NPQ_MODULE_INSTALL, p, 0, path)) return;
  const QString why = load(p, path);
  if (!why.isEmpty()) QMessageBox::warning(this, tr("Modules"), why);
}

void ModulesWindow::loadFromFile(int p) {
  const QString path = QFileDialog::getOpenFileName(this, tr("HP-41 module"), QString(), tr("HP-41 module (*.mod *.MOD)"));
  if (path.isEmpty() || !confirmed(NPQ_MODULE_INSTALL, p, 0, path)) return;
  const QString why = load(p, path);
  if (!why.isEmpty()) QMessageBox::warning(this, tr("Modules"), why);
}
}  // namespace npq

namespace npq {
WandWindow::WandWindow(FaceWidget *face, QWidget *parent) : QDialog(parent), face_(face) {
  setWindowTitle(tr("82153A Barcode Wand"));
  resize(450, 510);
  auto *layout = new QVBoxLayout(this);
  entry_ = new QLineEdit(this);
  entry_->setAccessibleName(tr("Search, or type your own data"));
  status_ = new QLabel(entry_->accessibleName(), this);
  status_->setBuddy(entry_);
  status_->setTextFormat(Qt::PlainText);
  status_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
  layout->addWidget(status_);
  statusTimer_ = new QTimer(this);
  statusTimer_->setSingleShot(true);
  connect(statusTimer_, &QTimer::timeout, this, &WandWindow::clearStatus);
  entry_->setClearButtonEnabled(true);
  layout->addWidget(entry_);
  auto *hint = new QLabel(tr("Click a key or function below to scan it."), this);
  layout->addWidget(hint);
  auto *group = new QWidget(this);
  group->setAccessibleName(tr("Scan what you typed as:"));
  auto *box = new QVBoxLayout(group);
  box->setContentsMargins(0, 0, 0, 0);
  box->addWidget(new QLabel(group->accessibleName(), group));
  auto *buttons = new QHBoxLayout;
  box->addLayout(buttons);
  layout->addWidget(group);
  group->hide();
  auto add = [this, group, buttons](const QString &title, const QString &action) {
    auto *button = new QPushButton(title, group);
    button->setAutoDefault(false);
    connect(button, &QPushButton::clicked, this, [this, action, title] { scan(action, title); });
    buttons->addWidget(button);
    return button;
  };
  auto *number = add(tr("Number"), "number");
  number->setEnabled(false);
  add(tr("ALPHA text"), "text");
  add(tr("Append to ALPHA"), "append");
  connect(entry_, &QLineEdit::textChanged, this, [hint, group, number](const QString &text) {
    number->setEnabled(npq_wand_number_valid(text.toUtf8()));
    hint->setVisible(text.isEmpty());
    group->setVisible(!text.isEmpty());
  });
  tree_ = new QTreeWidget(this);
  tree_->setHeaderLabels({tr("Paper keyboard"), tr("Details")});
  tree_->setColumnWidth(0, 230);
  tree_->setAlternatingRowColors(true);
  tree_->setUniformRowHeights(true);
  tree_->setIndentation(16);
  tree_->setExpandsOnDoubleClick(false);
  layout->addWidget(tree_, 1);
  connect(tree_, &QTreeWidget::itemExpanded, this, &WandWindow::clearStatus);
  connect(tree_, &QTreeWidget::itemCollapsed, this, &WandWindow::clearStatus);
  connect(entry_, &QLineEdit::textChanged, this, [this](const QString &text) {
    clearStatus();
    expandMatches_ = !text.isEmpty();
    refresh(true);
    if (!text.isEmpty()) tree_->scrollToTop();
  });
  auto activate = [this](QTreeWidgetItem *item) {
    if (!item || item->isDisabled()) return;
    const QString action = item->data(0, Qt::UserRole).toString();
    if (action == "-") item->setExpanded(!item->isExpanded());
    else scan(action, item->text(0));
  };
  connect(tree_, &QTreeWidget::itemClicked, this, activate);
  auto *enter = new QShortcut(QKeySequence(Qt::Key_Return), tree_);
  enter->setContext(Qt::WidgetShortcut);
  connect(enter, &QShortcut::activated, this, [this, activate] { activate(tree_->currentItem()); });
  timer_ = new QTimer(this);
  connect(timer_, &QTimer::timeout, this, [this] { if (isVisible()) refresh(); });
  connect(this, &QDialog::finished, this, [this] {
    timer_->stop();
    clearStatus();
    tree_->clear();
    rows_.clear();
    expanded_.clear();
    filtered_ = expandMatches_ = false;
  });
  timer_->setInterval(1000);
}

void WandWindow::clearStatus() {
  statusTimer_->stop();
  status_->setText(entry_->accessibleName());
  status_->setToolTip({});
}

void WandWindow::scan(const QString &action, const QString &name) {
  QString error = QString::fromUtf8(npq_wand_send(face_->app(), action.toUtf8(), entry_->text().toUtf8()));
  statusTimer_->stop();
  status_->setText(error.isEmpty() ? tr("Scanned %1").arg(name) : error);
  status_->setToolTip(status_->text());
  QAccessibleEvent event(status_, QAccessible::Alert);
  QAccessible::updateAccessibility(&event);
  if (error.isEmpty()) statusTimer_->start(3000);
}

void WandWindow::refresh(bool edited) {
  if (!npq_has_capability(face_->app(), NPQ_CAP_HP41_WAND)) {
    close();
    return;
  }
  if (!timer_->isActive()) timer_->start();
  bool powers = true;
  const auto metrics = tree_->fontMetrics();
  for (QChar c : QStringLiteral("⁻¹²³⁴")) powers &= metrics.inFont(c);
  char *text = npq_wand_tree(face_->app(), entry_->text().toUtf8(), powers);
  const QString rows = QString::fromUtf8(text);
  npq_free(text);
  if (!edited && rows == rows_ && filtered_ == !entry_->text().isEmpty()) return;
  const auto key = [](QTreeWidgetItem *item) {
    return item->data(0, Qt::UserRole).toString() + '\t' + item->text(0) + '\t' + item->text(1);
  };
  QHash<QString, bool> matches;
  if (!filtered_ || !edited) {
    auto &saved = filtered_ ? matches : expanded_;
    saved.clear();
    for (QTreeWidgetItemIterator it(tree_); *it; ++it)
      if ((*it)->childCount()) saved[(*it)->text(0)] = (*it)->isExpanded();
  }
  if (!filtered_) {
    selected_ = tree_->currentItem() ? key(tree_->currentItem()) : QString();
    scroll_ = tree_->verticalScrollBar()->value();
  }
  filtered_ = !entry_->text().isEmpty();
  rows_ = rows;
  // Restoring a branch during a live refresh is not a user action.
  const QSignalBlocker blocker(tree_);
  tree_->clear();
  QTreeWidgetItem *parents[3] = {};
  for (const auto &line : rows.split('\n', Qt::SkipEmptyParts)) {
    const auto fields = line.split('\t');
    int level = fields[0].toInt();
    auto *item = new QTreeWidgetItem(level ? parents[level - 1] : tree_->invisibleRootItem(),
                                     {fields[1], fields[2]});
    parents[level] = item;
    item->setToolTip(0, fields[1]);
    item->setToolTip(1, fields[2]);
    if (fields[3] == "!") {
      item->setDisabled(true);
      item->setToolTip(0, fields[2]);
    }
    item->setData(0, Qt::UserRole, fields[3]);
    if (fields[3] == "-") {
      QFont font = item->font(0);
      font.setBold(true);
      item->setFont(0, font);
    }
  }
  for (QTreeWidgetItemIterator it(tree_); *it; ++it) {
    auto *item = *it;
    const bool open = filtered_ ? matches.value(item->text(0), expandMatches_) : expanded_.value(item->text(0));
    if (item->childCount() && open) item->setExpanded(true);
    if (!filtered_ && key(item) == selected_) tree_->setCurrentItem(item);
  }
  if (!filtered_) tree_->verticalScrollBar()->setValue(scroll_);
}
}  // namespace npq
