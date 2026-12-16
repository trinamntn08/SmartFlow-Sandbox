#include "workspaceLayout.h"
#include "../workspaceState.h"
#include "workspaceUi.h"
#include "canvasWidget.h"
#include "widgetHelpers.h"
#include "../workspaceHelpers.h"
#include <smartflow/workflowWorkspaceWidget.h>
#include <smartflow/workspaceData.h>
#include <smartflow/graphData.h>
#include <smartflow/project.h>
#include <QActionGroup>
#include <QApplication>
#include <QComboBox>
#include <QFileDialog>
#include <QFrame>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPointer>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStyleOptionButton>
#include <QStylePainter>
#include <QToolButton>
#include <utility>

namespace smartflow
{
using widget_helpers::bar;
using widget_helpers::button;
using widget_helpers::column;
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

WorkspaceLayout::WorkspaceLayout(WorkspaceState& workspaceState, WorkspaceUi& workspaceUi)
    : workspaceState(workspaceState), workspaceUi(workspaceUi)
{
}

void WorkspaceLayout::build()
{
    workspaceUi.editor.setObjectName("SmartFlowEditor");
    workspaceUi.editor.setAutoFillBackground(true);
    // Build the shell and file actions before restoring the saved project and panels.
    QVBoxLayout* root{column(&workspaceUi.editor, 8)};
    root->setSpacing(8);
    buildHeader(root);
    workspaceUi.widgets.banner = new QLabel;
    workspaceUi.widgets.banner->setTextFormat(Qt::PlainText);
    workspaceUi.widgets.banner->setWordWrap(true);
    workspaceUi.widgets.banner->setObjectName("banner");
    workspaceUi.widgets.banner->setFrameShape(QFrame::StyledPanel);
    workspaceUi.widgets.banner->setBackgroundRole(QPalette::ToolTipBase);
    workspaceUi.widgets.banner->setForegroundRole(QPalette::ToolTipText);
    workspaceUi.widgets.banner->setAutoFillBackground(true);
    workspaceUi.widgets.banner->setMargin(8);
    root->addWidget(workspaceUi.widgets.banner);
    workspaceUi.widgets.banner->hide();
    workspaceUi.widgets.files->addAction("Open…", &workspaceUi.editor, [this] { openFile(true); });
    workspaceUi.widgets.files->addAction("Save project…", &workspaceUi.editor, [this] { saveProject(); });
    workspaceUi.widgets.files->addAction("Export workspace JSON (v1)…", &workspaceUi.editor,
                                         [this] { exportFile(true); });
    QAction* diagnostics{workspaceUi.widgets.files->addAction(
        "Export diagnostics…", &workspaceUi.editor,
        [this]
        {
            const QPointer<WorkflowWorkspaceWidget> owner{&workspaceUi.editor};
            QString path{
                QFileDialog::getSaveFileName(owner, "Export run diagnostics", "run.json", "JSON (*.json)")};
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
    QObject::connect(workspaceUi.widgets.files, &QMenu::aboutToShow, &workspaceUi.editor,
                     [=] {
                         diagnostics->setEnabled(!workspaceState.execution.isRunning() &&
                                                 !workspaceState.execution.report().isEmpty());
                     });
    const WorkspaceFiles::RestoreIssues issues{workspaceState.files.restoreFiles()};
    auto middle{new QHBoxLayout};
    middle->setContentsMargins(0, 0, 0, 0);
    middle->setSpacing(7);
    root->addLayout(middle, 1);
    workspaceUi.dock.build(middle);
    workspaceUi.use.buildUse(middle);
    buildGraph();
    workspaceUi.gantt.buildGantt();
    workspaceUi.attachPanels();
    auto shortcut{[this](QKeySequence key, bool back)
                  {
                      auto keyShortcut{new QShortcut(key, &workspaceUi.editor)};
                      keyShortcut->setContext(Qt::WidgetWithChildrenShortcut);
                      QObject::connect(keyShortcut, &QShortcut::activated, &workspaceUi.editor,
                                       [this, back] { workspaceUi.inspection.travelFromKeyboard(back); });
                  }};
    shortcut(QKeySequence::Undo, true);
    shortcut(QKeySequence::Redo, false);
    workspaceState.projectState.announcedUse = workspaceState.useMode(); // the initial mode is not a change
    workspaceState.recovery.enableWrites();
    workspaceUi.refresh(WorkspaceChange::Document);
    if (!issues.recovery.isEmpty())
        workspaceState.files.showRecoveryIssue(issues.recovery);
    if (!issues.library.isEmpty())
        workspaceState.showIssue(issues.library);
}

void WorkspaceLayout::buildHeader(QVBoxLayout* root)
{
    auto headerWidget{new QWidget};
    headerWidget->setObjectName("editorHeader");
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
    workspaceUi.widgets.modeSelector = new QComboBox;
    workspaceUi.widgets.modeSelector->setObjectName("modeSelector");
    workspaceUi.widgets.modeSelector->setAccessibleName("Mode");
    workspaceUi.widgets.modeSelector->setToolTip("Build edits the graph. Use shows one component of it as a tool.");
    workspaceUi.widgets.modeSelector->addItems({"Build", "Use"});
    // A choice made through the API or an assistive tool counts like one made by hand.
    QObject::connect(workspaceUi.widgets.modeSelector, &QComboBox::currentIndexChanged, &workspaceUi.editor,
                     [this](int index) { workspaceUi.editor.setUseMode(index == 1); });
    auto file{new QPushButton("&File")};
    file->setObjectName("fileButton");
    file->setAccessibleName("File");
    workspaceUi.widgets.files = new QMenu(file);
    file->setMenu(workspaceUi.widgets.files);
    header->addWidget(file);
    workspaceUi.widgets.graphButton = new GraphMenuButton;
    workspaceUi.widgets.graphButton->setObjectName("graphButton");
    workspaceUi.widgets.graphButton->setAccessibleName("Graph");
    workspaceUi.widgets.graphButton->setMinimumWidth(144);
    workspaceUi.widgets.graphButton->setMaximumWidth(280);
    workspaceUi.widgets.graphs = new QMenu(workspaceUi.widgets.graphButton);
    workspaceUi.widgets.graphs->setObjectName("graphMenu");
    workspaceUi.widgets.graphButton->setMenu(workspaceUi.widgets.graphs);
    header->addWidget(workspaceUi.widgets.graphButton);
    workspaceUi.widgets.graphChoices = workspaceUi.widgets.graphs->addMenu("Switch graph");
    workspaceUi.widgets.graphChoices->setObjectName("graphChoices");
    workspaceUi.widgets.graphGroup = new QActionGroup(workspaceUi.widgets.graphChoices);
    workspaceUi.widgets.graphs->addSeparator();
    workspaceUi.widgets.newGraphAction =
        workspaceUi.widgets.graphs->addAction("New graph…", &workspaceUi.editor, [this] { newGraph(); });
    workspaceUi.widgets.removeGraphAction = workspaceUi.widgets.graphs->addAction(
        "Remove graph", &workspaceUi.editor,
        [this]
        {
            const QPointer<WorkflowWorkspaceWidget> owner{&workspaceUi.editor};
            QString id{activeGraph(workspaceState.projectState.project())};
            const QString message{QString("Remove the graph %1 from this project? This cannot be undone.").arg(id)};
            if (widget_helpers::confirmRemoval(owner, "Remove graph", message) && owner)
                workspaceState.editing.removeGraph(id);
        });
    workspaceUi.widgets.graphs->addSeparator();
    workspaceUi.widgets.flows = workspaceUi.widgets.graphs->addMenu("Workflows");
    workspaceUi.widgets.flows->setObjectName("workflowMenu");
    workspaceUi.widgets.workflowSeparator = workspaceUi.widgets.flows->addSeparator();
    workspaceUi.widgets.flows->addAction("Import graph JSON…", &workspaceUi.editor, [this] { openFile(false); });
    workspaceUi.widgets.flows->addAction("Export graph JSON…", &workspaceUi.editor, [this] { exportFile(false); });
    workspaceUi.componentsMenu.buildComponents();
    header->addSpacing(8);
    header->addWidget(workspaceUi.widgets.modeSelector);
    header->addStretch(1);
    workspaceUi.widgets.status = new QLabel;
    workspaceUi.widgets.status->setObjectName("status");
    workspaceUi.widgets.status->setMaximumWidth(200);
    workspaceUi.widgets.status->setMinimumWidth(0);
    workspaceUi.widgets.status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    header->addWidget(workspaceUi.widgets.status, 1);
    header->addSpacing(8);
    workspaceUi.widgets.runButton = button(header, "Run pipeline",
                                           [this]
                                           {
                                               if (workspaceState.execution.isRunning())
                                                   workspaceUi.editor.cancel();
                                               else
                                                   workspaceUi.editor.start();
                                           });
    workspaceUi.widgets.runButton->setObjectName("run");
    workspaceUi.widgets.runButton->setAccessibleName("Run pipeline");
    workspaceUi.widgets.runButton->setMinimumWidth(108);
    emphasize(*workspaceUi.widgets.runButton);
    workspaceUi.runSettings.build(header);
    for (QWidget* control : QList<QWidget*>{file, workspaceUi.widgets.graphButton, workspaceUi.widgets.modeSelector,
                                            workspaceUi.widgets.runButton})
        control->setMinimumHeight(32);
}

void WorkspaceLayout::buildGraph()
{
    workspaceUi.widgets.graphPanel = new QWidget;
    QVBoxLayout* layout{column(workspaceUi.widgets.graphPanel)};
    QHBoxLayout* tools{bar(layout)};
    workspaceUi.widgets.choices = new QComboBox;
    workspaceUi.widgets.choices->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    workspaceUi.widgets.choices->setMinimumContentsLength(6);
    workspaceUi.widgets.choices->addItem("Choose a step");
    for (const Step& step : workspaceState.registry.steps())
        workspaceUi.widgets.choices->addItem(step.descriptor["title"].toString(), step.descriptor);
    tools->addWidget(workspaceUi.widgets.choices, 1);
    QPushButton* addButton{
        button(tools, "Add node",
               [this]
               {
                   const auto pos{workspaceState.projectState.workspace().value("positions").toObject()};
                   const QString selection{workspaceState.projectState.workspace().value("selection").toString()};
                   const auto origin{pos[selection].toObject()};
                   QPointF position{origin["x"].toDouble(16), origin["y"].toDouble(20) + 156};
                   workspaceState.editing.add(workspaceUi.widgets.choices->currentData().toJsonObject(),
                                              freeSpot(pos, position));
               })};
    addButton->setEnabled(false);
    QObject::connect(workspaceUi.widgets.choices, &QComboBox::currentIndexChanged, &workspaceUi.editor,
                     [=](int i) { addButton->setEnabled(i > 0); });
    workspaceUi.widgets.undoButton = button(tools, "Undo", [this] { workspaceUi.editor.undo(); });
    workspaceUi.widgets.redoButton = button(tools, "Redo", [this] { workspaceUi.editor.redo(); });
    workspaceUi.widgets.canvas = new CanvasWidget(workspaceState.registry, workspaceState.projectState.workspace());
    layout->addWidget(workspaceUi.widgets.canvas, 1);
    workspaceUi.widgets.canvas->select = [this](QString id) { workspaceState.editing.select(id); };
    workspaceUi.widgets.canvas->remove = [this](QString id) { workspaceState.editing.erase(id); };
    workspaceUi.widgets.canvas->message = [this](QString message) { workspaceState.showIssue(message); };
    workspaceUi.widgets.canvas->setView = [this](QPointF offset, double scale)
    { workspaceState.editing.setView(offset, scale); };
    workspaceUi.widgets.canvas->add = [this](Object contract, QPointF position)
    { workspaceState.editing.add(contract, position); };
    workspaceUi.widgets.canvas->wire = [this](Object from, Object to, Object previous)
    { workspaceState.editing.connectPorts(from, to, previous); };
    workspaceUi.widgets.canvas->moveNode = [this](QString id, QPointF point)
    { workspaceState.editing.moveNode(std::move(id), point); };
    auto toolsOverlay{new QFrame(workspaceUi.widgets.canvas)};
    toolsOverlay->setFrameShape(QFrame::StyledPanel);
    toolsOverlay->setAutoFillBackground(true);
    auto bottom{new QHBoxLayout(toolsOverlay)};
    bottom->setContentsMargins(4, 4, 4, 4);
    bottom->setSpacing(4);
    workspaceUi.widgets.canvas->viewTools = toolsOverlay;
    auto zoomButton{[this, bottom](const QString& text, const QString& name, double factor)
                    {
                        auto zoom{new QToolButton};
                        zoom->setText(text);
                        zoom->setAccessibleName(name);
                        zoom->setToolTip(name);
                        zoom->setFocusPolicy(Qt::StrongFocus);
                        bottom->addWidget(zoom);
                        QObject::connect(zoom, &QToolButton::clicked, &workspaceUi.editor,
                                         [this, factor]
                                         {
                                             CanvasWidget* canvas{workspaceUi.widgets.canvas};
                                             canvas->zoom(factor, canvas->rect().center());
                                         });
                    }};
    zoomButton("−", "Zoom out", 1 / 1.2);
    workspaceUi.widgets.zoomLabel = new QLabel;
    bottom->addWidget(workspaceUi.widgets.zoomLabel);
    zoomButton("+", "Zoom in", 1.2);
    button(bottom, "Fit graph", [this] { workspaceUi.widgets.canvas->fit(); });
}

void WorkspaceLayout::refreshGraphMenu()
{
    const QString activeId{activeGraph(workspaceState.projectState.project())};
    const QStringList ids{graphIds(workspaceState.projectState.project())};
    workspaceUi.widgets.removeGraphAction->setEnabled(ids.size() > 1);
    QStringList listed;
    for (QAction* action : workspaceUi.widgets.graphChoices->actions())
        listed << action->data().toString();
    // Keep an activated action alive until QMenu finishes closing its menu chain.
    if (listed != ids)
    {
        const QList<QAction*> old{workspaceUi.widgets.graphChoices->actions()};
        for (QAction* action : old)
        {
            workspaceUi.widgets.graphChoices->removeAction(action);
            workspaceUi.widgets.graphGroup->removeAction(action);
            action->deleteLater();
        }
        for (const QString& id : ids)
        {
            QAction* action{workspaceUi.widgets.graphChoices->addAction(id, &workspaceUi.editor, [this, id]
                                                                        { workspaceState.editing.activate(id); })};
            action->setData(id);
            action->setCheckable(true);
            workspaceUi.widgets.graphGroup->addAction(action);
        }
    }
    for (QAction* action : workspaceUi.widgets.graphChoices->actions())
        action->setChecked(action->data().toString() == activeId);
    workspaceUi.widgets.graphButton->setText("&Graph · " + activeId);
    workspaceUi.widgets.graphButton->setAccessibleDescription("Active graph: " + activeId);
    workspaceUi.widgets.graphButton->setToolTip("Active graph: " + activeId);
}

void WorkspaceLayout::refreshMenus()
{
    refreshGraphMenu();
    const bool build{!workspaceState.useMode()};
    workspaceUi.widgets.newGraphAction->setVisible(build);
    workspaceUi.widgets.removeGraphAction->setVisible(build);
    workspaceUi.widgets.flows->menuAction()->setVisible(build);
    workspaceUi.widgets.componentMenu->menuAction()->setVisible(build);
    QMap<QString, Object> entries{workspaceState.presets};
    const QMap<QString, Object>& saved{workspaceState.workflowLibrary.entries()};
    for (auto i{saved.cbegin()}; i != saved.cend(); ++i)
        entries[i.key()] = i.value();
    if (entries != workflowsShown)
    {
        workflowsShown = entries;
        for (QAction* action : workspaceUi.widgets.workflowActions)
        {
            workspaceUi.widgets.flows->removeAction(action);
            action->deleteLater(); // a saved/imported workflow may be refreshing its own menu
        }
        workspaceUi.widgets.workflowActions.clear();
        for (const QString& name : entries.keys())
        {
            const Object graph{entries[name]};
            auto item{new QAction(name, workspaceUi.widgets.flows)};
            item->setData(name);
            item->setCheckable(true);
            QObject::connect(item, &QAction::triggered, &workspaceUi.editor,
                             [=]
                             {
                                 {
                                     const QSignalBlocker quiet{item};
                                     item->setChecked(graph == workspaceState.graph());
                                 }
                                 workspaceState.editing.loadWorkflow(graph);
                             });
            workspaceUi.widgets.flows->insertAction(workspaceUi.widgets.workflowSeparator, item);
            workspaceUi.widgets.workflowActions << item;
        }
    }
    for (QAction* action : workspaceUi.widgets.workflowActions)
        action->setChecked(entries.value(action->data().toString()) == workspaceState.graph());
}

void WorkspaceLayout::refreshZoom()
{
    const double scale{workspaceState.projectState.workspace()["viewport"].toObject()["scale"].toDouble()};
    workspaceUi.widgets.zoomLabel->setText(QString::number(qRound(scale * 100)) + "%");
}

void WorkspaceLayout::refreshRunButton(const QString& issue)
{
    workspaceUi.widgets.runButton->setEnabled(!workspaceState.execution.isCancelling() &&
                                              (workspaceState.execution.isRunning() || issue.isEmpty()));
    workspaceUi.widgets.runButton->setText(workspaceState.execution.isCancelling() ? "Cancelling…"
                                           : workspaceState.execution.isRunning()  ? "Cancel pipeline"
                                                                                   : "Run pipeline");
    workspaceUi.widgets.runButton->setAccessibleName(workspaceUi.widgets.runButton->text());
}

// Open accepts a project, workspace or graph. Import accepts a graph and names it in the workflow library.
void WorkspaceLayout::openFile(bool any)
{
    const QPointer<WorkflowWorkspaceWidget> owner{&workspaceUi.editor};
    QString path{QFileDialog::getOpenFileName(owner, any ? "Open project, workspace or graph" : "Import graph", {},
                                              "JSON (*.json)")};
    if (owner)
        workspaceState.files.open(path, any);
}

void WorkspaceLayout::exportFile(bool workspace)
{
    const QPointer<WorkflowWorkspaceWidget> owner{&workspaceUi.editor};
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

void WorkspaceLayout::saveProject()
{
    const QPointer<WorkflowWorkspaceWidget> owner{&workspaceUi.editor};
    QString path{QFileDialog::getSaveFileName(owner, "Save project",
                                              workspaceState.projectState.project()["id"].toString() + ".project.json",
                                              "JSON (*.json)")};
    if (owner)
        workspaceState.files.saveProject(path);
}

void WorkspaceLayout::newGraph()
{
    const QPointer<WorkflowWorkspaceWidget> owner{&workspaceUi.editor};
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
