#include "workspaceToolbar.h"
#include "../workspaceHelpers.h"
#include "../workspaceState.h"
#include "displayText.h"
#include "hostSafe.h"
#include "layoutMetrics.h"
#include "widgetHelpers.h"
#include "workspaceComponentsMenu.h"
#include <smartflow/graphData.h>
#include <smartflow/project.h>
#include <smartflow/workspaceData.h>
#include <QActionGroup>
#include <QApplication>
#include <QComboBox>
#include <QEvent>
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
        return {144, metrics::controlHeight};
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

// Shortens a status that does not fit. Its tooltip has the whole text.
class RunStatusLabel final : public QLabel
{
  public:
    // The width of the longest usual status, so that the toolbar does not move with each change.
    QSize sizeHint() const override
    {
        return {widthOf("Pipeline running… 64/64 steps"), QLabel::sizeHint().height()};
    }

    QSize minimumSizeHint() const override
    {
        return {widthOf("Pipeline…"), QLabel::minimumSizeHint().height()};
    }

  protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter{this};
        painter.drawText(rect(), Qt::AlignVCenter | Qt::AlignLeft,
                         fontMetrics().elidedText(text(), Qt::ElideRight, width()));
    }

  private:
    int widthOf(const QString& text) const
    {
        return fontMetrics().horizontalAdvance(text);
    }
};

// The run button keeps its usual width unless its text needs more.
class RunButton final : public QPushButton
{
  public:
    QSize sizeHint() const override
    {
        return QPushButton::sizeHint().expandedTo({108, metrics::controlHeight});
    }

    QSize minimumSizeHint() const override
    {
        return sizeHint();
    }
};

// The toolbar row. The mark and the name give way when there is no room for them beside the controls.
class ToolbarRow final : public QWidget
{
  public:
    QHBoxLayout* const row{new QHBoxLayout(this)};
    QList<QWidget*> brand; // the last one goes first
    QWidget* status{nullptr};

    QSize minimumSizeHint() const override
    {
        return {QWidget::minimumSizeHint().width() - shownBrandWidth(), QWidget::minimumSizeHint().height()};
    }

  protected:
    bool event(QEvent* event) override
    {
        if (event->type() == QEvent::Resize || event->type() == QEvent::LayoutRequest)
            makeRoom();
        return QWidget::event(event);
    }

  private:
    int widthInRow(const QWidget& part) const
    {
        return part.sizeHint().width() + row->spacing();
    }

    int shownBrandWidth() const
    {
        int width{0};
        for (const QWidget* part : brand)
            if (!part->isHidden())
                width += widthInRow(*part);
        return width;
    }

    void makeRoom()
    {
        int spare{width() - row->sizeHint().width() + shownBrandWidth()};
        for (QWidget* part : brand)
        {
            const bool fits{spare >= widthInRow(*part)};
            part->setVisible(fits);
            if (fits)
                spare -= widthInRow(*part);
        }
        // The status shares the free room with the gap before it, but has what it needs first.
        // Unlike setStretchFactor(), setStretch() asks for another layout only when the value changes.
        row->setStretch(row->indexOf(status), spare >= status->sizeHint().width() ? 1 : 0);
        row->activate();
    }
};

WorkspaceToolbar::WorkspaceToolbar(WorkspaceState& workspaceState, QWidget& workspaceWidget,
                                   WorkspaceComponentsMenu& components)
    : workspaceState(workspaceState), workspaceWidget(workspaceWidget), components(components),
      fileDialogs(workspaceState, workspaceWidget), runSettings(workspaceState.execution, workspaceWidget)
{
}

// The mark and the name of the application. A host with a window icon shows that one.
static void buildBrand(ToolbarRow& toolbar)
{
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
    toolbar.row->addWidget(mark);
    auto brand{new QLabel("SmartFlow")};
    brand->setObjectName("brand");
    toolbar.row->addWidget(brand);
    emphasize(*brand);
    brand->setContentsMargins(0, 0, metrics::sectionSpacing, 0);
    toolbar.brand = {mark, brand};
}

void WorkspaceToolbar::build(QVBoxLayout* root, QPushButton& logButton)
{
    auto headerWidget{new ToolbarRow};
    headerWidget->setObjectName("workspaceWidgetHeader");
    QHBoxLayout* header{headerWidget->row};
    header->setContentsMargins(metrics::sectionSpacing, metrics::tightSpacing, metrics::sectionSpacing,
                               metrics::tightSpacing);
    header->setSpacing(metrics::tightSpacing);
    root->addWidget(headerWidget);
    buildBrand(*headerWidget);
    buildModeSelector();
    auto file{new QPushButton("&File")};
    file->setObjectName("fileButton");
    file->setAccessibleName("File");
    buildFileMenu(*file);
    header->addWidget(file);
    buildGraphMenu(header);
    header->addSpacing(metrics::sectionSpacing);
    header->addWidget(modeSelector);
    header->addSpacerItem(
        new QSpacerItem(metrics::sectionSpacing, 0, QSizePolicy::MinimumExpanding, QSizePolicy::Minimum));
    header->setStretch(header->count() - 1, 1);
    buildRunControls(*headerWidget, logButton);
    for (QWidget* control : QList<QWidget*>{file, graphButton, modeSelector, &logButton, runButton})
        control->setMinimumHeight(metrics::controlHeight);
}

void WorkspaceToolbar::buildModeSelector()
{
    modeSelector = new HostSafe<QComboBox>;
    modeSelector->setObjectName("modeSelector");
    modeSelector->setAccessibleName("Mode");
    modeSelector->setToolTip("Build edits the graph. Use shows one component of it as a tool.");
    modeSelector->addItems({"Build", "Use"});
    connectModeSelector();
}

void WorkspaceToolbar::buildFileMenu(QPushButton& fileButton)
{
    auto menu{new QMenu(&fileButton)};
    fileButton.setMenu(menu);
    menu->addAction("Open…", &workspaceWidget, [this] { fileDialogs.open(); });
    menu->addAction("Save project…", &workspaceWidget, [this] { fileDialogs.saveProject(); });
    menu->addAction("Export workspace JSON…", &workspaceWidget, [this] { fileDialogs.exportWorkspace(); });
    QAction* diagnostics{
        menu->addAction("Export run diagnostics…", &workspaceWidget, [this] { fileDialogs.exportDiagnostics(); })};
    connectFileMenu(menu, diagnostics);
}

void WorkspaceToolbar::buildGraphMenu(QHBoxLayout* header)
{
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
            const QPointer<QWidget> owner{&workspaceWidget};
            QString id{activeGraph(workspaceState.projectState.project())};
            const QString message{QString("Remove the graph %1 from this project? This cannot be undone.").arg(id)};
            if (widget_helpers::confirmRemoval(owner, "Remove graph", message) && owner)
                workspaceState.editing.removeGraph(id);
        });
    graphMenu->addSeparator();
    workflowMenu = graphMenu->addMenu("Workflows");
    workflowMenu->setObjectName("workflowMenu");
    workflowSeparator = workflowMenu->addSeparator();
    workflowMenu->addAction("Import graph JSON…", &workspaceWidget, [this] { fileDialogs.importGraph(); });
    workflowMenu->addAction("Export graph JSON…", &workspaceWidget, [this] { fileDialogs.exportGraph(); });
    components.build(*graphMenu);
}

void WorkspaceToolbar::buildRunControls(ToolbarRow& toolbar, QPushButton& logButton)
{
    QHBoxLayout* header{toolbar.row};
    status = new RunStatusLabel;
    status->setObjectName("status");
    status->setMaximumWidth(qMax(200, status->sizeHint().width()));
    header->addWidget(status, 1);
    toolbar.status = status;
    header->addSpacing(metrics::sectionSpacing);
    logButton.setObjectName("logButton");
    logButton.setText("Log");
    logButton.setAccessibleName("Log");
    logButton.setToolTip("Show or hide the workspace log");
    logButton.setCheckable(true);
    header->addWidget(&logButton);
    runButton = new RunButton;
    runButton->setText("Run pipeline");
    runButton->setObjectName("run");
    runButton->setAccessibleName("Run pipeline");
    emphasize(*runButton);
    widget_helpers::connectButton(runButton,
                                  [this]
                                  {
                                      if (workspaceState.execution.isRunning())
                                          workspaceState.execution.cancel();
                                      else
                                          workspaceState.execution.start();
                                  });
    connectFocus();
    header->addWidget(runButton);
    runSettings.build(header);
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
    modeSelector->onChange(&QComboBox::currentIndexChanged, workspaceWidget,
                           [this](int index) { workspaceState.editing.setUseMode(index == 1); });
}

void WorkspaceToolbar::connectFocus()
{
    // Without a new widget the window has only become inactive.
    focusWatch = QObject::connect(qApp, &QApplication::focusChanged, &workspaceWidget,
                                  [this](QWidget*, QWidget* now)
                                  {
                                      if (now && now != focusDuringCancel)
                                          focusDuringCancel = nullptr;
                                  });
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
    // The focus can still move while the workspace widget deletes its controls.
    QObject::disconnect(focusWatch);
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
    workflowMenu->menuAction()->setVisible(build);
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
            workflowMenu->removeAction(action);
            action->deleteLater(); // a saved/imported workflow may be refreshing its own menu
        }
        workflowActions.clear();
        for (const QString& name : entries.keys())
        {
            const Object graph{entries[name]};
            auto item{new QAction(name, workflowMenu)};
            item->setData(name);
            item->setCheckable(true);
            connectWorkflowAction(item, graph);
            workflowMenu->insertAction(workflowSeparator, item);
            workflowActions << item;
        }
    }
    for (QAction* action : workflowActions)
        action->setChecked(entries.value(action->data().toString()) == workspaceState.activeGraph());
}

void WorkspaceToolbar::refreshRunButton(bool ready)
{
    const bool cancelling{workspaceState.execution.isCancelling()};
    const QWidget* window{workspaceWidget.window()};
    const bool focused{window->focusWidget() == runButton};
    runButton->setEnabled(!cancelling && (workspaceState.execution.isRunning() || ready));
    runButton->setText(cancelling                             ? "Cancelling…"
                       : workspaceState.execution.isRunning() ? "Cancel pipeline"
                                                              : "Run pipeline");
    runButton->setAccessibleName(runButton->text());
    // The user keeps the focus on this button through a cancelled run, unless it was moved meanwhile.
    if (cancelling && focused)
        focusDuringCancel = window->focusWidget();
    else if (!cancelling && focusDuringCancel)
    {
        const bool unmoved{window->focusWidget() == focusDuringCancel};
        focusDuringCancel = nullptr;
        if (unmoved)
            runButton->setFocus();
    }
}

void WorkspaceToolbar::refreshStatus(const Object& snapshot)
{
    const auto phase{snapshot.value("phase").toString()};
    const int total{snapshot.value("total").toInt()};
    QString active{"Pipeline running…"};
    if (total > 0)
    {
        const int completed{snapshot.value("completed").toInt()};
        active += " " + stepCount(completed, total);
    }
    status->setText(workspaceState.execution.isCancelling() ? "Cancelling…"
                    : workspaceState.execution.isRunning()  ? active
                    : workspaceState.execution.isWaiting()  ? waitingText
                    : phase.isEmpty()                       ? "Ready"
                                                            : QString("Pipeline %1.").arg(phase));
    status->setToolTip(status->text());
}

void WorkspaceToolbar::newGraph()
{
    const QPointer<QWidget> owner{&workspaceWidget};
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
