#include "CameraView.h"

#include <QQuickWindow>
#include <QSGImageNode>
#include <cstring>

CameraView::CameraView() : scanner_(std::make_unique<core::Scanner>(*this)) { setFlag(ItemHasContents); }

void CameraView::picture(const uint8_t *rgba, int width, int height) {
  if (picture_.size() != QSize(width, height) || !picture_.isDetached()) picture_ = QImage(width, height, QImage::Format_RGBX8888);
  std::memcpy(picture_.bits(), rgba, size_t(width) * size_t(height) * 4);
  fresh_ = true;
  update();
}

QSGNode *CameraView::updatePaintNode(QSGNode *old, UpdatePaintNodeData *) {
  auto *n = static_cast<QSGImageNode *>(old);
  if (!scanner_->seeing() || picture_.isNull()) {
    delete n;
    return nullptr;
  }
  if (!n) {
    n = window()->createImageNode();
    n->setOwnsTexture(true);
    n->setFiltering(QSGTexture::Linear);
    fresh_ = true;
  }
  if (fresh_) n->setTexture(window()->createTextureFromImage(picture_, QQuickWindow::TextureIsOpaque)), fresh_ = false;
  // It fills the page: what does not fit of it is left out.
  const QSizeF seen = QSizeF(width(), height()).scaled(picture_.size(), Qt::KeepAspectRatio);
  n->setSourceRect(QRectF(QPointF((picture_.width() - seen.width()) / 2, (picture_.height() - seen.height()) / 2), seen));
  n->setRect(boundingRect());
  return n;
}
