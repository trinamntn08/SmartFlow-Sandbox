#include "workspaceUse.h"
#include "../workspaceState.h"
#include "widgetHelpers.h"
#include <smartflow/workflowComponent.h>
#include <smartflow/graph.h>
#include <smartflow/workflowProject.h>
#include <QComboBox>
#include <QFrame>
#include <QLabel>
#include <QScrollArea>
#include <QSignalBlocker>

namespace smartflow
{
using widget_helpers::button;
using widget_helpers::column;

WorkspaceUse::WorkspaceUse(WorkspaceState& workspaceState) : workspaceState(workspaceState) {}

void WorkspaceUse::buildUse(QHBoxLayout* middle)
{
    auto frame{new QFrame};
    workspaceState.widgets.usePanel = frame;
    workspaceState.widgets.usePanel->setObjectName("usePanel");
    workspaceState.widgets.usePanel->setAccessibleName("Use");
    workspaceState.widgets.usePanel->setMinimumWidth(300);
    workspaceState.widgets.usePanel->hide();
    auto outer{column(workspaceState.widgets.usePanel, 1)};
    auto top{new QWidget};
    top->setObjectName("panelHeader");
    auto heading{new QHBoxLayout(top)};
    heading->setContentsMargins(10, 7, 6, 7);
    heading->addWidget(new QLabel("Use"), 1);
    outer->addWidget(top);
    workspaceState.widgets.useEmpty =
        new QLabel("Use mode shows a component of this graph. Create or insert one in Build mode.");
    workspaceState.widgets.useEmpty->setObjectName("useEmpty");
    workspaceState.widgets.useEmpty->setWordWrap(true);
    workspaceState.widgets.useEmpty->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    workspaceState.widgets.useEmpty->setMargin(14);
    outer->addWidget(workspaceState.widgets.useEmpty, 1);
    // Everything of the tool is one page that scrolls when a component has many controls.
    auto scroll{new QScrollArea};
    scroll->setObjectName("useScroll");
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    workspaceState.widgets.useBody = scroll;
    outer->addWidget(scroll, 1);
    auto page{new QWidget};
    auto layout{new QVBoxLayout(page)};
    layout->setContentsMargins(14, 12, 14, 12);
    layout->setSpacing(6);
    layout->setAlignment(Qt::AlignTop);
    layout->addWidget(new QLabel("Tool"));
    workspaceState.widgets.useTool = new QComboBox;
    workspaceState.widgets.useTool->setObjectName("useTool");
    workspaceState.widgets.useTool->setAccessibleName("Tool");
    workspaceState.widgets.useTool->setToolTip("The component of this graph to use.");
    layout->addWidget(workspaceState.widgets.useTool);
    workspaceState.widgets.useControls = new QWidget;
    workspaceState.widgets.useControls->setObjectName("useControls");
    column(workspaceState.widgets.useControls);
    layout->addWidget(workspaceState.widgets.useControls);
    layout->addWidget(new QLabel("Output"));
    workspaceState.widgets.useOutput = new QComboBox;
    workspaceState.widgets.useOutput->setObjectName("useOutput");
    workspaceState.widgets.useOutput->setAccessibleName("Output");
    workspaceState.widgets.useOutput->setToolTip("The output of the component to show.");
    layout->addWidget(workspaceState.widgets.useOutput);
    layout->addSpacing(8);
    layout->addWidget(new QLabel("Result"));
    workspaceState.widgets.useResult = new QLabel;
    workspaceState.widgets.useResult->setObjectName("useResult");
    workspaceState.widgets.useResult->setAccessibleName("Result");
    workspaceState.widgets.useResult->setTextFormat(Qt::PlainText);
    workspaceState.widgets.useResult->setWordWrap(true);
    workspaceState.widgets.useResult->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(workspaceState.widgets.useResult);
    workspaceState.widgets.useProgress = new QLabel;
    workspaceState.widgets.useProgress->setObjectName("useProgress");
    workspaceState.widgets.useProgress->setAccessibleName("Run progress");
    workspaceState.widgets.useProgress->setTextFormat(Qt::PlainText);
    layout->addWidget(workspaceState.widgets.useProgress);
    workspaceState.widgets.useIssue = new QLabel;
    workspaceState.widgets.useIssue->setObjectName("useIssue");
    workspaceState.widgets.useIssue->setTextFormat(Qt::PlainText);
    workspaceState.widgets.useIssue->setWordWrap(true);
    workspaceState.widgets.useIssue->hide();
    layout->addWidget(workspaceState.widgets.useIssue);
    layout->addSpacing(8);
    auto history{new QHBoxLayout};
    history->setSpacing(6);
    layout->addLayout(history);
    workspaceState.widgets.useUndo = button(history, "Undo", [this] { workspaceState.ui->undo(); });
    workspaceState.widgets.useUndo->setObjectName("useUndo");
    workspaceState.widgets.useRedo = button(history, "Redo", [this] { workspaceState.ui->redo(); });
    workspaceState.widgets.useRedo->setObjectName("useRedo");
    history->addStretch();
    scroll->setWidget(page);
    middle->insertWidget(0, workspaceState.widgets.usePanel, 1);
    QObject::connect(workspaceState.widgets.useTool, &QComboBox::currentIndexChanged, workspaceState.ui,
                     [this](int index)
                     {
                         if (index >= 0)
                             workspaceState.editing.setUse("tool",
                                                           workspaceState.widgets.useTool->itemData(index).toString());
                     });
    QObject::connect(workspaceState.widgets.useOutput, &QComboBox::currentIndexChanged, workspaceState.ui,
                     [this](int index)
                     {
                         if (index >= 0)
                             workspaceState.editing.setUse(
                                 "output", workspaceState.widgets.useOutput->itemData(index).toString());
                     });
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

void WorkspaceUse::refreshUse(const QStringList& issues)
{
    const bool on{workspaceState.ui->useMode()};
    {
        QSignalBlocker quiet{workspaceState.widgets.modeSelector};
        workspaceState.widgets.modeSelector->setCurrentIndex(on ? 1 : 0);
    }
    workspaceState.widgets.usePanel->setVisible(on);
    workspaceState.widgets.useUndo->setEnabled(!workspaceState.projectState.activeHistory.undoEntries.isEmpty());
    workspaceState.widgets.useRedo->setEnabled(!workspaceState.projectState.activeHistory.redoEntries.isEmpty());
    if (!on)
        return;
    const Object graph{workspaceState.ui->graph()};
    const Object saved{viewValue(workspaceState.projectState.project, "use").toObject()};
    QList<Object> tools;
    QStringList labels;
    QStringList ids;
    for (auto value : graph["nodes"].toArray())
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
    choose(workspaceState.widgets.useTool, labels, ids, saved.value("tool").toString());
    workspaceState.widgets.useEmpty->setVisible(tools.isEmpty());
    workspaceState.widgets.useBody->setVisible(!tools.isEmpty());
    const Object node{tools.value(workspaceState.widgets.useTool->currentIndex())};
    const QString tool{node["id"].toString()};
    const Object algorithm{algorithmOf(workspaceState.registry, node)};
    const Object params{node["params"].toObject()};
    const Object built{{"tool", tool}, {"parameters", algorithm["parameters"]}};
    if (built != workspaceState.widgets.useShown)
    {
        workspaceState.widgets.useShown = built;
        // The controls of another tool. What was typed into the old ones belonged to that tool.
        if (workspaceState.widgets.useLive)
            *workspaceState.widgets.useLive = false;
        auto live{workspaceState.widgets.useLive = std::make_shared<bool>(true)};
        workspaceState.widgets.useFields.clear();
        if (auto old{workspaceState.widgets.useControls->findChild<QWidget*>("useFields", Qt::FindDirectChildrenOnly)})
        {
            old->setObjectName({});
            old->hide();
            old->deleteLater();
        }
        auto body{new QWidget};
        body->setObjectName("useFields");
        auto fields{column(body)};
        fields->setSpacing(6);
        fields->setContentsMargins(0, 6, 0, 8);
        workspaceState.widgets.useControls->layout()->addWidget(body);
        if (!tool.isEmpty())
            workspaceState.widgets.useFields =
                workspaceState.inspection.buildFields(fields, algorithm, params, "use-", live,
                                                      [=](QString name, QJsonValue value)
                                                      {
                                                          auto current{findNode(workspaceState.ui->graph(), tool)};
                                                          if (!isInstance(current))
                                                              return;
                                                          auto settings{current.value("params").toObject()};
                                                          settings[name] = value;
                                                          current["params"] = settings;
                                                          workspaceState.editing.updateNode(current);
                                                      });
        if (!tool.isEmpty() && workspaceState.widgets.useFields.isEmpty())
            fields->addWidget(new QLabel("This component has no controls."));
        // Tab moves down the panel, although the controls were made after what follows them.
        QWidget* before{workspaceState.widgets.useTool};
        for (const auto& field : workspaceState.widgets.useFields)
        {
            QWidget::setTabOrder(before, field.editor);
            before = field.editor;
        }
        for (QWidget* after : QList<QWidget*>{workspaceState.widgets.useOutput, workspaceState.widgets.useUndo,
                                              workspaceState.widgets.useRedo})
        {
            QWidget::setTabOrder(before, after);
            before = after;
        }
    }
    else
        for (const auto& field : workspaceState.widgets.useFields)
            field.show(params.value(field.name));
    QStringList ports;
    QStringList portLabels;
    const Object schemas{outputsOf(contractOf(workspaceState.registry, node))};
    for (auto value : node["component"].toObject().value("outputs").toArray())
    {
        auto id{value.toObject().value("id").toString()};
        if (!schemas.contains(id))
            continue;
        ports << id;
        portLabels << (schemas[id].isString() ? id + " (" + schemas[id].toString() + ")" : id);
    }
    choose(workspaceState.widgets.useOutput, portLabels, ports, saved.value("output").toString());
    workspaceState.widgets.useIssue->setText(issues.isEmpty() ? QString()
                                                              : "This graph cannot run yet.\n" + issues.join("\n"));
    workspaceState.widgets.useIssue->setVisible(!issues.isEmpty());
}
} // namespace smartflow
