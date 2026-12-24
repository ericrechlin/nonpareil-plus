// SPDX-License-Identifier: GPL-2.0-or-later
// Tools > Printer Paper: the printed roll of the open calculator, scrolled, with its own menu (text, image, tear off).
#pragma once
#include <QAbstractScrollArea>
#include <QScrollBar>
#include <QTimer>
#include "qt_bridge.h"

namespace npq {
class FaceWidget;

class PaperWindow : public QAbstractScrollArea {
  Q_OBJECT
public:
  explicit PaperWindow(FaceWidget *face, QWidget *parent = nullptr);
  void refresh();                  // the roll or the window changed: the scroll range, and the picture
  int inkPixels();                 // pixels of the picture shown that are not paper (for tests)
  int scrollMax() const { return verticalScrollBar()->maximum(); }
signals:
  void tearRequested();            // a click on the roll
  void menuRequested(const QPoint &global);
protected:
  void paintEvent(QPaintEvent *) override;
  void resizeEvent(QResizeEvent *) override;
  void mouseReleaseEvent(QMouseEvent *) override;
  void contextMenuEvent(QContextMenuEvent *) override;
private:
  npq_app *app() const;
  void picture(QImage *image);
  FaceWidget *face_;
  QImage picture_;
  QString pictureKey_;
  QTimer timer_;
  npq_app *seenApp_ = nullptr;
  unsigned seenLines_ = 0, seenRevision_ = 0;
  int seenWidth_ = 0, seenHeight_ = 0;
};
}  // namespace npq
