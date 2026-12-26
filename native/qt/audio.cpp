// SPDX-License-Identifier: GPL-2.0-or-later
// The calculator publishes its sound commands atomically. Only this worker touches
// the output device and the playback counters in np_audio_render.
#include "qt_bridge.h"
#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QLibrary>
#include <QIODevice>
#include <QMediaDevices>
#include <QThread>
#include <algorithm>
#include <atomic>
#include <memory>

#ifdef NPQ_AUDIO_TEST
void observeAudioSink(QAudioSink *sink);
#endif

namespace {
constexpr unsigned rate = 24000;
constexpr int target = rate * 70 / 1000 * sizeof(int16_t);   // 70 ms of mono samples

// Some versions of Qt can open a raw sink even in an incomplete installation.
// In that case leave sound off, without trying to load a missing backend on each tick.
bool hasBackend() {
  for (const auto &path : QCoreApplication::libraryPaths()) {
    const QDir dir(path + "/multimedia");
    for (const auto &file : dir.entryList(QDir::Files | QDir::Readable))
      if (QLibrary::isLibrary(file)) return true;
  }
  return false;
}

class Speaker final : public QObject {
public:
  void schedule() {
    // Even if the server stops responding, the GUI can carry on and the requests do not pile up.
    if (!scheduled_.exchange(true)) QMetaObject::invokeMethod(this, &Speaker::pump, Qt::QueuedConnection);
  }

private:
  void reset() {
    output_ = nullptr;
    if (sink_) sink_->reset();
    sink_.reset();
    device_.clear();
    offset_ = pending_ = 0;
  }

  void checkDevice() {
    if (!devices_) {
      static const bool available = hasBackend();
      if (!available) return;
      devices_ = std::make_unique<QMediaDevices>();
      connect(devices_.get(), &QMediaDevices::audioOutputsChanged, this, [this] { check_.invalidate(); });
    }
    // A server restart can leave an apparently open sink that takes no more samples.
    if (sink_ && (sink_->state() == QAudio::StoppedState || progress_.elapsed() > 1200)) reset();
    if (check_.isValid() && check_.elapsed() < 1000) return;
    check_.start();
    const QAudioDevice device = QMediaDevices::defaultAudioOutput();
    if (sink_ && device.id() == device_) return;
    reset();
    if (device.isNull()) return;
    QAudioFormat format;
    format.setSampleRate(rate);
    format.setChannelCount(1);
    format.setSampleFormat(QAudioFormat::Int16);
    sink_ = std::make_unique<QAudioSink>(device, format);
    sink_->setBufferSize(target);
#ifdef NPQ_AUDIO_TEST
    observeAudioSink(sink_.get());
#endif
    output_ = sink_->start();
    if (!output_) return reset();
    device_ = device.id();
    progress_.start();
  }

  void pump() {
    checkDevice();
    if (!output_) {
      npq_audio_silence();   // Do not replay old alarms when a device arrives.
    } else {
      int space = int(std::min<qint64>(target, sink_->bytesFree()));
      for (int i = 0; i < 4 && space > 0; ++i) {
        if (!pending_) {
          const int frames = std::min(512, space / 2);
          if (!frames) break;
          npq_audio_render(samples_, frames, rate);
          offset_ = 0;
          pending_ = frames * 2;
        }
        // A short write must not lose the end of a tone.
        const qint64 n = output_->write(reinterpret_cast<const char *>(samples_) + offset_, std::min(space, pending_));
        if (n <= 0) break;
        offset_ += int(n);
        pending_ -= int(n);
        space -= int(n);
        progress_.restart();
      }
    }
    scheduled_.store(false);
  }

  std::atomic_bool scheduled_{false};
  std::unique_ptr<QMediaDevices> devices_;
  std::unique_ptr<QAudioSink> sink_;
  QIODevice *output_ = nullptr;
  QByteArray device_;
  QElapsedTimer check_, progress_;
  int16_t samples_[512];
  int offset_ = 0, pending_ = 0;
};

Speaker *speaker = nullptr;
QThread *thread = nullptr;
}  // namespace

bool npq_audio_start() {
  if (speaker) return true;
  npq_audio_unmute();
  thread = new QThread;
  speaker = new Speaker;
  speaker->moveToThread(thread);
  QObject::connect(thread, &QThread::finished, speaker, &QObject::deleteLater);
  thread->start();
  return true;
}

void npq_audio_pump() {
  if (speaker) speaker->schedule();
}

void npq_audio_stop() {
  if (speaker) {
    thread->quit();
    thread->wait();
    delete thread;
    thread = nullptr;
    speaker = nullptr;
  }
  npq_audio_silence();
}
