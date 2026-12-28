#pragma once
#include <smartflow/types.h>
#include <QList>
#include <QMap>
#include <QString>
#include <functional>

QT_BEGIN_NAMESPACE
class QComboBox;
class QHBoxLayout;
class QToolButton;
class QWidget;
QT_END_NAMESPACE

namespace smartflow
{
class WorkspaceDockArea;
class WorkspaceDivider;
template <class Control> class HostSafe;

/// @brief Mounts the workspace panels and applies their saved arrangement.
class WorkspaceDock final
{
  public:
    struct Panels
    {
        QWidget& graph;
        QWidget& viewer;
        QWidget& inspector;
        QWidget& gantt;
    };

    using WorkspaceSnapshot = std::function<Object()>;
    using WorkspaceEdit = std::function<void(Object)>;

    WorkspaceDock(QWidget& workspaceWidget, QString viewerTitle, WorkspaceSnapshot readWorkspace,
                  WorkspaceEdit applyWorkspace, std::function<void()> refreshGantt);

    void build(QHBoxLayout* middle);
    void attachPanels(Panels panels);
    bool showingUseMode() const;
    void refresh(bool use);
    // Lets Tab go through the panels as they are on screen. Call it again when a panel has new controls.
    void orderTabs();
    void silence();

  private:
    void connectPanelHeader(const QString& id, HostSafe<QComboBox>* selector, QToolButton* close);
    void layoutDock();
    void commitWorkspace(Object next);

    QWidget& workspaceWidget;
    WorkspaceSnapshot readWorkspace;
    WorkspaceEdit applyWorkspace;
    std::function<void()> refreshGantt;
    QMap<QString, QString> titles;
    WorkspaceDockArea* area{nullptr};
    QMap<QString, QWidget*> frames;
    QMap<QString, QWidget*> selectors;
    QWidget* beforeViewer{nullptr}; // places in the Tab order
    QWidget* afterViewer{nullptr};
    QList<WorkspaceDivider*> handles;
    Array shown;
    Array arranged;
    bool arrangedUse{false};
};
} // namespace smartflow
