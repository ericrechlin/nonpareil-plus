// SPDX-License-Identifier: GPL-2.0-or-later
// The calculator's face: paints the core's pixels at the screen's device pixel ratio and turns the mouse
// and keyboard into core input.
#pragma once
#include <functional>
#include <QImage>
#include <QWidget>
#include <QElapsedTimer>
#include <QHash>
#include <QTimer>
#include "qt_bridge.h"

namespace npq {
class FaceWidget : public QWidget {
  Q_OBJECT
public:
  explicit FaceWidget(QWidget *parent = nullptr);
  ~FaceWidget() override;
  // Open a calculator from its KML (or replace the one shown); false with the core's error in `error`.
  bool open(const QString &kml, QString *error);
  bool adopt(npq_app *next);   // show an app opened elsewhere; the widget owns it from now on
  std::function<bool()> mayClose;   // asked before the calculator shown is closed for another one; false keeps it
  npq_app *app() const { return app_; }
  // The card shown on the face (Tools > Card Library > Show card, a card read or inserted): painted in the face's card band.
  void setCardCatalogProvider(std::function<npq_card_catalog *()> provider) { cards_ = std::move(provider); bandKey_.clear(); update(); }
  QRect cardBandRect() const { return bandRect_; }   // where it was last painted, on the widget; empty: no card
  bool cardBandIsText() const { return bandText_; }
  QStringList cardBandLabels() const { return bandLabels_; }   // the five key labels of the card on the band
  QImage cardBandImage() const { return bandImage_; }
  // The fonts the card's lettering is drawn in: the system's, then the card drawing's own (Heros), so a character the system font lacks
  // (the card arrow) comes from the glyph source the drawn card uses.
  static QStringList cardTextFamilies();
  static bool cardTextCovers(char32_t character);   // some font of that list has the character
  bool clickCardBand(const QPoint &widgetPoint);   // a click on the card switches it between its drawing and its text
  // The face as the user sees it, in device pixels (what Copy Display as Image copies).
  QImage image() const { return image_; }
  // A zoom: 1x is the size Windows gives 1x at 100% (the face's longest side 600 logical pixels, a quarter of that again for the
  // HP-01's 300), whatever the face's own design size; the face's logical size is that times the zoom.
  void setZoom(double zoom);
  QSizeF oneX() const;                       // the face at 1x, in logical pixels
  double zoom() const { return zoom_; }
  // Show the calculator with another skin (keeps the machine); false with the core's reason.
  void syncDesign();   // the proportions of the face the core shows now (after it was turned)
  void setAllowOrientationTurn(bool on) { allowOrientationTurn_ = on; }
  bool selectSkin(const QString &kml, QString *error);
  QSize designSize() const { return QSize(designWidth_, designHeight_); }   // the face as the model draws it
  bool adaptive() const { return app_ && npq_adaptive(app_); }
  // A window the compositor sizes freely (Wayland) cannot be held to the face's proportions while it is dragged, so the
  // face keeps them itself: it is drawn as large as fits, centered, the rest of the widget is transparent (the window
  // is a translucent one) and takes no clicks. Off: the face fills the widget.
  void setLetterbox(bool on);
  bool letterbox() const { return letterbox_; }
  // While the user resizes the window: the face keeps its proportions inside whatever size the window has, at the edges that stand still.
  void setSizing(bool on, bool right = false, bool bottom = false);
  // The widget's margin (where the face does not reach) and the face's own see-through parts are transparent: the window is a
  // translucent one. Off: the margin is black.
  void setTransparentMargins(bool on);
  // Where there is no translucency (an X server with no compositing: WSLg's window system draws a window's transparent parts black), the window
  // itself is cut to the face: with this on, shapeChanged gives the pixels the face covers (any alpha above 0), in widget coordinates.
  void setScaling(int mode) { scaling_ = mode; update(); }
  int scaling() const { return scaling_; }
  void setReportShape(bool on) { reportShape_ = on; shapeKey_.clear(); update(); }
  // A window with no title bar has no frame to size it by: the face's own edges take the pointer for that.
  void setFrameless(bool on);
  bool transparentMargins() const { return transparent_; }
  QRect faceRect() const;                      // where the face is, in widget coordinates
  QPoint coreAt(const QPointF &pos) const { return onFace(pos); }   // the core's point, or (-1, -1) off the face
  // Whether a press here takes hold of the window (a Wayland window has no title bar to drag): the display glass,
  // or with `dragAnywhere` any part of the face that is not a key.
  void setDragAnywhere(bool on) { dragAnywhere_ = on; }
  bool dragStartsMove(const QPointF &pos) const;
  QSize sizeHint() const override;
  // Run the calculator `seconds` of real time and repaint if the face changed.
  void step(double seconds);
  // Paint the face again (after a view option changed in the core) and show it.
  void refresh();
  void setRatioForTest(double ratio) { ratioForTest_ = ratio; }   // as if the window were on a screen of this scale
signals:
  void shapeChanged(const QRegion &covered);
  void contextMenuAt(const QPoint &global);   // right button on the face away from the keys
  void faceChanged();   // a new calculator or a new face size
  void closing();       // the calculator shown is about to be closed for another one (it is still open)
  void userInput();     // a key or the pointer was pressed on the face
  void speedHold(bool on);   // F12 went down (16 times the speed while held) or up
protected:
  void paintEvent(QPaintEvent *) override;
  void resizeEvent(QResizeEvent *) override;
  void mousePressEvent(QMouseEvent *) override;
  void mouseMoveEvent(QMouseEvent *) override;
  void contextMenuEvent(QContextMenuEvent *) override;
  void mouseReleaseEvent(QMouseEvent *) override;
#ifdef Q_OS_MACOS
  bool event(QEvent *) override;   // Tab is the calculator's, not Qt's focus change
#endif
  void keyPressEvent(QKeyEvent *) override;
  void keyReleaseEvent(QKeyEvent *) override;
  void focusOutEvent(QFocusEvent *) override;
private:
  QPoint onFace(const QPointF &pos) const;
  void grab();
  void fitToWidget(bool followDesign = false);   // followDesign: the face shown sets the proportions to keep (a resize)
  bool resizeTurnsFace() const;                  // a free resize whose shape would show the other orientation
  QPoint toCore(const QPointF &p) const;
  double ratio() const { return ratioForTest_ > 0 ? ratioForTest_ : devicePixelRatioF(); }
  double fittedRatio_ = 0;     // the screen's scale the face was last drawn for
  bool speedHoldKey(const QKeyEvent *e, bool down);
  bool holdF12_ = false;
  double ratioForTest_ = 0;
  npq_app *app_ = nullptr;
  QImage image_;
  bool reportShape_ = false;
  int scaling_ = 0;                  // Settings > Smooth scaling: 0 Lanczos, 1 Halftone, 2 Nearest neighbor
  npq_scaler *scaler_ = nullptr;
  quint64 revision_ = 0;             // changes whenever image_ does, for the resampler's cache
  QString shapeKey_;
  void updateShape(const QRect &box);
  void paintFacePaper(QPainter &p, const QRect &box);   // the faceplate's own paper, in the HP printer font when that is the style
  QImage facePaper_;
  QString facePaperKey_;
  void paintCardBand(QPainter &p, const QRect &box);
  void paintBandText(QImage &img, const npq_band_info &info, const int content[4], const int band[4]);
  npq_card_band *band_ = nullptr;
  std::function<npq_card_catalog *()> cards_;
  QImage bandImage_;
  QString bandKey_;
  QStringList bandLabels_;
  QRect bandRect_;
  bool bandText_ = false;
  double zoom_ = 1.0;
  int designWidth_ = 0, designHeight_ = 0;   // the face as opened, in core pixels, at zoom 1
  bool sizing_ = false, right_ = false, bottom_ = false;   // setSizing
  bool letterbox_ = false, dragAnywhere_ = false, transparent_ = false, frameless_ = false;
  bool allowOrientationTurn_ = false;
  bool fittedOnce_ = false;                  // the face has been drawn for a real widget size
  bool liveResize_ = false;                  // stretch the last raster until the size stops changing
  QElapsedTimer sinceResize_;                // since the last resize was dealt with
  qint64 burstMs_ = 80;                      // a resize that comes sooner than this after the last one belongs to the same drag
  QTimer settleFit_;                         // draws the face again at the size the resize ended at
  Qt::Edges edgesAt(const QPointF &p) const;
  bool pressing_ = false;                    // the left button went down on the face and is still down
  QHash<int, int> down_;                     // physical key -> host code, for its release
};
}  // namespace npq
