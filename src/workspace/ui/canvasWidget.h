#pragma once
#include <smartflow/stepRegistry.h>
#include <QWidget>

namespace smartflow
{
struct ViewerPort;

class CanvasWidget final : public QWidget
{
  public:
    CanvasWidget(const Registry&, Object workspace, QWidget* parent = nullptr);
    std::function<void(QString)> select;
    std::function<void(const ViewerPort&)> viewPort;
    std::function<bool(const QString&, const ViewerPort&)> isViewingPort;
    std::function<void(QString)> remove;
    std::function<void(QString)> message;
    std::function<void(QString, QPointF)> moveNode;
    std::function<void(Object, QPointF)> add;
    std::function<void(Object, Object, Object)> wire;
    std::function<void(QPointF, double)> setView;
    Object reports;
    void zoom(double factor, QPointF center);
    void fit();
    void resetInteraction();
    void setWorkspace(Object workspace, bool documentChanged);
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
    // Display snapshot supplied by WorkspaceGraphPanel after project edits.
    Object workspace;

    enum class Phase
    {
        Idle,
        Armed,
        Pan,
        Move,
        Wire
    };

    struct GestureState
    {
        Phase phase{Phase::Idle};
        Qt::MouseButton button{Qt::NoButton};
        QPointF start;
        QPointF last;
        QPointF origin;
        QPointF offset;
        double panScale{1};
        QString moving;
        Object source;
        Object previous;
    } gesture;

    Object focusedPart;
    quint64 documentRevision{0};
    QList<Object> keyboardParts() const;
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
    void dispatchWire(Object from, Object target, Object previous);
};
} // namespace smartflow
