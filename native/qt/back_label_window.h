// SPDX-License-Identifier: GPL-2.0-or-later
// View > Back Label: the back of the open calculator in a window of its own, drawn sharp at the size shown. One per calculator;
// its size and place are remembered per model. It closes when the calculator it follows has no back label.
#pragma once
#include <QImage>
#include <QWidget>
#include "qt_bridge.h"

namespace npq {
class FaceWidget;

class BackLabelWindow : public QWidget {
  Q_OBJECT
public:
  BackLabelWindow(FaceWidget *face, QWidget *parent = nullptr);
  void open();                     // size it the first time, or restore the remembered shape, and show it
  void refresh();                  // the calculator changed: follow its model, or close when it has no label
  QSize labelSize() const { return image_.size(); }   // what the last paint drew (for tests)
  int inkPixels() const;           // pixels of the label that are not the window's background (for tests)
  void setRatioForTest(double ratio) { ratioForTest_ = ratio; shownFor_ = QSize(); render(); }   // as if on a screen of this scale
signals:
  void shownChanged(bool shown);   // the window opened or closed, by the menu, its close button or the calculator having no back
protected:
  void showEvent(QShowEvent *) override;
  void hideEvent(QHideEvent *) override;
  void paintEvent(QPaintEvent *) override;
  void resizeEvent(QResizeEvent *) override;
  void moveEvent(QMoveEvent *) override;
  void closeEvent(QCloseEvent *) override;
private:
  void render();
  void remember();
  FaceWidget *face_;
  QImage image_;
  QSize shownFor_;                 // the size in the screen's pixels the label was drawn for
  double ratioForTest_ = 0;
  QByteArray model_;
};
}  // namespace npq
