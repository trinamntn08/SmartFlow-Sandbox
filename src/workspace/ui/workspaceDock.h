#pragma once
#include <smartflow/types.h>
#include <QList>
#include <QMap>
#include <QString>
#include <functional>

QT_BEGIN_NAMESPACE
class QHBoxLayout;
class QWidget;
QT_END_NAMESPACE

namespace smartflow
{
class WorkspaceDockArea;
class WorkspaceDivider;

/// @brief Mounts the editor panels and projects their saved arrangement onto the dock.
class WorkspaceDock final
{
  public:
    struct Panels
    {
        QWidget& graph;
        QWidget& viewer;
        QWidget& inspector;
        QWidget& gantt;
        QWidget& results;
    };

    using WorkspaceSnapshot = std::function<Object()>;
    using WorkspaceEdit = std::function<void(Object)>;

    WorkspaceDock(QWidget& editor, QString viewerTitle, WorkspaceSnapshot readWorkspace, WorkspaceEdit applyWorkspace,
                  std::function<void()> refreshTimeline);

    void build(QHBoxLayout* middle);
    void attachPanels(Panels panels);
    void refresh(bool use);
    void silence();

  private:
    void layoutDock();
    void commitWorkspace(Object next);

    QWidget& editor;
    WorkspaceSnapshot readWorkspace;
    WorkspaceEdit applyWorkspace;
    std::function<void()> refreshTimeline;
    QMap<QString, QString> titles;
    WorkspaceDockArea* area{nullptr};
    QMap<QString, QWidget*> frames;
    QList<WorkspaceDivider*> handles;
    Array shown;
    Array arranged;
    bool arrangedUse{false};
};
} // namespace smartflow
