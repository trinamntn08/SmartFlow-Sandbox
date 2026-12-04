#pragma once
#include <smartflow/Flow.h>
#include <QImage>

namespace demo {
smartflow::Object imageValue(const QImage& image);
QImage imageFromValue(const QJsonValue& value);
QImage loadImage(const QString& path);
} // namespace demo
