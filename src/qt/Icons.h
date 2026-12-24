// image://icon/NAME/RRGGBB: an icon of data/icons in a colour.
#pragma once
#include <QQuickImageProvider>

class Icons : public QQuickImageProvider {
 public:
  Icons() : QQuickImageProvider(QQuickImageProvider::Image) {}
  QImage requestImage(const QString &id, QSize *size, const QSize &requested) override;
};

/// "image://drawing/<an SVG>": a picture that the server sent.
class Drawings : public QQuickImageProvider {
 public:
  Drawings() : QQuickImageProvider(Image) {}
  QImage requestImage(const QString &id, QSize *size, const QSize &requested) override;
};

/// image://code/TEXT: a QR code; the text comes encoded for an address.
class Codes : public QQuickImageProvider {
 public:
  Codes() : QQuickImageProvider(QQuickImageProvider::Image) {}
  QImage requestImage(const QString &id, QSize *size, const QSize &requested) override;
};
