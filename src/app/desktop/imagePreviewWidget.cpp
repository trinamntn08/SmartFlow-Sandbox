#include "imagePreviewWidget.h"
#include <QPainter>
#include <utility>

namespace demo
{
void ImagePreviewWidget::setImage(QImage next)
{
    image = std::move(next);
    update();
}

QSize ImagePreviewWidget::imageSize() const
{
    return image.size();
}

void ImagePreviewWidget::paintEvent(QPaintEvent* event)
{
    if (image.isNull())
    {
        QLabel::paintEvent(event);
        return;
    }
    const QRect bounds{contentsRect()};
    const QSize size{image.size().scaled(bounds.size(), Qt::KeepAspectRatio)};
    QRect target{QPoint(), size};
    target.moveCenter(bounds.center());
    QPainter painter{this};
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(target, image);
}
} // namespace demo
