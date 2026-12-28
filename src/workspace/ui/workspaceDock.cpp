#include "workspaceDock.h"
#include "../../flow/persistence/projectView.h"
#include "hostSafe.h"
#include "layoutMetrics.h"
#include "widgetHelpers.h"
#include <QComboBox>
#include <QFrame>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QToolButton>
#include <functional>
#include <utility>

namespace smartflow
{
namespace view_keys = detail::project_view;

using widget_helpers::column;
using widget_helpers::emphasize;

class WorkspaceDivider final : public QWidget
{
  public:
    bool vertical;
    std::function<void(int, int)> change;

    WorkspaceDivider(QWidget* parent, bool vertical) : QWidget(parent), vertical(vertical)
    {
        setFocusPolicy(Qt::StrongFocus);
        setCursor(vertical ? Qt::SplitHCursor : Qt::SplitVCursor);
        setAccessibleName(vertical ? "Resize columns" : "Resize rows");
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (change && (event->buttons() & Qt::LeftButton))
        {
            QPoint position{mapToParent(event->position().toPoint())};
            const std::function<void(int, int)> commit{change};
            commit(vertical ? position.x() : position.y(), 0);
        }
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        if (!change)
            return;
        int key{event->key()};
        if (key == (vertical ? Qt::Key_Left : Qt::Key_Up))
        {
            const std::function<void(int, int)> commit{change};
            commit(0, -3);
        }
        else if (key == (vertical ? Qt::Key_Right : Qt::Key_Down))
        {
            const std::function<void(int, int)> commit{change};
            commit(0, 3);
        }
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter{this};
        const bool focused{hasFocus()};
        QColor grip{palette().color(focused ? QPalette::Highlight : QPalette::WindowText)};
        if (!focused)
            grip.setAlphaF(.65f);
        painter.setPen(QPen(grip, focused ? 2 : 1));
        QPoint center{rect().center()};
        QPoint offset{vertical ? QPoint(0, 8) : QPoint(8, 0)};
        painter.drawLine(center - offset, center + offset);
    }
};

// A hidden place in the Tab order. Controls can go behind it, and Tab does not stop at it.
static QWidget* tabMark(QWidget* parent)
{
    auto mark{new QWidget(parent)};
    mark->setFocusPolicy(Qt::TabFocus);
    mark->hide();
    return mark;
}

class WorkspaceDockArea final : public QWidget
{
  public:
    std::function<void()> changed;

    void resizeEvent(QResizeEvent*) override
    {
        if (changed)
        {
            const std::function<void()> layout{changed};
            layout();
        }
    }
};

WorkspaceDock::WorkspaceDock(QWidget& workspaceWidget, QString viewerTitle, WorkspaceSnapshot readWorkspace,
                             WorkspaceEdit applyWorkspace, std::function<void()> refreshGantt)
    : workspaceWidget(workspaceWidget), readWorkspace(std::move(readWorkspace)),
      applyWorkspace(std::move(applyWorkspace)), refreshGantt(std::move(refreshGantt)),
      titles{{view_keys::graphPanel, "Pipeline graph"},
             {view_keys::viewerPanel, std::move(viewerTitle)},
             {view_keys::inspectorPanel, "Step inspector"},
             {view_keys::ganttPanel, "Execution Gantt"}}
{
}

void WorkspaceDock::build(QHBoxLayout* middle)
{
    area = new WorkspaceDockArea;
    middle->addWidget(area, 2);
}

void WorkspaceDock::attachPanels(Panels panels)
{
    const QMap<QString, QWidget*> contents{{view_keys::graphPanel, &panels.graph},
                                           {view_keys::inspectorPanel, &panels.inspector},
                                           {view_keys::viewerPanel, &panels.viewer},
                                           {view_keys::ganttPanel, &panels.gantt}};
    beforeViewer = tabMark(area);
    panels.viewer.setParent(nullptr); // so that its widgets are together in the Tab order, behind this mark
    for (const QString& id : titles.keys())
    {
        auto frame{new QFrame(area)};
        frame->setObjectName("panel");
        frame->setFrameShape(QFrame::StyledPanel);
        QVBoxLayout* layout{column(frame)};
        QHBoxLayout* row{widget_helpers::panelHeader(layout)};
        QLabel* title{widget_helpers::plainLabel(titles[id], row->parentWidget())};
        title->setObjectName("panelTitle");
        title->setWordWrap(true);
        emphasize(*title);
        row->addWidget(title, 1);
        auto select{new HostSafe<QComboBox>};
        select->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        select->setMinimumContentsLength(14);
        select->setMinimumWidth(84);
        select->setAccessibleName(titles[id] + " display");
        row->addWidget(select, 1);
        select->setObjectName("selector");
        auto close{new QToolButton(row->parentWidget())};
        close->setIcon(close->style()->standardIcon(QStyle::SP_TitleBarCloseButton, nullptr, close));
        close->setFocusPolicy(Qt::StrongFocus);
        close->setAccessibleName("Close " + titles[id] + " panel");
        close->setToolTip(close->accessibleName());
        close->setObjectName("close");
        row->addWidget(close);
        connectPanelHeader(id, select, close);
        layout->addWidget(contents.value(id), 1);
        frames[id] = frame;
        selectors[id] = select;
    }
    afterViewer = tabMark(area);
    for (bool vertical : {true, false})
    {
        auto divider{new WorkspaceDivider(area, vertical)};
        handles.append(divider);
        divider->change = [=](int pixel, int delta)
        {
            const int space{vertical ? area->width() : area->height()};
            QString key{vertical ? view_keys::columnKey : view_keys::rowKey};
            Object next{readWorkspace()};
            double value{delta ? next.value(key).toDouble() + delta : 100. * pixel / qMax(1, space)};
            next[key] = qBound(vertical ? view_keys::minColumn : view_keys::minRow, value,
                               vertical ? view_keys::maxColumn : view_keys::maxRow);
            commitWorkspace(std::move(next));
        };
    }
    area->changed = [this] { layoutDock(); };
}

void WorkspaceDock::connectPanelHeader(const QString& id, HostSafe<QComboBox>* selector, QToolButton* close)
{
    QObject::connect(close, &QToolButton::clicked, &workspaceWidget,
                     [this, id]
                     {
                         Object next{readWorkspace()};
                         auto panels = next[view_keys::panelsKey].toArray();
                         if (panels.size() > 1)
                         {
                             panels.removeAt(panels.toVariantList().indexOf(id));
                             next[view_keys::panelsKey] = panels;
                             commitWorkspace(std::move(next));
                         }
                     });
    selector->onChange(&QComboBox::activated, workspaceWidget,
                       [this, id, selector](int index)
                       {
                           auto choice{selector->itemData(index).toString()};
                           Object next{readWorkspace()};
                           auto panels = next[view_keys::panelsKey].toArray();
                           int slot{static_cast<int>(panels.toVariantList().indexOf(id))};
                           if (choice.startsWith("+"))
                               panels.append(choice.mid(1));
                           else
                           {
                               int other{static_cast<int>(panels.toVariantList().indexOf(choice))};
                               if (other >= 0)
                                   panels[other] = id;
                               panels[slot] = choice;
                           }
                           next[view_keys::panelsKey] = panels;
                           commitWorkspace(std::move(next));
                       });
}

void WorkspaceDock::layoutDock()
{
    int count{static_cast<int>(shown.size())};
    if (!count)
        return;
    int w{area->width()};
    int h{area->height()};
    int gap{metrics::panelGap};
    const Object workspace{readWorkspace()};
    int left{qRound((w - gap) * workspace[view_keys::columnKey].toDouble() / 100)};
    int top{qRound((h - gap) * workspace[view_keys::rowKey].toDouble() / 100)};
    auto put{[&](int i, int x, int y, int width, int height)
             {
                 if (i < count)
                     frames[shown[i].toString()]->setGeometry(x, y, qMax(1, width), qMax(1, height));
             }};
    put(0, 0, 0, count == 1 ? w : left, count <= 2 ? h : top);
    put(1, left + gap, 0, w - left - gap, count <= 2 ? h : top);
    put(2, 0, top + gap, count == 3 ? w : left, h - top - gap);
    put(3, left + gap, top + gap, w - left - gap, h - top - gap);
    handles[0]->setVisible(count >= 2);
    handles[0]->setGeometry(left, 0, gap, count == 3 ? top : h);
    handles[1]->setVisible(count >= 3);
    handles[1]->setGeometry(0, top, w, gap);
    if (shown.contains(view_keys::ganttPanel))
    {
        const std::function<void()> refresh{refreshGantt};
        refresh();
    }
}

bool WorkspaceDock::showingUseMode() const
{
    return arrangedUse;
}

void WorkspaceDock::refresh(bool use)
{
    const auto panels = readWorkspace()[view_keys::panelsKey].toArray();
    if (panels != arranged || use != arrangedUse)
    {
        arranged = panels;
        arrangedUse = use;
        // Use mode shows Viewer without the controls that rearrange the dock.
        shown = {};
        for (const QJsonValue& panel : panels)
            if (!use || panel == view_keys::viewerPanel)
                shown.append(panel);
        for (const QString& id : frames.keys())
        {
            QWidget* frame{frames[id]};
            frame->setVisible(shown.contains(id));
            QLabel* title{frame->findChild<QLabel*>("panelTitle")};
            QComboBox* box{frame->findChild<QComboBox*>("selector")};
            QToolButton* close{frame->findChild<QToolButton*>("close")};
            title->setVisible(use);
            box->setVisible(!use);
            close->setVisible(!use);
            box->clear();
            for (const QString& name : QStringList{view_keys::graphPanel, view_keys::viewerPanel, view_keys::ganttPanel,
                                                   view_keys::inspectorPanel})
                box->addItem(titles[name], name);
            for (const QString& name : titles.keys())
                if (!panels.contains(name))
                    box->addItem("Add " + titles[name] + " panel", "+" + name);
            box->setCurrentIndex(box->findData(id));
            close->setEnabled(panels.size() > 1);
        }
        area->setVisible(!shown.isEmpty());
    }
    layoutDock();
}

void WorkspaceDock::orderTabs()
{
    QWidget* last{beforeViewer};
    const auto append{[&last](QWidget* stop)
                      {
                          QWidget::setTabOrder(last, stop);
                          last = stop;
                      }};
    // Each panel starts with its selector. The rest keeps its own order.
    for (const QJsonValue& id : shown)
    {
        // A host can put any widget into the Viewer, and moving some of them breaks the order. They stay where they
        // are, and the other panels go before or after them.
        const bool viewer{id == view_keys::viewerPanel};
        QWidget* first{selectors[id.toString()]};
        const QWidget* part{viewer ? first->parentWidget() : frames[id.toString()]};
        QList<QWidget*> stops{first};
        for (QWidget* widget{first->nextInFocusChain()}; widget != first; widget = widget->nextInFocusChain())
            if (part->isAncestorOf(widget) && widget->focusPolicy() & Qt::TabFocus && !widget->focusProxy())
                stops << widget;
        for (QWidget* stop : stops)
            append(stop);
        if (viewer)
            last = afterViewer;
    }
    for (WorkspaceDivider* divider : handles)
        append(divider);
}

void WorkspaceDock::commitWorkspace(Object next)
{
    const WorkspaceEdit edit{applyWorkspace};
    edit(std::move(next));
}

void WorkspaceDock::silence()
{
    if (area)
        area->changed = {};
    for (WorkspaceDivider* divider : handles)
        divider->change = {};
}
} // namespace smartflow
