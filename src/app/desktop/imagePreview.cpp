#include "imagePreview.h"
#include <QPainter>
#include <utility>

namespace demo
{
void ImagePreview::setImage(QImage next)
{
    image = std::move(next);
    update();
}

QSize ImagePreview::imageSize() const
{
    return image.size();
}

void ImagePreview::paintEvent(QPaintEvent* event)
{
    if (image.isNull())
    {
        QLabel::paintEvent(event);
        return;
    }
    const auto bounds = contentsRect();
    const auto size = image.size().scaled(bounds.size(), Qt::KeepAspectRatio);
    QRect target(QPoint(), size);
    target.moveCenter(bounds.center());
    QPainter painter(this);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(target, image);
}
} // namespace demo
