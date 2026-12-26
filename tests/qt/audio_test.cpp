// SPDX-License-Identifier: GPL-2.0-or-later
// Play through a private PulseAudio server, stop it, and try the same tone when it comes back.
#include "qt_bridge.h"
extern "C" {
#include "../../native/audio.h"
}
#include <QAudioSink>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <atomic>
#include <cstdio>

// In push mode an empty buffer switches to IdleState. Some Qt versions do
// this without setting an error. Exclude startup and the deliberate outage.
static std::atomic_bool measuring{false};
static std::atomic_int underruns{0};
void observeAudioSink(QAudioSink *sink) {
  QObject::connect(sink, &QAudioSink::stateChanged, sink, [sink](QAudio::State state) {
    if (!measuring) return;
    bool empty = state == QAudio::IdleState;
#if QT_VERSION < QT_VERSION_CHECK(6, 11, 0)
    empty = empty || sink->error() == QAudio::UnderrunError;
#endif
    if (empty) ++underruns;
  });
}

static void pump(int ms) {
  QElapsedTimer time;
  time.start();
  while (time.elapsed() < ms) {
    QCoreApplication::processEvents();
    npq_audio_pump();
    QThread::msleep(16);
  }
}

static bool play(QProcess &server, const QString &socket, bool first) {
  server.start("pulseaudio", {"-n", "--daemonize=no", "--exit-idle-time=-1", "--use-pid-file=no",
                              "--high-priority=no", "--realtime=no", "-L", "module-native-protocol-unix socket=" + socket,
                              "-L", "module-null-sink sink_name=calculator rate=24000 channels=1 format=s16le"});
  if (!server.waitForStarted()) return false;
  for (int i = 0; i < 100 && !QFile::exists(socket); ++i) QThread::msleep(20);
  if (!QFile::exists(socket)) return false;
  QProcess monitor;
  monitor.start("parec", {"--device=calculator.monitor", "--raw", "--format=s16le", "--rate=24000", "--channels=1",
                          "--latency-msec=10"});
  if (!monitor.waitForStarted() || !monitor.waitForReadyRead(5000)) return false;
  if (first && !npq_audio_start()) return false;
  pump(first ? 1000 : 5000);
  monitor.readAllStandardOutput();
  measuring = true;
  np_audio_hp75_tone(1000, 1024);   // 62.5 ms
  pump(800);
  measuring = false;
  const QByteArray pcm = monitor.readAllStandardOutput();
  monitor.terminate();
  monitor.waitForFinished(3000);
  int audible = 0, longest = 0, run = 0;
  for (int i = 0; i + 1 < pcm.size(); i += 2) {
    if (pcm[i] || pcm[i + 1]) {
      ++audible;
      if (++run > longest) longest = run;
    } else {
      run = 0;
    }
  }
  const int count = underruns.exchange(0);
  std::printf("%s: %d audible samples, %d consecutive, %d underruns\n",
              first ? "before the restart" : "after the restart", audible, longest, count);
  return audible == 1500 && longest == 1500 && count == 0;
}

int main(int argc, char **argv) {
  QTemporaryDir dir;
  if (!dir.isValid()) return 1;
  const QString socket = dir.filePath("native");
  qputenv("PULSE_RUNTIME_PATH", dir.path().toUtf8());
  qputenv("PULSE_SERVER", ("unix:" + socket).toUtf8());
  qputenv("HOME", dir.path().toUtf8());
  qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
  qputenv("XDG_RUNTIME_DIR", dir.path().toUtf8());
  QCoreApplication app(argc, argv);
  if (QStandardPaths::findExecutable("pulseaudio").isEmpty() || QStandardPaths::findExecutable("parec").isEmpty()) {
    std::puts("NOT COMPLETE: qt-audio needs pulseaudio and parec");
    return 77;
  }
  QProcess server;
  server.setProcessChannelMode(QProcess::ForwardedErrorChannel);
  const bool before = play(server, socket, true);
  server.terminate();
  if (!server.waitForFinished(3000) || !before) {
    npq_audio_stop();
    return 1;
  }
  pump(500);
  const bool after = play(server, socket, false);
  npq_audio_stop();
  server.terminate();
  return server.waitForFinished(3000) && after ? 0 : 1;
}
