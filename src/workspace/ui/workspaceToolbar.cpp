#include "workspaceToolbar.h"
#include "../workspaceHelpers.h"
#include "../workspaceState.h"
#include "displayText.h"
#include "widgetHelpers.h"
#include "workspaceComponents.h"
#include <smartflow/graphData.h>
#include <smartflow/project.h>
#include <smartflow/workflowWorkspaceWidget.h>
#include <smartflow/workspaceData.h>
#include <QActionGroup>
#include <QComboBox>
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

/// @brief Paint just the label and menu arrow at rest, even on styles that fill flat buttons.
class ToolbarButton final : public QPushButton
{
    int textPadding() const
    {
        return menu() ? 40 : 24;
    }

  public:
    using QPushButton::QPushButton;

    QSize sizeHint() const override
    {
        QSize hint{QPushButton::sizeHint()};
        const int textWidth{fontMetrics().size(Qt::TextShowMnemonic, text()).width()};
        hint.setWidth(textWidth + textPadding());
        return hint;
    }

    void paintEvent(QPaintEvent*) override
    {
        QStyleOptionButton option;
        initStyleOption(&option);
        const int availableWidth{qMax(0, width() - textPadding())};
        option.text = fontMetrics().elidedText(text(), Qt::ElideMiddle, availableWidth, Qt::TextShowMnemonic);
        QStylePainter painter{this};
        if (option.state & (QStyle::State_MouseOver | QStyle::State_HasFocus | QStyle::State_Sunken | QStyle::State_On))
        {
            painter.drawControl(QStyle::CE_PushButton, option);
            return;
        }
        option.palette.setBrush(QPalette::ButtonText, option.palette.windowText());
        if (menu())
        {
            QStyleOption arrow;
            arrow.initFrom(this);
            arrow.rect =
                QStyle::visualRect(layoutDirection(), rect(), QRect(width() - 18, (height() - 12) / 2, 12, 12));
            painter.drawPrimitive(QStyle::PE_IndicatorArrowDown, arrow);
            option.features &= ~QStyleOptionButton::HasMenu;
            option.rect = QStyle::visualRect(layoutDirection(), rect(), rect().adjusted(0, 0, -16, 0));
        }
        painter.drawControl(QStyle::CE_PushButtonLabel, option);
    }
};

/// @brief Elide long progress messages without changing the accessible text or the toolbar minimum width.
class PipelineStatus final : public QLabel
{
  public:
    PipelineStatus()
    {
        setObjectName("status");
        setTextFormat(Qt::PlainText);
        setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        setMinimumWidth(64);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter{this};
        painter.setPen(palette().windowText().color());
        painter.drawText(rect(), alignment(), fontMetrics().elidedText(text(), Qt::ElideMiddle, width()));
    }
};

/// @brief Keeps the run and stop actions in the same place as the pipeline changes state.
class PipelineButton final : public QPushButton
{
    bool running{false};

  public:
    PipelineButton()
    {
        setObjectName("run");
        setAttribute(Qt::WA_Hover);
        emphasize(*this);
        refresh(false, false, true);
    }

    void refresh(bool active, bool cancelling, bool ready)
    {
        running = active;
        setEnabled(!cancelling && (active || ready));
        setText(cancelling ? "Cancelling…" : active ? "Cancel pipeline" : "Run pipeline");
        setAccessibleName(text());
    }

    QSize sizeHint() const override
    {
        QSize hint{QPushButton::sizeHint()};
        hint.setWidth(fontMetrics().horizontalAdvance("Cancel pipeline") + 48);
        return hint;
    }

    void paintEvent(QPaintEvent*) override
    {
        const bool dark{palette().window().color().lightness() < 128};
        QColor background{dark ? QColor("#79dadd") : QColor("#00686e")};
        QColor foreground{dark ? QColor("#102d32") : QColor(Qt::white)};
        if (!isEnabled() || running)
        {
            background = palette().button().color();
            foreground = palette().buttonText().color();
        }
        if (isEnabled() && isDown())
            background = dark ? background.darker(115) : background.darker(125);
        else if (isEnabled() && underMouse())
            background = background.lighter(115);

        QPainter painter{this};
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setBrush(background);
        painter.setPen(Qt::NoPen);
        painter.drawRoundedRect(rect(), 5, 5);
        if (hasFocus())
        {
            painter.setBrush(Qt::NoBrush);
            painter.setPen(foreground);
            painter.drawRoundedRect(rect().adjusted(3, 3, -3, -3), 3, 3);
        }
        const int left{(width() - fontMetrics().horizontalAdvance(text()) - 18) / 2};
        painter.setPen(foreground);
        painter.drawText(rect().adjusted(left + 18, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, text());
        painter.translate(left, height() / 2);
        painter.setPen(Qt::NoPen);
        painter.setBrush(foreground);
        if (running)
            painter.drawRoundedRect(QRectF(0, -5, 10, 10), 1, 1);
        else
            painter.drawPolygon(QPolygonF{{0, -6}, {10, 0}, {0, 6}});
    }
};

WorkspaceToolbar::WorkspaceToolbar(WorkspaceState& workspaceState, WorkflowWorkspaceWidget& workspaceWidget,
                                   WorkspaceComponents& components)
    : workspaceState(workspaceState), workspaceWidget(workspaceWidget), components(components),
      fileDialogs(workspaceState, workspaceWidget), runSettings(workspaceState.execution, workspaceWidget)
{
}

QPushButton& WorkspaceToolbar::build(QVBoxLayout* root)
{
    auto headerWidget{new QWidget};
    headerWidget->setObjectName("workspaceWidgetHeader");
    auto header{new QHBoxLayout(headerWidget)};
    header->setContentsMargins(0, 4, 0, 4);
    header->setSpacing(6);
    root->addWidget(headerWidget);
    modeSelector = new QComboBox;
    modeSelector->setObjectName("modeSelector");
    modeSelector->setAccessibleName("Mode");
    modeSelector->setToolTip("Build edits the graph. Use shows one component of it as a tool.");
    modeSelector->addItems({"Build", "Use"});
    connectModeSelector();
    auto file{new ToolbarButton("&File")};
    file->setObjectName("fileButton");
    file->setAccessibleName("File");
    buildFileMenu(*file);
    header->addWidget(file);
    graphButton = new ToolbarButton;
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
    flows->addAction("Import graph JSON…", &workspaceWidget, [this] { fileDialogs.importGraph(); });
    flows->addAction("Export graph JSON…", &workspaceWidget, [this] { fileDialogs.exportGraph(); });
    components.build(*graphMenu);
    header->addWidget(modeSelector);
    header->addStretch(1);
    status = new PipelineStatus;
    header->addWidget(status);
    header->addSpacing(6);
    auto separator{new QFrame};
    separator->setFrameShape(QFrame::VLine);
    separator->setFrameShadow(QFrame::Sunken);
    separator->setFixedHeight(18);
    header->addWidget(separator);
    auto logButton{new ToolbarButton("Log")};
    logButton->setObjectName("logButton");
    logButton->setAccessibleName("Log");
    logButton->setToolTip("Show or hide the workspace log");
    logButton->setCheckable(true);
    header->addWidget(logButton);
    auto settings{new ToolbarButton("Run &settings")};
    header->addWidget(settings);
    runSettings.build(*settings);
    runButton = new PipelineButton;
    header->addWidget(runButton);
    widget_helpers::connectButton(runButton,
                                  [this]
                                  {
                                      if (workspaceState.execution.isRunning())
                                          workspaceWidget.cancel();
                                      else
                                          workspaceWidget.start();
                                  });
    for (QWidget* control : QList<QWidget*>{file, graphButton, modeSelector, logButton, settings, runButton})
        control->setMinimumHeight(32);
    return *logButton;
}

void WorkspaceToolbar::buildFileMenu(QPushButton& fileButton)
{
    auto menu{new QMenu(&fileButton)};
    fileButton.setMenu(menu);
    menu->addAction("Open…", &workspaceWidget, [this] { fileDialogs.open(); });
    menu->addAction("Save project…", &workspaceWidget, [this] { fileDialogs.saveProject(); });
    menu->addAction("Export workspace JSON…", &workspaceWidget, [this] { fileDialogs.exportWorkspace(); });
    QAction* diagnostics{
        menu->addAction("Export diagnostics…", &workspaceWidget, [this] { fileDialogs.exportDiagnostics(); })};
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

void WorkspaceToolbar::refreshRunButton(bool ready)
{
    runButton->refresh(workspaceState.execution.isRunning(), workspaceState.execution.isCancelling(), ready);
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
                    : phase.isEmpty()                       ? "Ready"
                                                            : QString("Pipeline %1.").arg(phase));
    status->setToolTip(status->text());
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
