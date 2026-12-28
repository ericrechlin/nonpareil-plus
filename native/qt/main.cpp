// SPDX-License-Identifier: GPL-2.0-or-later
// Nonpareil+ for Linux and macOS: the Qt 6 front end. Usage: nonpareil-plus [calculator | calculator.kml | state.nst | configuration.lod]
#include "settings.h"
#include "instance.h"
#include "main_window.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QSettings>
#include <QSocketNotifier>
#include <QTimer>
#include <clocale>
#include <cstdio>
#include <cstring>
#include <csignal>
#include <unistd.h>
#include "qt_bridge.h"

// Where the faceplates are: next to the program, in the install's share folder, or the build tree's.
static QString findFacesBeside(const QString &exe) {
  const QStringList roots = {exe + "/faceplates", exe + "/all-calculators", exe + "/../share/nonpareil-plus/faceplates",
                             exe + "/../Resources/faceplates", exe + "/../faceplates", exe + "/../all-calculators"};
  for (const QString &r : roots)
    if (QFileInfo(r).isDir()) return QDir::cleanPath(r);
  return QString();
}
static QString findFaces() { return findFacesBeside(QCoreApplication::applicationDirPath()); }

// The end of the session (logout, shutdown) and kill reach the program as a signal. The handler only writes a byte to a pipe; the event
// loop reads it and closes the window as File > Exit does, so the state, the paper and the window's place are kept.
static int endPipe[2] = {-1, -1};
static void endSignal(int) {
  const char byte = 1;
  if (write(endPipe[1], &byte, 1) < 0) _exit(1);
}

static int start(QApplication *gui);

int main(int argc, char **argv) {
  if (npq_headless_requested(argc, argv)) {
    std::signal(SIGPIPE, SIG_IGN);   // report a closed pipe like any other write failure
    for (int i = 1; i < argc; ++i) {
      if (!std::strcmp(argv[i], "--help") || !std::strcmp(argv[i], "-h")) {
        QCoreApplication app(argc, argv);   // the same Qt help without a display server
        return start(nullptr);
      }
    }
    QString path;
#ifdef Q_OS_LINUX
    path = QFileInfo("/proc/self/exe").symLinkTarget();
#endif
    if (path.isEmpty()) path = QString::fromLocal8Bit(argv[0]);
    const QByteArray root = findFacesBeside(QFileInfo(path).absolutePath()).toLocal8Bit();
    return npq_headless_run(argc, argv, root.isEmpty() ? nullptr : root.constData());
  }
#ifndef Q_OS_MACOS
  // In a Wayland session run as a Wayland client, not through XWayland: a translucent window and its resizing behave
  // properly only there. Without the Wayland plugin Qt falls back to X11 (the list names the second choice).
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM") && !qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY"))
    qputenv("QT_QPA_PLATFORM", "wayland;xcb");
#endif
  QApplication app(argc, argv);
#ifdef Q_OS_MACOS
  // The Dock and Finder use the branded icon. Calculator faces stay on the window itself.
  QIcon icon;
  for (const char *name : {
         "icon_16x16.png", "icon_16x16@2x.png", "icon_32x32.png", "icon_32x32@2x.png",
         "icon_128x128.png", "icon_128x128@2x.png", "icon_256x256.png", "icon_256x256@2x.png",
         "icon_512x512.png", "icon_512x512@2x.png"})
    icon.addFile(QString(":/macos-icon/") + name);
  if (!icon.isNull()) QApplication::setWindowIcon(icon);
#endif
  return start(&app);
}

static int start(QApplication *gui) {
  // Qt has taken over the user's locale. The shared core reads its files' numbers with strtod, which expects a decimal comma in
  // many locales and then refuses the faces: numbers keep the C locale's decimal point.
  std::setlocale(LC_NUMERIC, "C");
  QApplication::setApplicationName("Nonpareil+");
  QApplication::setOrganizationName("nonpareil-plus");
#ifdef Q_OS_LINUX
  QApplication::setDesktopFileName("nonpareil-plus");
#endif
  // The catalog is read first so the help can name the calculators, and a name on the command line can be told from a file.
  QStringList arguments = QCoreApplication::arguments();
  QString facesFolder;
  for (int i = 1; i < arguments.size(); i++) {
    QString &arg = arguments[i];
    if (arg == "--") break;
    if (arg.startsWith('/') && QFileInfo::exists(arg)) continue;
    for (const QString option : {"model", "mod", "program", "faceplates"}) {
      if (arg.startsWith("/" + option + ":") || arg.startsWith("/" + option + "="))
        arg = "--" + option + "=" + arg.mid(option.size() + 2);
      if (arg.startsWith("--" + option + ":")) arg[option.size() + 2] = '=';
      if (arg == "/" + option) arg = "--" + option;
    }
    if (arg.startsWith("--faceplates=")) facesFolder = arg.mid(13);
    if ((arg == "-f" || arg == "--faceplates") && i + 1 < arguments.size()) facesFolder = arguments[++i];
    else if ((arg == "-m" || arg == "--model" || arg == "--program" || arg == "--mod" || arg == "--screenshot" ||
              arg == "--screenshot-after") && i + 1 < arguments.size()) ++i;
  }
  if (facesFolder.isEmpty()) facesFolder = findFaces();
  char names[8192] = "";
  if (!facesFolder.isEmpty()) {
    npq_catalog_scan(facesFolder.toUtf8().constData());
    npq_catalog_names(names, sizeof names);
  }
  QCommandLineParser parser;
  parser.setApplicationDescription(QString("An emulator for pre-Saturn HP calculators.\n\nA calculator is named by its model or folder (41cx, 97, 15c-adaptive) "
                                           "or given as a skin (.kml), a saved state (.nst) or a V41 configuration (.lod).\n"
                                           "If the sound service starts later, reopen Nonpareil+ to hear tones.\nCalculators: %1").arg(QString::fromUtf8(names)));
  parser.addHelpOption();
  parser.addPositionalArgument("calculator", "A calculator name, a skin (.kml), a saved state (.nst) or a V41 configuration (.lod) to open.");
  QCommandLineOption model({"m", "model"}, "Open this calculator by name.", "name");
  parser.addOption(model);
  QCommandLineOption console("console", "Start paused with the Internal Debugger open (the HP-41CV when no calculator is named).");
  QCommandLineOption debugPacs("debug-pacs", "Show in About which faceplate packs were found, and where.");
  parser.addOption(console);
  parser.addOption(debugPacs);
  QCommandLineOption faces({"f", "faceplates"}, "The folder with the calculators.", "folder");
  QCommandLineOption quiet("no-sound", "Do not open the sound device.");
  QCommandLineOption startupMod("mod", "Plug an HP-41 module (PATH or PATH:PORT).", "path");
  QCommandLineOption startupProgram("program", "Load a program file (HP-41 .raw, or a Program Memory listing).", "path");
  QCommandLineOption headlessSwitch("switch", "Headless: set switch N to position POS.", "n=pos");
  QCommandLineOption headlessKeys("keys", "Headless: press these keys, then quit.", "keys");
  QCommandLineOption headlessShow("show", "Headless: print the display and quit.");
  QCommandLineOption headlessExpect("expect", "Headless: fail unless the display matches.", "text");
  QCommandLineOption headlessTimeout("timeout", "Headless: seconds to wait for the calculator.", "seconds");
  parser.addOption(startupMod);
  parser.addOption(startupProgram);
  parser.addOption(headlessSwitch);
  parser.addOption(headlessKeys);
  parser.addOption(headlessShow);
  parser.addOption(headlessExpect);
  parser.addOption(headlessTimeout);
  QCommandLineOption shot("screenshot", "Save the window as a PNG after a moment and quit (for tests).", "png");
  QCommandLineOption shotAfter("screenshot-after", "Milliseconds to wait before the screenshot (default 600).", "ms", "600");
  parser.addOption(shot);
  parser.addOption(shotAfter);
  parser.addOption(faces);
  parser.addOption(quiet);
  if (!gui) {
    parser.parse(arguments);
    std::fputs(qPrintable(parser.helpText()), stdout);
    return 0;
  }
  QApplication &app = *gui;
  parser.process(arguments);
  const QString root = parser.isSet(faces) ? parser.value(faces) : findFaces();
  // Single Instance, or Single Instance per Calculator (Settings): hand this launch to a window that is running, as on Windows.
  QSettings &prefs = npq::settings();
  const bool single = prefs.value(QString("options/%1").arg(NPQ_OPT_SINGLE), false).toBool();
  const bool perModel = prefs.value(QString("options/%1").arg(NPQ_OPT_SINGLE_MODEL), false).toBool();
  QString target;
  QStringList wanted = parser.positionalArguments();
  if (parser.isSet(model)) wanted.prepend(parser.value(model));
  if (!wanted.isEmpty()) {
    target = wanted.first();
    const bool isPath = QFileInfo::exists(target) || target.contains('/') || target.contains('.');
    if (!isPath || parser.isSet(model)) {
      char found[4096];
      if (npq_catalog_resolve(target.toUtf8().constData(), found, sizeof found)) target = QString::fromUtf8(found);
    }
    if (QFileInfo::exists(target)) target = QFileInfo(target).absoluteFilePath();
  }
  if (single || perModel) {
    char id[64] = "";
    if (target.endsWith(".kml", Qt::CaseInsensitive)) npq_kml_model(target.toUtf8().constData(), id, sizeof id);
    if (npq::handOverLaunch(single, perModel, target, QString::fromUtf8(id))) {
      if (parser.isSet(startupMod) || parser.isSet(startupProgram))
        std::fputs("nonpareil-plus: Single Instance skipped --program and --mod.\n", stderr);
      return 0;
    }
  }
  npq::MainWindow window(root);
  window.setSoundEnabled(!parser.isSet(quiet));
  npq::FileOpener opener(&window);
  app.installEventFilter(&opener);
  QStringList args = parser.positionalArguments();
  if (parser.isSet(model)) args.prepend(parser.value(model));
  if (!args.isEmpty()) {
    QString target = args.first();
    // A path (a file that exists, or anything with a folder or an extension) is a document; anything else is a calculator's name.
    const bool path = QFileInfo::exists(target) || target.contains('/') || target.contains('.');
    if (!path || parser.isSet(model)) {
      char found[4096];
      if (!npq_catalog_resolve(target.toUtf8().constData(), found, sizeof found)) {
        std::fprintf(stderr, "nonpareil-plus: no calculator is named \"%s\".\nCalculators: %s\n", qPrintable(target), names);
        return 2;
      }
      target = QString::fromUtf8(found);
    }
    window.openDocument(target);
  } else if (parser.isSet(console)) {
    char found[4096];   // as on Windows, /console alone is the prepared HP-41CV
    if (npq_catalog_resolve("41cv", found, sizeof found)) window.openDocument(QString::fromUtf8(found));
    else window.openLastOrDefault();
  } else {
    window.openLastOrDefault();
  }
  window.setDebugPacs(parser.isSet(debugPacs));
  window.loadStartup(parser.values(startupMod), parser.values(startupProgram));
  window.show();
  if (parser.isSet(console)) window.startInDebugger();
  if (pipe(endPipe) == 0) {
    auto *ended = new QSocketNotifier(endPipe[0], QSocketNotifier::Read, &app);
    QObject::connect(ended, &QSocketNotifier::activated, &window, [&window, ended] {
      ended->setEnabled(false);
      window.endNow();
      QApplication::quit();
    });
    struct sigaction action {};
    action.sa_handler = endSignal;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESTART;
    for (int number : {SIGTERM, SIGHUP, SIGINT}) sigaction(number, &action, nullptr);
  }
  // A session manager asks before it ends the session: what Exit would keep is kept then, should the program be stopped without a signal.
  QObject::connect(&app, &QGuiApplication::commitDataRequest, &window, [&window] { window.sessionEnds(); });
  npq::InstanceServer instances(&window);   // other launches ask this window (Single Instance)
  instances.listen();
  if (parser.isSet(shot)) {
    const QString png = parser.value(shot);
    QTimer::singleShot(parser.value(shotAfter).toInt(), [&window, png, &app] { window.grab().save(png); app.quit(); });
  }
  return app.exec();
}
