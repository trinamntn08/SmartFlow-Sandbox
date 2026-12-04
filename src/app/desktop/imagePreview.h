#pragma once
#include <QImage>
#include <QLabel>

namespace demo
{
class ImagePreview final : public QLabel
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
