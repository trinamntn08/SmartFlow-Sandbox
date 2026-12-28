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
#include <QFrame>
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
    }

    QSize minimumSizeHint() const override
    {
        return {qMax(64, fontMetrics().horizontalAdvance("Pipeline…")), QLabel::minimumSizeHint().height()};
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

    QSize minimumSizeHint() const override
    {
        return sizeHint();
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

WorkspaceToolbar::WorkspaceToolbar(WorkspaceState& workspaceState, QWidget& workspaceWidget,
                                   WorkspaceComponentsMenu& components)
    : workspaceState(workspaceState), workspaceWidget(workspaceWidget), components(components),
      fileDialogs(workspaceState, workspaceWidget), runSettings(workspaceState.execution, workspaceWidget)
{
}

QPushButton& WorkspaceToolbar::build(QVBoxLayout* root)
{
    auto headerWidget{new QWidget};
    headerWidget->setObjectName("workspaceWidgetHeader");
    auto header{new QHBoxLayout(headerWidget)};
    header->setContentsMargins(0, metrics::tightSpacing, 0, metrics::tightSpacing);
    header->setSpacing(metrics::controlSpacing);
    root->addWidget(headerWidget);
    buildModeSelector();
    auto file{new ToolbarButton("&File")};
    file->setObjectName("fileButton");
    file->setAccessibleName("File");
    buildFileMenu(*file);
    header->addWidget(file);
    buildGraphMenu(header);
    header->addWidget(modeSelector);
    for (QWidget* control : QList<QWidget*>{file, graphButton, modeSelector})
        control->setMinimumHeight(metrics::controlHeight);
    return buildRunControls(header);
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

QPushButton& WorkspaceToolbar::buildRunControls(QHBoxLayout* header)
{
    status = new PipelineStatus;
    header->addWidget(status, 1);
    header->addSpacing(metrics::controlSpacing);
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
                                          workspaceState.execution.cancel();
                                      else
                                          workspaceState.execution.start();
                                  });
    connectFocus();
    for (QWidget* control : QList<QWidget*>{logButton, settings, runButton})
        control->setMinimumHeight(metrics::controlHeight);
    return *logButton;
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
    runButton->refresh(workspaceState.execution.isRunning(), cancelling, ready);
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
