#include "workspaceDock.h"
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
            grip.setAlphaF(.65);
        painter.setPen(QPen(grip, focused ? 2 : 1));
        QPoint center{rect().center()};
        QPoint offset{vertical ? QPoint(0, 8) : QPoint(8, 0)};
        painter.drawLine(center - offset, center + offset);
    }
};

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

WorkspaceDock::WorkspaceDock(QWidget& editor, QString viewerTitle, WorkspaceSnapshot readWorkspace,
                             WorkspaceEdit applyWorkspace, std::function<void()> refreshTimeline)
    : editor(editor), readWorkspace(std::move(readWorkspace)), applyWorkspace(std::move(applyWorkspace)),
      refreshTimeline(std::move(refreshTimeline)), titles{{"graph", "Pipeline graph"},
                                                          {"viewer", std::move(viewerTitle)},
                                                          {"inspector", "Step inspector"},
                                                          {"gantt", "Execution Gantt"},
                                                          {"results", "Results"}}
{
}

void WorkspaceDock::build(QHBoxLayout* middle)
{
    area = new WorkspaceDockArea;
    middle->addWidget(area, 2);
}

void WorkspaceDock::attachPanels(Panels panels)
{
    const QMap<QString, QWidget*> contents{{"graph", &panels.graph},
                                           {"inspector", &panels.inspector},
                                           {"viewer", &panels.viewer},
                                           {"gantt", &panels.gantt},
                                           {"results", &panels.results}};
    for (const QString& id : titles.keys())
    {
        auto frame{new QFrame(area)};
        frame->setObjectName("panel");
        frame->setFrameShape(QFrame::StyledPanel);
        QVBoxLayout* layout{column(frame)};
        auto top{new QWidget(frame)};
        top->setObjectName("panelHeader");
        auto row{new QHBoxLayout(top)};
        row->setContentsMargins(10, 3, 6, 3);
        QLabel* title{widget_helpers::plainLabel(titles[id], top)};
        title->setObjectName("panelTitle");
        title->setWordWrap(true);
        emphasize(*title);
        row->addWidget(title, 1);
        auto select{new QComboBox};
        select->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        select->setMinimumContentsLength(14);
        select->setMinimumWidth(84);
        select->setAccessibleName(titles[id] + " display");
        row->addWidget(select, 1);
        select->setObjectName("selector");
        auto close{new QToolButton(top)};
        close->setIcon(close->style()->standardIcon(QStyle::SP_TitleBarCloseButton, nullptr, close));
        close->setFocusPolicy(Qt::StrongFocus);
        close->setAccessibleName("Close " + titles[id] + " panel");
        close->setToolTip(close->accessibleName());
        close->setObjectName("close");
        row->addWidget(close);
        QObject::connect(close, &QToolButton::clicked, &editor,
                         [=]
                         {
                             Object next{readWorkspace()};
                             auto panels{next["panels"].toArray()};
                             if (panels.size() > 1)
                             {
                                 panels.removeAt(panels.toVariantList().indexOf(id));
                                 next["panels"] = panels;
                                 commitWorkspace(std::move(next));
                             }
                         });
        QObject::connect(select, &QComboBox::activated, &editor,
                         [=](int index)
                         {
                             auto choice{select->itemData(index).toString()};
                             Object next{readWorkspace()};
                             auto panels{next["panels"].toArray()};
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
                             next["panels"] = panels;
                             commitWorkspace(std::move(next));
                         });
        layout->addWidget(top);
        layout->addWidget(contents.value(id), 1);
        frames[id] = frame;
    }
    for (bool vertical : {true, false})
    {
        auto divider{new WorkspaceDivider(area, vertical)};
        handles.append(divider);
        divider->change = [=](int pixel, int delta)
        {
            int space{vertical ? area->width() : area->height()};
            if (vertical && shown.size() == 5)
                space -= qBound(180, int(space * .21), 368) + 7;
            QString key{vertical ? "column" : "row"};
            Object next{readWorkspace()};
            double value{delta ? next.value(key).toDouble() + delta : 100. * pixel / qMax(1, space)};
            next[key] = qBound(vertical ? 27. : 30., value, vertical ? 73. : 75.);
            commitWorkspace(std::move(next));
        };
    }
    area->changed = [this] { layoutDock(); };
}

void WorkspaceDock::layoutDock()
{
    int count{static_cast<int>(shown.size())};
    if (!count)
        return;
    int w{area->width()};
    int h{area->height()};
    int gap{7};
    int side{count == 5 ? qBound(180, int(w * .21), 368) : 0};
    int main{w - (side ? side + gap : 0)};
    const Object workspace{readWorkspace()};
    int left{qRound((main - gap) * workspace["column"].toDouble() / 100)};
    int top{qRound((h - gap) * workspace["row"].toDouble() / 100)};
    auto put{[&](int i, int x, int y, int width, int height)
             {
                 if (i < count)
                     frames[shown[i].toString()]->setGeometry(x, y, qMax(1, width), qMax(1, height));
             }};
    put(0, 0, 0, count == 1 ? w : left, count <= 2 ? h : top);
    put(1, left + gap, 0, main - left - gap, count <= 2 ? h : top);
    put(2, 0, top + gap, count == 3 ? main : left, h - top - gap);
    put(3, left + gap, top + gap, main - left - gap, h - top - gap);
    put(4, main + gap, 0, side, h);
    handles[0]->setVisible(count >= 2);
    handles[0]->setGeometry(left, 0, gap, count == 3 ? top : h);
    handles[1]->setVisible(count >= 3);
    handles[1]->setGeometry(0, top, main, gap);
    if (shown.contains("gantt"))
    {
        const std::function<void()> refresh{refreshTimeline};
        refresh();
    }
}

void WorkspaceDock::refresh(bool use)
{
    const auto panels{readWorkspace()["panels"].toArray()};
    if (panels != arranged || use != arrangedUse)
    {
        arranged = panels;
        arrangedUse = use;
        // Use mode keeps the panels that show a result, without the controls that rearrange them.
        shown = {};
        for (const QJsonValue& panel : panels)
            if (!use || panel == "viewer" || panel == "results")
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
            for (const QString& name : QStringList{"graph", "viewer", "gantt", "inspector", "results"})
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
