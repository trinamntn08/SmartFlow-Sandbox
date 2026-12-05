#pragma once
#include <QImage>
#include <QLabel>

namespace demo
{
class ImagePreviewWidget final : public QLabel
{
  public:
    using QLabel::QLabel;

    void setImage(QImage next);
    QSize imageSize() const;

  protected:
    void paintEvent(QPaintEvent* event) override;

  private:
    QImage image;
};
} // namespace demo
