#pragma once
#include <smartflow/stepRegistry.h>
#include <QWidget>

namespace smartflow
{
class CanvasWidget final : public QWidget
{
  public:
    CanvasWidget(const Registry&, const Object& workspace, QWidget* parent = nullptr);
    std::function<void(QString)> select;
    std::function<void(QString)> remove;
    std::function<void(QString)> message;
    std::function<void(QString, QPointF)> moveNode;
    std::function<void(Object, QPointF)> add;
    std::function<void(Object, Object, Object)> wire;
    std::function<void(Object)> setView;
    Object reports;
    void zoom(double factor, QPointF center);
    void fit();
    QWidget* viewTools{nullptr};

  protected:
    void resizeEvent(QResizeEvent*) override;
    bool event(QEvent*) override;
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void contextMenuEvent(QContextMenuEvent*) override;

  private:
    const Registry& registry;
    const Object& workspace;

    enum Gesture
    {
        Idle,
        Pan,
        Move,
        Wire
    } gesture{Idle};

    Qt::MouseButton gestureButton{Qt::NoButton}; // the button whose release ends the gesture

    QPointF start;
    QPointF last;
    QPointF origin;
    QPointF offset;
    double panScale{1};
    QString moving;
    int focusedPart{-1};
    QList<Object> keyboardParts() const;
    Object source;
    Object previous;
    QPointF translation() const;
    double scale() const;
    QPointF world(QPointF p) const;
    QPointF position(QString) const;
    QStringList ports(Object node, bool output) const;
    QSizeF extent(Object node) const;
    QPointF anchor(Object, bool) const;
    Object hitPort(QPointF, bool) const;
    QString hitNode(QPointF) const;
    void commitView(QPointF, double);
    void selectNode(QString);
    void connectTo(Object target);
};
} // namespace smartflow
