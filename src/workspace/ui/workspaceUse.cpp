#include "workspaceUse.h"
#include "../workspaceState.h"
#include "workspaceUi.h"
#include "widgetHelpers.h"
#include <smartflow/workflowWorkspaceWidget.h>
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/validation.h>
#include <smartflow/project.h>
#include <QComboBox>
#include <QFrame>
#include <QLabel>
#include <QScrollArea>
#include <QSignalBlocker>

namespace smartflow
{
using widget_helpers::button;
using widget_helpers::column;
using widget_helpers::emphasize;

WorkspaceUse::WorkspaceUse(WorkspaceState& workspaceState, WorkspaceUi& workspaceUi)
    : workspaceState(workspaceState), workspaceUi(workspaceUi)
{
}

void WorkspaceUse::buildUse(QHBoxLayout* middle)
{
    auto frame{new QFrame};
    workspaceUi.widgets.usePanel = frame;
    workspaceUi.widgets.usePanel->setObjectName("usePanel");
    workspaceUi.widgets.usePanel->setAccessibleName("Use");
    workspaceUi.widgets.usePanel->setMinimumWidth(300);
    frame->setFrameShape(QFrame::StyledPanel);
    workspaceUi.widgets.usePanel->hide();
    QVBoxLayout* outer{column(workspaceUi.widgets.usePanel)};
    auto top{new QWidget};
    top->setObjectName("panelHeader");
    auto heading{new QHBoxLayout(top)};
    heading->setContentsMargins(10, 7, 6, 7);
    auto title{new QLabel("Use")};
    emphasize(*title);
    heading->addWidget(title, 1);
    outer->addWidget(top);
    workspaceUi.widgets.useEmpty =
        new QLabel("Use mode shows a component of this graph. Create or insert one in Build mode.");
    workspaceUi.widgets.useEmpty->setObjectName("useEmpty");
    workspaceUi.widgets.useEmpty->setWordWrap(true);
    workspaceUi.widgets.useEmpty->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    workspaceUi.widgets.useEmpty->setMargin(14);
    outer->addWidget(workspaceUi.widgets.useEmpty, 1);
    // Everything of the tool is one page that scrolls when a component has many controls.
    auto scroll{new QScrollArea};
    scroll->setObjectName("useScroll");
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    workspaceUi.widgets.useBody = scroll;
    outer->addWidget(scroll, 1);
    auto page{new QWidget};
    auto layout{new QVBoxLayout(page)};
    layout->setContentsMargins(14, 12, 14, 12);
    layout->setSpacing(6);
    layout->setAlignment(Qt::AlignTop);
    layout->addWidget(new QLabel("Tool"));
    workspaceUi.widgets.useTool = new QComboBox;
    workspaceUi.widgets.useTool->setObjectName("useTool");
    workspaceUi.widgets.useTool->setAccessibleName("Tool");
    workspaceUi.widgets.useTool->setToolTip("The component of this graph to use.");
    layout->addWidget(workspaceUi.widgets.useTool);
    workspaceUi.widgets.useControls = new QWidget;
    workspaceUi.widgets.useControls->setObjectName("useControls");
    column(workspaceUi.widgets.useControls);
    layout->addWidget(workspaceUi.widgets.useControls);
    layout->addWidget(new QLabel("Output"));
    workspaceUi.widgets.useOutput = new QComboBox;
    workspaceUi.widgets.useOutput->setObjectName("useOutput");
    workspaceUi.widgets.useOutput->setAccessibleName("Output");
    workspaceUi.widgets.useOutput->setToolTip("The output of the component to show.");
    layout->addWidget(workspaceUi.widgets.useOutput);
    layout->addSpacing(8);
    layout->addWidget(new QLabel("Result"));
    workspaceUi.widgets.useResult = new QLabel;
    workspaceUi.widgets.useResult->setObjectName("useResult");
    workspaceUi.widgets.useResult->setAccessibleName("Result");
    workspaceUi.widgets.useResult->setTextFormat(Qt::PlainText);
    workspaceUi.widgets.useResult->setWordWrap(true);
    workspaceUi.widgets.useResult->setTextInteractionFlags(Qt::TextSelectableByMouse);
    workspaceUi.widgets.useResult->setContentsMargins(0, 6, 0, 6);
    layout->addWidget(workspaceUi.widgets.useResult);
    workspaceUi.widgets.useProgress = new QLabel;
    workspaceUi.widgets.useProgress->setObjectName("useProgress");
    workspaceUi.widgets.useProgress->setAccessibleName("Run progress");
    workspaceUi.widgets.useProgress->setTextFormat(Qt::PlainText);
    layout->addWidget(workspaceUi.widgets.useProgress);
    workspaceUi.widgets.useIssue = new QLabel;
    workspaceUi.widgets.useIssue->setObjectName("useIssue");
    workspaceUi.widgets.useIssue->setTextFormat(Qt::PlainText);
    workspaceUi.widgets.useIssue->setWordWrap(true);
    emphasize(*workspaceUi.widgets.useIssue);
    workspaceUi.widgets.useIssue->hide();
    layout->addWidget(workspaceUi.widgets.useIssue);
    layout->addSpacing(8);
    auto history{new QHBoxLayout};
    history->setSpacing(6);
    layout->addLayout(history);
    workspaceUi.widgets.useUndo = button(history, "Undo", [this] { workspaceUi.editor.undo(); });
    workspaceUi.widgets.useUndo->setObjectName("useUndo");
    workspaceUi.widgets.useRedo = button(history, "Redo", [this] { workspaceUi.editor.redo(); });
    workspaceUi.widgets.useRedo->setObjectName("useRedo");
    history->addStretch();
    scroll->setWidget(page);
    middle->insertWidget(0, workspaceUi.widgets.usePanel, 1);
    emphasize(*workspaceUi.widgets.useResult);
    QObject::connect(workspaceUi.widgets.useTool, &QComboBox::currentIndexChanged, &workspaceUi.editor,
                     [this](int index)
                     {
                         if (index >= 0)
                             workspaceState.editing.setUse("tool",
                                                           workspaceUi.widgets.useTool->itemData(index).toString());
                     });
    QObject::connect(workspaceUi.widgets.useOutput, &QComboBox::currentIndexChanged, &workspaceUi.editor,
                     [this](int index)
                     {
                         if (index >= 0)
                             workspaceState.editing.setUse("output",
                                                           workspaceUi.widgets.useOutput->itemData(index).toString());
                     });
}

void WorkspaceUse::discardDrafts()
{
    silence();
    useShown = {};
}

void WorkspaceUse::silence()
{
    if (useLive)
        *useLive = false;
}

// Fills a combo with labelled IDs when they changed and selects the wanted one, or the first.
static void choose(QComboBox* box, const QStringList& labels, const QStringList& ids, const QString& wanted)
{
    QSignalBlocker quiet{box};
    QStringList listed;
    QStringList held;
    for (int i{0}; i < box->count(); ++i)
    {
        listed << box->itemText(i);
        held << box->itemData(i).toString();
    }
    if (listed != labels || held != ids)
    {
        box->clear();
        for (int i{0}; i < ids.size(); ++i)
            box->addItem(labels[i], ids[i]);
    }
    box->setCurrentIndex(ids.isEmpty() ? -1 : qMax(0, int(ids.indexOf(wanted))));
}

void WorkspaceUse::refreshUse(const QString& issue)
{
    const bool on{workspaceState.useMode()};
    {
        QSignalBlocker quiet{workspaceUi.widgets.modeSelector};
        workspaceUi.widgets.modeSelector->setCurrentIndex(on ? 1 : 0);
    }
    workspaceUi.widgets.usePanel->setVisible(on);
    if (!on)
        return;
    const Object graph{workspaceState.graph()};
    const Object saved{viewValue(workspaceState.projectState.project(), "use").toObject()};
    QList<Object> tools;
    QStringList labels;
    QStringList ids;
    for (const QJsonValue& value : graph["nodes"].toArray())
    {
        const auto node{value.toObject()};
        if (!isInstance(node))
            continue;
        auto title{contractOf(workspaceState.registry, node).value("title").toString()};
        if (title.isEmpty())
            title = node["component"].toObject().value("title").toString("Component");
        tools << node;
        ids << node["id"].toString();
        labels << title + " (" + ids.last() + ")";
    }
    choose(workspaceUi.widgets.useTool, labels, ids, saved.value("tool").toString());
    workspaceUi.widgets.useEmpty->setVisible(tools.isEmpty());
    workspaceUi.widgets.useBody->setVisible(!tools.isEmpty());
    const Object node{tools.value(workspaceUi.widgets.useTool->currentIndex())};
    const QString tool{node["id"].toString()};
    const Object algorithm{algorithmOf(workspaceState.registry, node)};
    const Object params{node["params"].toObject()};
    const Object built{{"tool", tool}, {"parameters", algorithm["parameters"]}};
    if (built != useShown)
    {
        useShown = built;
        // The controls of another tool. What was typed into the old ones belonged to that tool.
        if (useLive)
            *useLive = false;
        std::shared_ptr<bool> live{useLive = std::make_shared<bool>(true)};
        useFields.clear();
        QWidget* old{workspaceUi.widgets.useControls->findChild<QWidget*>("useFields", Qt::FindDirectChildrenOnly)};
        if (old)
        {
            old->setObjectName({});
            old->hide();
            old->deleteLater();
        }
        auto body{new QWidget};
        body->setObjectName("useFields");
        QVBoxLayout* fields{column(body)};
        fields->setSpacing(6);
        fields->setContentsMargins(0, 6, 0, 8);
        workspaceUi.widgets.useControls->layout()->addWidget(body);
        if (!tool.isEmpty())
            useFields =
                workspaceUi.inspection.buildFields(fields, algorithm, params, "use-", live,
                                                   [=](QString name, QJsonValue value, bool)
                                                   {
                                                       Object current{findNode(workspaceState.graph(), tool)};
                                                       if (!isInstance(current))
                                                           return;
                                                       auto settings{current.value("params").toObject()};
                                                       settings[name] = value;
                                                       current["params"] = settings;
                                                       workspaceState.editing.updateNode(current);
                                                   });
        if (!tool.isEmpty() && useFields.isEmpty())
            fields->addWidget(new QLabel("This component has no controls."));
        // Tab moves down the panel, although the controls were made after what follows them.
        QWidget* before{workspaceUi.widgets.useTool};
        for (const WorkspaceInspection::Field& field : useFields)
        {
            QWidget::setTabOrder(before, field.editor);
            before = field.editor;
        }
        for (QWidget* after :
             QList<QWidget*>{workspaceUi.widgets.useOutput, workspaceUi.widgets.useUndo, workspaceUi.widgets.useRedo})
        {
            QWidget::setTabOrder(before, after);
            before = after;
        }
    }
    else
        for (const WorkspaceInspection::Field& field : useFields)
            field.show(params.value(field.name));
    QStringList ports;
    QStringList portLabels;
    const Object schemas{outputsOf(contractOf(workspaceState.registry, node))};
    for (const QJsonValue& value : node["component"].toObject().value("outputs").toArray())
    {
        auto id{value.toObject().value("id").toString()};
        if (!schemas.contains(id))
            continue;
        ports << id;
        portLabels << (schemas[id].isString() ? id + " (" + schemas[id].toString() + ")" : id);
    }
    choose(workspaceUi.widgets.useOutput, portLabels, ports, saved.value("output").toString());
    workspaceUi.widgets.useIssue->setText(issue.isEmpty() ? QString() : "This graph cannot run yet.\n" + issue);
    workspaceUi.widgets.useIssue->setVisible(!issue.isEmpty());
}
} // namespace smartflow
