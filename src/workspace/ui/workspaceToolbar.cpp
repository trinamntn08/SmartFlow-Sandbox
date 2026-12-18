#include "workspaceToolbar.h"
#include "../workspaceHelpers.h"
#include "../workspaceState.h"
#include "widgetHelpers.h"
#include "workspaceComponents.h"
#include <smartflow/graphData.h>
#include <smartflow/project.h>
#include <smartflow/workflowWorkspaceWidget.h>
#include <smartflow/workspaceData.h>
#include <QActionGroup>
#include <QApplication>
#include <QComboBox>
#include <QFileDialog>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPointer>
#include <QSignalBlocker>
#include <QStyleOptionButton>
#include <QStylePainter>
#include <utility>

namespace smartflow
{
using widget_helpers::button;
using widget_helpers::emphasize;

// The active graph stays readable without giving a long saved ID the whole toolbar.
class GraphMenuButton final : public QPushButton
{
    static constexpr int textPadding{36};

  public:
    QSize sizeHint() const override
    {
        QSize hint{QPushButton::sizeHint()};
        const int textWidth{fontMetrics().size(Qt::TextShowMnemonic, text()).width()};
        hint.setWidth(qBound(144, qMax(hint.width(), textWidth + textPadding), 280));
        return hint;
    }

    QSize minimumSizeHint() const override
    {
        return {144, 32};
    }

    void paintEvent(QPaintEvent*) override
    {
        QStyleOptionButton option;
        initStyleOption(&option);
        const int availableWidth{qMax(0, width() - textPadding)};
        option.text = fontMetrics().elidedText(text(), Qt::ElideMiddle, availableWidth, Qt::TextShowMnemonic);
        QStylePainter(this).drawControl(QStyle::CE_PushButton, option);
    }
};

WorkspaceToolbar::WorkspaceToolbar(WorkspaceState& workspaceState, WorkflowWorkspaceWidget& workspaceWidget,
                                   WorkspaceComponents& components)
    : workspaceState(workspaceState), workspaceWidget(workspaceWidget), components(components),
      runSettings(workspaceState.execution, workspaceWidget)
{
}

void WorkspaceToolbar::build(QVBoxLayout* root)
{
    auto headerWidget{new QWidget};
    headerWidget->setObjectName("workspaceWidgetHeader");
    auto header{new QHBoxLayout(headerWidget)};
    header->setContentsMargins(8, 4, 8, 4);
    header->setSpacing(4);
    root->addWidget(headerWidget);
    auto mark{new QLabel};
    QPixmap tile{32, 32};
    tile.fill(Qt::transparent);
    {
        QPainter p{&tile};
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#8be1e6"));
        p.drawRoundedRect(tile.rect(), 7, 7);
        p.setPen(QPen(QColor("#173943"), 2));
        p.drawLine(9, 11, 22, 18);
        p.drawLine(9, 22, 22, 18);
        p.setBrush(QColor("#173943"));
        for (const QPoint& pt : {QPoint(9, 11), QPoint(9, 22), QPoint(22, 18)})
            p.drawEllipse(pt, 2, 2);
    }
    mark->setPixmap(QApplication::windowIcon().isNull()
                        ? tile.scaled(24, 24, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                        : QApplication::windowIcon().pixmap(24, 24));
    header->addWidget(mark);
    auto brand{new QLabel("SmartFlow")};
    brand->setObjectName("brand");
    header->addWidget(brand);
    emphasize(*brand);
    header->addSpacing(8);
    modeSelector = new QComboBox;
    modeSelector->setObjectName("modeSelector");
    modeSelector->setAccessibleName("Mode");
    modeSelector->setToolTip("Build edits the graph. Use shows one component of it as a tool.");
    modeSelector->addItems({"Build", "Use"});
    connectModeSelector();
    auto file{new QPushButton("&File")};
    file->setObjectName("fileButton");
    file->setAccessibleName("File");
    buildFileMenu(*file);
    header->addWidget(file);
    graphButton = new GraphMenuButton;
    graphButton->setObjectName("graphButton");
    graphButton->setAccessibleName("Graph");
    graphButton->setMinimumWidth(144);
    graphButton->setMaximumWidth(280);
    auto graphMenu{new QMenu(graphButton)};
    graphMenu->setObjectName("graphMenu");
    graphButton->setMenu(graphMenu);
    header->addWidget(graphButton);
    graphChoices = graphMenu->addMenu("Switch graph");
    graphChoices->setObjectName("graphChoices");
    graphGroup = new QActionGroup(graphChoices);
    graphMenu->addSeparator();
    newGraphAction = graphMenu->addAction("New graph…", &workspaceWidget, [this] { newGraph(); });
    removeGraphAction = graphMenu->addAction(
        "Remove graph", &workspaceWidget,
        [this]
        {
            const QPointer<WorkflowWorkspaceWidget> owner{&workspaceWidget};
            QString id{activeGraph(workspaceState.projectState.project())};
            const QString message{QString("Remove the graph %1 from this project? This cannot be undone.").arg(id)};
            if (widget_helpers::confirmRemoval(owner, "Remove graph", message) && owner)
                workspaceState.editing.removeGraph(id);
        });
    graphMenu->addSeparator();
    flows = graphMenu->addMenu("Workflows");
    flows->setObjectName("workflowMenu");
    workflowSeparator = flows->addSeparator();
    flows->addAction("Import graph JSON…", &workspaceWidget, [this] { openFile(false); });
    flows->addAction("Export graph JSON…", &workspaceWidget, [this] { exportFile(false); });
    components.build(*graphMenu);
    header->addSpacing(8);
    header->addWidget(modeSelector);
    header->addStretch(1);
    status = new QLabel;
    status->setObjectName("status");
    status->setMaximumWidth(200);
    status->setMinimumWidth(0);
    status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    header->addWidget(status, 1);
    header->addSpacing(8);
    runButton = button(header, "Run pipeline",
                       [this]
                       {
                           if (workspaceState.execution.isRunning())
                               workspaceWidget.cancel();
                           else
                               workspaceWidget.start();
                       });
    runButton->setObjectName("run");
    runButton->setAccessibleName("Run pipeline");
    runButton->setMinimumWidth(108);
    emphasize(*runButton);
    runSettings.build(header);
    for (QWidget* control : QList<QWidget*>{file, graphButton, modeSelector, runButton})
        control->setMinimumHeight(32);
}

void WorkspaceToolbar::buildFileMenu(QPushButton& fileButton)
{
    auto menu{new QMenu(&fileButton)};
    fileButton.setMenu(menu);
    menu->addAction("Open…", &workspaceWidget, [this] { openFile(true); });
    menu->addAction("Save project…", &workspaceWidget, [this] { saveProject(); });
    menu->addAction("Export workspace JSON…", &workspaceWidget, [this] { exportFile(true); });
    QAction* diagnostics{menu->addAction("Export diagnostics…", &workspaceWidget,
                                         [this]
                                         {
                                             const QPointer<WorkflowWorkspaceWidget> owner{&workspaceWidget};
                                             QString path{QFileDialog::getSaveFileName(owner, "Export run diagnostics",
                                                                                       "run.json", "JSON (*.json)")};
                                             if (owner && !path.isEmpty())
                                                 try
                                                 {
                                                     writeFile(path, workspaceState.execution.report());
                                                 }
                                                 catch (const std::exception& e)
                                                 {
                                                     workspaceState.showIssue(e.what());
                                                 }
                                         })};
    connectFileMenu(menu, diagnostics);
}

void WorkspaceToolbar::connectFileMenu(QMenu* menu, QAction* diagnostics)
{
    QObject::connect(menu, &QMenu::aboutToShow, &workspaceWidget,
                     [this, diagnostics] {
                         diagnostics->setEnabled(!workspaceState.execution.isRunning() &&
                                                 !workspaceState.execution.report().isEmpty());
                     });
}

void WorkspaceToolbar::connectModeSelector()
{
    // A choice made through the API or an assistive tool counts like one made by hand.
    QObject::connect(modeSelector, &QComboBox::currentIndexChanged, &workspaceWidget,
                     [this](int index) { workspaceWidget.setUseMode(index == 1); });
}

void WorkspaceToolbar::refreshMode(bool use)
{
    const QSignalBlocker quiet{modeSelector};
    modeSelector->setCurrentIndex(use ? 1 : 0);
}

void WorkspaceToolbar::syncScheduling()
{
    runSettings.sync();
}

void WorkspaceToolbar::silence()
{
    runSettings.silence();
    if (modeSelector)
        modeSelector->blockSignals(true);
}

void WorkspaceToolbar::connectWorkflowAction(QAction* item, const Object& graph)
{
    QObject::connect(item, &QAction::triggered, &workspaceWidget,
                     [this, item, graph]
                     {
                         {
                             const QSignalBlocker quiet{item};
                             item->setChecked(graph == workspaceState.activeGraph());
                         }
                         workspaceState.editing.loadWorkflow(graph);
                     });
}

void WorkspaceToolbar::refreshGraphMenu()
{
    const QString activeId{activeGraph(workspaceState.projectState.project())};
    const QStringList ids{graphIds(workspaceState.projectState.project())};
    removeGraphAction->setEnabled(ids.size() > 1);
    QStringList listed;
    for (QAction* action : graphChoices->actions())
        listed << action->data().toString();
    // Keep an activated action alive until QMenu finishes closing its menu chain.
    if (listed != ids)
    {
        const QList<QAction*> old{graphChoices->actions()};
        for (QAction* action : old)
        {
            graphChoices->removeAction(action);
            graphGroup->removeAction(action);
            action->deleteLater();
        }
        for (const QString& id : ids)
        {
            QAction* action{
                graphChoices->addAction(id, &workspaceWidget, [this, id] { workspaceState.editing.activate(id); })};
            action->setData(id);
            action->setCheckable(true);
            graphGroup->addAction(action);
        }
    }
    for (QAction* action : graphChoices->actions())
        action->setChecked(action->data().toString() == activeId);
    graphButton->setText("&Graph · " + activeId);
    graphButton->setAccessibleDescription("Active graph: " + activeId);
    graphButton->setToolTip("Active graph: " + activeId);
}

void WorkspaceToolbar::refreshMenus()
{
    refreshGraphMenu();
    const bool build{!workspaceState.useMode()};
    newGraphAction->setVisible(build);
    removeGraphAction->setVisible(build);
    flows->menuAction()->setVisible(build);
    components.setVisible(build);
    QMap<QString, Object> entries{workspaceState.presets};
    const QMap<QString, Object>& saved{workspaceState.workflowLibrary.entries()};
    for (auto i{saved.cbegin()}; i != saved.cend(); ++i)
        entries[i.key()] = i.value();
    if (entries != workflowsShown)
    {
        workflowsShown = entries;
        for (QAction* action : workflowActions)
        {
            flows->removeAction(action);
            action->deleteLater(); // a saved/imported workflow may be refreshing its own menu
        }
        workflowActions.clear();
        for (const QString& name : entries.keys())
        {
            const Object graph{entries[name]};
            auto item{new QAction(name, flows)};
            item->setData(name);
            item->setCheckable(true);
            connectWorkflowAction(item, graph);
            flows->insertAction(workflowSeparator, item);
            workflowActions << item;
        }
    }
    for (QAction* action : workflowActions)
        action->setChecked(entries.value(action->data().toString()) == workspaceState.activeGraph());
}

void WorkspaceToolbar::refreshRunButton(const QString& issue)
{
    runButton->setEnabled(!workspaceState.execution.isCancelling() &&
                          (workspaceState.execution.isRunning() || issue.isEmpty()));
    runButton->setText(workspaceState.execution.isCancelling() ? "Cancelling…"
                       : workspaceState.execution.isRunning()  ? "Cancel pipeline"
                                                               : "Run pipeline");
    runButton->setAccessibleName(runButton->text());
}

void WorkspaceToolbar::refreshStatus(const Object& snapshot)
{
    const auto phase{snapshot.value("phase").toString()};
    const int total{snapshot.value("total").toInt()};
    QString active{"Pipeline running…"};
    if (total > 0)
    {
        const int completed{snapshot.value("completed").toInt()};
        active += QString(" %1/%2 %3").arg(completed).arg(total).arg(total == 1 ? "step" : "steps");
    }
    status->setText(workspaceState.execution.isCancelling() ? "Cancelling…"
                    : workspaceState.execution.isRunning()  ? active
                    : phase.isEmpty()                       ? "Ready"
                                                            : QString("Pipeline %1.").arg(phase));
    status->setToolTip(status->text());
}

// Open accepts a project, workspace or graph. Import accepts a graph and names it in the workflow library.
void WorkspaceToolbar::openFile(bool any)
{
    const QPointer<WorkflowWorkspaceWidget> owner{&workspaceWidget};
    QString path{QFileDialog::getOpenFileName(owner, any ? "Open project, workspace or graph" : "Import graph", {},
                                              "JSON (*.json)")};
    if (owner)
        workspaceState.files.open(path, any);
}

void WorkspaceToolbar::exportFile(bool workspace)
{
    const QPointer<WorkflowWorkspaceWidget> owner{&workspaceWidget};
    WorkspaceFiles::Export choice{workspaceState.files.exportChoice(workspace)};
    if (choice.askName)
    {
        bool ok{false};
        choice.name =
            QInputDialog::getText(owner, "Export graph JSON", "Workflow name", QLineEdit::Normal, choice.name, &ok)
                .trimmed();
        if (!owner || !ok || choice.name.isEmpty())
            return;
    }
    QString path{QFileDialog::getSaveFileName(owner, workspace ? "Export workspace" : "Export graph",
                                              choice.name + (workspace ? ".workspace.json" : ".json"),
                                              "JSON (*.json)")};
    if (owner)
        workspaceState.files.save(path, choice);
}

void WorkspaceToolbar::saveProject()
{
    const QPointer<WorkflowWorkspaceWidget> owner{&workspaceWidget};
    QString path{QFileDialog::getSaveFileName(owner, "Save project",
                                              workspaceState.projectState.project()["id"].toString() + ".project.json",
                                              "JSON (*.json)")};
    if (owner)
        workspaceState.files.saveProject(path);
}

void WorkspaceToolbar::newGraph()
{
    const QPointer<WorkflowWorkspaceWidget> owner{&workspaceWidget};
    QStringList ids{graphIds(workspaceState.projectState.project())};
    bool ok{false};
    QString id{
        QInputDialog::getText(owner, "New graph", "Graph ID (letters, digits, '.', '_' and '-')", QLineEdit::Normal,
                              unusedId("graph", [&](const QString& candidate) { return ids.contains(candidate); }), &ok)
            .trimmed()};
    if (!owner || !ok)
        return;
    workspaceState.editing.addStarterGraph(std::move(id));
}
} // namespace smartflow
