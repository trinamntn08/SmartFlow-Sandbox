#pragma once
#include "canvasScene.h"
#include <smartflow/stepRegistry.h>
#include <QWidget>

QT_BEGIN_NAMESPACE
class QMenu;
class QPainter;
QT_END_NAMESPACE

namespace smartflow
{
struct ViewerPort;

/// @brief Paints the graph of the workspace and turns mouse and keyboard input into the edits below.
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
    void zoom(double factor, QPointF center);
    void fit();
    void resetInteraction();
    void setWorkspace(Object workspace, bool documentChanged);
    void setReports(Object nextReports);  // the run's report of each step, by its ID
    void setViewTools(QWidget* controls); // a child to keep in the lower right corner, from the next resize on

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
    CanvasScene scene;
    Object reports;
    QWidget* viewTools{nullptr};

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

    struct MenuEntries;

    Object focusedPart;
    quint64 documentRevision{0};
    qint64 wheelDistance{0};
    void paintGrid(QPainter& painter, const QColor& color) const;
    void paintWires(QPainter& painter, const QColor& accent, const QColor& text) const;
    void paintCards(QPainter& painter, const QPalette& colors, const QColor& accent) const;
    void paintFocus(QPainter& painter, const QColor& text) const;
    void focusPart(Object part); // a stop of the Tab key, or nothing
    void describeFocus();
    QPointF translation() const;
    double scale() const;
    QPointF world(QPointF p) const;
    void commitView(QPointF, double);
    void selectNode(QString);
    void connectTo(Object target);
    void dispatchWire(Object from, Object target, Object previous);
    MenuEntries fillContextMenu(QMenu& menu, const QString& id) const;
    void viewNodePort(const QString& id, const ViewerPort& port);
};
} // namespace smartflow
