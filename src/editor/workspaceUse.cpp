#include "workspaceUse.h"
#include "workspaceWidgets.h"
#include <smartflow/component.h>
#include <smartflow/graph.h>
#include <smartflow/project.h>
#include <QComboBox>
#include <QFrame>
#include <QLabel>
#include <QScrollArea>
#include <QSignalBlocker>

namespace smartflow
{
using workspace_widgets::button;
using workspace_widgets::column;

void Editor::State::buildUse(QHBoxLayout* middle)
{
    auto frame{new QFrame};
    usePanel = frame;
    usePanel->setObjectName("usePanel");
    usePanel->setAccessibleName("Use");
    usePanel->setMinimumWidth(300);
    usePanel->hide();
    auto outer{column(usePanel, 1)};
    auto top{new QWidget};
    top->setObjectName("panelHeader");
    auto heading{new QHBoxLayout(top)};
    heading->setContentsMargins(10, 7, 6, 7);
    heading->addWidget(new QLabel("Use"), 1);
    outer->addWidget(top);
    useEmpty = new QLabel("Use mode shows a component of this graph. Create or insert one in Build mode.");
    useEmpty->setObjectName("useEmpty");
    useEmpty->setWordWrap(true);
    useEmpty->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    useEmpty->setMargin(14);
    outer->addWidget(useEmpty, 1);
    // Everything of the tool is one page that scrolls when a component has many controls.
    auto scroll{new QScrollArea};
    scroll->setObjectName("useScroll");
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    useBody = scroll;
    outer->addWidget(scroll, 1);
    auto page{new QWidget};
    auto layout{new QVBoxLayout(page)};
    layout->setContentsMargins(14, 12, 14, 12);
    layout->setSpacing(6);
    layout->setAlignment(Qt::AlignTop);
    layout->addWidget(new QLabel("Tool"));
    useTool = new QComboBox;
    useTool->setObjectName("useTool");
    useTool->setAccessibleName("Tool");
    useTool->setToolTip("The component of this graph to use.");
    layout->addWidget(useTool);
    useControls = new QWidget;
    useControls->setObjectName("useControls");
    column(useControls);
    layout->addWidget(useControls);
    layout->addWidget(new QLabel("Output"));
    useOutput = new QComboBox;
    useOutput->setObjectName("useOutput");
    useOutput->setAccessibleName("Output");
    useOutput->setToolTip("The output of the component to show.");
    layout->addWidget(useOutput);
    layout->addSpacing(8);
    layout->addWidget(new QLabel("Result"));
    useResult = new QLabel;
    useResult->setObjectName("useResult");
    useResult->setAccessibleName("Result");
    useResult->setTextFormat(Qt::PlainText);
    useResult->setWordWrap(true);
    useResult->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(useResult);
    useProgress = new QLabel;
    useProgress->setObjectName("useProgress");
    useProgress->setAccessibleName("Run progress");
    useProgress->setTextFormat(Qt::PlainText);
    layout->addWidget(useProgress);
    useIssue = new QLabel;
    useIssue->setObjectName("useIssue");
    useIssue->setTextFormat(Qt::PlainText);
    useIssue->setWordWrap(true);
    useIssue->hide();
    layout->addWidget(useIssue);
    layout->addSpacing(8);
    auto history{new QHBoxLayout};
    history->setSpacing(6);
    layout->addLayout(history);
    useUndo = button(history, "Undo", [this] { ui->undo(); });
    useUndo->setObjectName("useUndo");
    useRedo = button(history, "Redo", [this] { ui->redo(); });
    useRedo->setObjectName("useRedo");
    history->addStretch();
    scroll->setWidget(page);
    middle->insertWidget(0, usePanel, 1);
    QObject::connect(useTool, &QComboBox::currentIndexChanged, ui,
                     [this](int index)
                     {
                         if (index >= 0)
                             setUse("tool", useTool->itemData(index).toString());
                     });
    QObject::connect(useOutput, &QComboBox::currentIndexChanged, ui,
                     [this](int index)
                     {
                         if (index >= 0)
                             setUse("output", useOutput->itemData(index).toString());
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

void Editor::State::refreshUse(const QStringList& issues)
{
    const bool on{ui->useMode()};
    {
        QSignalBlocker quiet{modeSelector};
        modeSelector->setCurrentIndex(on ? 1 : 0);
    }
    usePanel->setVisible(on);
    useUndo->setEnabled(!past.isEmpty());
    useRedo->setEnabled(!future.isEmpty());
    if (!on)
        return;
    const Object graph{ui->graph()};
    const Object saved{viewValue(project, "use").toObject()};
    QList<Object> tools;
    QStringList labels;
    QStringList ids;
    for (auto value : graph["nodes"].toArray())
    {
        const auto node{value.toObject()};
        if (!isInstance(node))
            continue;
        auto title{contractOf(options.registry, node).value("title").toString()};
        if (title.isEmpty())
            title = node["component"].toObject().value("title").toString("Component");
        tools << node;
        ids << node["id"].toString();
        labels << title + " (" + ids.last() + ")";
    }
    choose(useTool, labels, ids, saved.value("tool").toString());
    useEmpty->setVisible(tools.isEmpty());
    useBody->setVisible(!tools.isEmpty());
    const Object node{tools.value(useTool->currentIndex())};
    const QString tool{node["id"].toString()};
    const Object algorithm{algorithmOf(options.registry, node)};
    const Object params{node["params"].toObject()};
    const Object built{{"tool", tool}, {"parameters", algorithm["parameters"]}};
    if (built != useShown)
    {
        useShown = built;
        // The controls of another tool. What was typed into the old ones belonged to that tool.
        if (useLive)
            *useLive = false;
        auto live{useLive = std::make_shared<bool>(true)};
        useFields.clear();
        if (auto old{useControls->findChild<QWidget*>("useFields", Qt::FindDirectChildrenOnly)})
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
        useControls->layout()->addWidget(body);
        if (!tool.isEmpty())
            useFields = buildFields(fields, algorithm, params, "use-", live,
                                    [=](QString name, QJsonValue value)
                                    {
                                        auto current{findNode(ui->graph(), tool)};
                                        if (!isInstance(current))
                                            return;
                                        auto settings{current.value("params").toObject()};
                                        settings[name] = value;
                                        current["params"] = settings;
                                        updateNode(current);
                                    });
        if (!tool.isEmpty() && useFields.isEmpty())
            fields->addWidget(new QLabel("This component has no controls."));
        // Tab moves down the panel, although the controls were made after what follows them.
        QWidget* before{useTool};
        for (const auto& field : useFields)
        {
            QWidget::setTabOrder(before, field.editor);
            before = field.editor;
        }
        for (QWidget* after : QList<QWidget*>{useOutput, useUndo, useRedo})
        {
            QWidget::setTabOrder(before, after);
            before = after;
        }
    }
    else
        for (const auto& field : useFields)
            field.show(params.value(field.name));
    QStringList ports;
    QStringList portLabels;
    const Object schemas{outputsOf(contractOf(options.registry, node))};
    for (auto value : node["component"].toObject().value("outputs").toArray())
    {
        auto id{value.toObject().value("id").toString()};
        if (!schemas.contains(id))
            continue;
        ports << id;
        portLabels << (schemas[id].isString() ? id + " (" + schemas[id].toString() + ")" : id);
    }
    choose(useOutput, portLabels, ports, saved.value("output").toString());
    useIssue->setText(issues.isEmpty() ? QString() : "This graph cannot run yet.\n" + issues.join("\n"));
    useIssue->setVisible(!issues.isEmpty());
}
} // namespace smartflow
