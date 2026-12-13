#pragma once
#include <smartflow/stepRegistry.h>
#include <QImage>

namespace demo
{
smartflow::Object imageValue(const QImage& image);
QImage imageFromValue(const QJsonValue& value);
QImage loadImage(const QString& path);
void addImageSteps(smartflow::Registry& registry);
} // namespace demo
