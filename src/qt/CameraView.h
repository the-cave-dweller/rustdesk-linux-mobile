// What the camera sees while it looks for a QR code.
#pragma once
#include <QImage>
#include <QQuickItem>
#include <memory>

#include "Scanner.h"

class CameraView : public QQuickItem, public core::Scanner::View {
  Q_OBJECT
  Q_PROPERTY(QString message READ message NOTIFY stateChanged)
  Q_PROPERTY(bool seeing READ seeing NOTIFY stateChanged)
  Q_PROPERTY(bool canFlip READ canFlip NOTIFY stateChanged)
  Q_PROPERTY(bool canLight READ canLight NOTIFY stateChanged)
  Q_PROPERTY(bool light READ light WRITE setLight NOTIFY stateChanged)
 public:
  CameraView();
  QString message() const { return QString::fromStdString(scanner_->message); }
  bool seeing() const { return scanner_->seeing(); }
  bool canFlip() const { return scanner_->canFlip(); }
  bool canLight() const { return scanner_->canLight(); }
  bool light() const { return scanner_->light(); }
  void setLight(bool on) { scanner_->setLight(on); }
  Q_INVOKABLE void start() { scanner_->start(); }
  Q_INVOKABLE void flip() { scanner_->flip(); }
  Q_INVOKABLE void pickImage() { scanner_->pickImage(); }

  void picture(const uint8_t *rgba, int width, int height) override;
  void changed() override { Q_EMIT stateChanged(), update(); }
  void finished() override { Q_EMIT done(); }

 Q_SIGNALS:
  void stateChanged();
  void done();

 protected:
  QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;

 private:
  std::unique_ptr<core::Scanner> scanner_;
  QImage picture_;
  bool fresh_ = false;
};
