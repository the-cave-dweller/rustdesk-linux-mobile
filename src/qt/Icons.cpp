#include "Icons.h"

#include <qrencode.h>

#include <QFile>
#include <QPainter>
#include <QSvgRenderer>
#include <QUrl>

QImage Icons::requestImage(const QString &id, QSize *size, const QSize &requested) {
  // The size asked for already counts the pixels of the screen.
  const QSize wanted(requested.width() > 0 ? requested.width() : 24, requested.height() > 0 ? requested.height() : 24);
  QImage image(wanted, QImage::Format_ARGB32_Premultiplied);
  image.fill(Qt::transparent);
  if (size) *size = wanted;
  const QString name = id.section('/', 0, 0);
  // The marks of the providers keep their colours.
  const bool mark = name.startsWith("auth-");
  QFile file(":/icons/rd-" + name + (mark ? ".svg" : "-symbolic.svg"));
  if (!file.open(QIODevice::ReadOnly)) {
    if (!name.isEmpty()) qWarning("There is no icon named %s", qPrintable(name));
    return image;
  }
  QSvgRenderer svg(file.readAll());
  QPainter painter(&image);
  painter.setRenderHint(QPainter::Antialiasing);
  svg.setAspectRatioMode(Qt::KeepAspectRatio);
  svg.render(&painter, QRectF(QPointF(0, 0), QSizeF(wanted)));
  if (mark) return image;
  // The drawing only says where there is ink.
  painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
  painter.fillRect(image.rect(), QColor("#" + id.section('/', 1, 1)));
  return image;
}

QImage Drawings::requestImage(const QString &id, QSize *size, const QSize &requested) {
  const QSize wanted(requested.width() > 0 ? requested.width() : 24, requested.height() > 0 ? requested.height() : 24);
  QImage image(wanted, QImage::Format_ARGB32_Premultiplied);
  image.fill(Qt::transparent);
  if (size) *size = wanted;
  QSvgRenderer svg(QUrl::fromPercentEncoding(id.toUtf8()).toUtf8());
  if (!svg.isValid()) return image;
  QPainter painter(&image);
  painter.setRenderHint(QPainter::Antialiasing);
  svg.setAspectRatioMode(Qt::KeepAspectRatio);
  svg.render(&painter, QRectF(QPointF(0, 0), QSizeF(wanted)));
  return image;
}

QImage Codes::requestImage(const QString &id, QSize *size, const QSize &) {
  QImage image;
  QRcode *code = QRcode_encodeString(QUrl::fromPercentEncoding(id.toUtf8()).toUtf8().constData(), 0, QR_ECLEVEL_M, QR_MODE_8, 1);
  if (!code) return image;
  constexpr int border = 3, dot = 6;
  const int side = (code->width + 2 * border) * dot;
  image = QImage(side, side, QImage::Format_RGB32);
  image.fill(Qt::white);
  QPainter painter(&image);
  for (int y = 0; y < code->width; ++y)
    for (int x = 0; x < code->width; ++x)
      if (code->data[y * code->width + x] & 1) painter.fillRect((x + border) * dot, (y + border) * dot, dot, dot, Qt::black);
  QRcode_free(code);
  if (size) *size = image.size();
  return image;
}
