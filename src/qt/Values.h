// From the types of the core to the ones QML reads.
#pragma once
#include <QString>
#include <QVariant>

#include "Keys.h"
#include "Model.h"

inline QString q(const std::string &s) { return QString::fromStdString(s); }
inline std::string s(const QString &q) { return q.toStdString(); }

QVariantMap values(const core::MenuItem &i);
QVariantMap values(const core::Item &i);
QVariantMap values(const core::Dialog &d);
QVariantMap values(const core::Row &r);
QVariantList values(const std::vector<core::Section> &sections);
QVariantList keys(const std::vector<core::KeyCap> &caps);
core::json fromValues(const QVariantMap &m);
