#include "workspaceLayout.h"
#include "../workspaceState.h"
#include "workspaceUi.h"
#include "canvasWidget.h"
#include "widgetHelpers.h"
#include "../workspaceHelpers.h"
#include <smartflow/workspaceData.h>
#include <smartflow/graphData.h>
#include <smartflow/validation.h>
#include <smartflow/project.h>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QScrollArea>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStyleOptionButton>
#include <QStylePainter>
#include <QThread>
#include <QTimer>

namespace smartflow
{
using widget_helpers::bar;
using widget_helpers::button;
using widget_helpers::column;

class Divider final : public QWidget
{
  public:
    bool vertical;
    std::function<void(int, int)> change;

    Divider(QWidget* parent, bool vertical) : QWidget(parent), vertical(vertical)
    {
        setFocusPolicy(Qt::StrongFocus);
        setCursor(vertical ? Qt::SplitHCursor : Qt::SplitVCursor);
        setAccessibleName(vertical ? "Resize columns" : "Resize rows");
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (event->buttons() & Qt::LeftButton)
        {
            QPoint position{mapToParent(event->position().toPoint())};
            change(vertical ? position.x() : position.y(), 0);
        }
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        int key{event->key()};
        if (key == (vertical ? Qt::Key_Left : Qt::Key_Up))
            change(0, -3);
        else if (key == (vertical ? Qt::Key_Right : Qt::Key_Down))
            change(0, 3);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter{this};
        painter.setPen(hasFocus() ? QColor("#8be1e6") : QColor("#526772"));
        QPoint center{rect().center()};
        QPoint offset{vertical ? QPoint(0, 8) : QPoint(8, 0)};
        painter.drawLine(center - offset, center + offset);
    }
};

class DockArea final : public QWidget
{
  public:
    std::function<void()> changed;

    void resizeEvent(QResizeEvent*) override
    {
        if (changed)
            changed();
    }
};

// The active graph stays readable without giving a long saved ID the whole toolbar.
class GraphMenuButton final : public QPushButton
{
  public:
    QSize sizeHint() const override
    {
        QSize hint{QPushButton::sizeHint()};
        hint.setWidth(qBound(144, hint.width(), 280));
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
        option.text = fontMetrics().elidedText(text(), Qt::ElideMiddle, qMax(0, width() - 36));
        QStylePainter(this).drawControl(QStyle::CE_PushButton, option);
    }
};

// A form in a native popup keeps ordinary field editing and Tab navigation. Escape and a click
// outside close it; its button tracks that state without capturing the editor's shorter-lived State.
class RunSettingsPopup final : public QFrame
{
    QPointer<QPushButton> owner;

  public:
    RunSettingsPopup(QWidget* parent, QPushButton* button) : QFrame(parent, Qt::Popup), owner(button)
    {
        setObjectName("runSettingsPanel");
        setAccessibleName("Run settings");
        setWindowTitle("Run settings");
        setAttribute(Qt::WA_NoMouseReplay); // dismissing on its own button must not reopen it
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        if (event->key() == Qt::Key_Escape)
        {
            hide();
            event->accept();
        }
        else
            QFrame::keyPressEvent(event);
    }

    void hideEvent(QHideEvent* event) override
    {
        QFrame::hideEvent(event);
        if (owner)
        {
            owner->setChecked(false);
            // Qt restores the previous window's focus after hideEvent; return to the opener once
            // that restoration has completed. The context cancels this on widget destruction.
            QTimer::singleShot(0, owner.data(),
                               [button = owner]
                               {
                                   if (button && !QApplication::activePopupWidget())
                                   {
                                       button->setFocus(Qt::PopupFocusReason);
                                   }
                               });
        }
    }
};

WorkspaceLayout::WorkspaceLayout(WorkspaceState& workspaceState, WorkspaceUi& workspaceUi, QString viewerTitle)
    : workspaceState(workspaceState), workspaceUi(workspaceUi), viewerTitle(std::move(viewerTitle))
{
}

void WorkspaceLayout::build()
{
    workspaceState.ui->setObjectName("SmartFlowEditor");
    workspaceState.ui->setStyleSheet(R"(
#SmartFlowEditor, #SmartFlowEditor QWidget {background:#141d25;color:#eaf3f7;font-family:"Segoe UI";font-size:13px;}
#SmartFlowEditor {background:#0c141b}
#SmartFlowEditor QPushButton,#SmartFlowEditor QComboBox,#SmartFlowEditor QLineEdit {background:#202b34;border:1px solid #33434e;border-radius:3px;padding:4px 8px;min-height:20px;}
#SmartFlowEditor QComboBox,#SmartFlowEditor QLineEdit {background:#111a22;}
#SmartFlowEditor QPushButton:hover {background:#304350;}
#SmartFlowEditor QLabel#threadLabel,#SmartFlowEditor QCheckBox#liveUpdates {background:transparent;}
#SmartFlowEditor QPushButton:disabled,#SmartFlowEditor QSpinBox:disabled,#SmartFlowEditor QLabel#threadLabel:disabled {color:#73818b;}
#SmartFlowEditor QPushButton#run {background:#8be1e6;color:#102127;font-weight:600;min-width:108px;}
#SmartFlowEditor QFrame#panel {border:1px solid #33434e;}
#SmartFlowEditor QWidget#panelHeader,#SmartFlowEditor QWidget#panelHeader QLabel {background:#1c2832;font-weight:600;}
#SmartFlowEditor QLabel#banner {background:#382723;color:#ffe2cc;padding:5px 12px;}
#SmartFlowEditor QLabel#resultValue {font-size:18px;font-weight:600;}
#SmartFlowEditor QMenu {background:#141d25;color:#eaf3f7;}
#SmartFlowEditor QMenu::item:selected {background:#304350;}
#SmartFlowEditor QMenu::item:disabled {color:#73818b;}
QMenu#graphMenu::item, QMenu#graphMenu QMenu::item {padding:4px 20px 4px 19px;}
#SmartFlowEditor QHeaderView::section {background:#1c2832;color:#c5d5df;border:0;padding:4px;}
#SmartFlowEditor QListWidget,#SmartFlowEditor QTableWidget {background:#111a22;border:1px solid #33434e;}
#SmartFlowEditor QListWidget:focus,#SmartFlowEditor QTableWidget:focus {border-color:#8be1e6;}
#SmartFlowEditor QListWidget::indicator:unchecked,#SmartFlowEditor QTableWidget::indicator:unchecked {border:1px solid #8a9aa5;border-radius:3px;background:#111a22;width:13px;height:13px;}
#SmartFlowEditor QTabWidget::pane {border:0;}
#SmartFlowEditor QTabBar::tab {background:#1c2832;color:#c5d5df;border:1px solid #33434e;padding:5px 14px;}
#SmartFlowEditor QTabBar::tab:selected {background:#304350;color:#eaf3f7;}
#SmartFlowEditor QTabBar::tab:selected:focus {border-color:#8be1e6;}
#SmartFlowEditor QLabel#componentIssue {color:#ffc49d;}
#SmartFlowEditor QLabel#componentNote {color:#adbec9;}
#SmartFlowEditor QFrame#usePanel {border:1px solid #33434e;}
#SmartFlowEditor QLabel#useResult {font-size:22px;font-weight:600;padding:6px 0;}
#SmartFlowEditor QLabel#useResult[problem="true"] {font-size:13px;font-weight:400;color:#ffc49d;}
#SmartFlowEditor QLabel#useProgress {color:#adbec9;}
#SmartFlowEditor QLabel#useIssue {color:#ffc49d;}
#SmartFlowEditor QWidget#editorHeader {background:transparent;}
#SmartFlowEditor QWidget#editorHeader QPushButton,#SmartFlowEditor QWidget#editorHeader QComboBox {min-height:0;padding:0 12px;}
#SmartFlowEditor QLabel#brand {font-size:16px;font-weight:600;background:transparent;}
#SmartFlowEditor QLabel#status {background:transparent;color:#adbec9;}
#SmartFlowEditor QFrame#runSettingsPanel {background:#141d25;border:1px solid #33434e;}
#SmartFlowEditor QFrame#runSettingsPanel QSpinBox {background:#111a22;border:1px solid #33434e;border-radius:3px;padding:4px 8px;}
)");
    // Build the shell and file actions before restoring the saved project and panels.
    QVBoxLayout* root{column(workspaceState.ui, 8)};
    root->setSpacing(8);
    buildHeader(root);
    workspaceUi.widgets.banner = new QLabel;
    workspaceUi.widgets.banner->setWordWrap(true);
    workspaceUi.widgets.banner->setObjectName("banner");
    root->addWidget(workspaceUi.widgets.banner);
    workspaceUi.widgets.banner->hide();
    workspaceUi.widgets.files->addAction("Open…", workspaceState.ui, [this] { openFile(true); });
    workspaceUi.widgets.files->addAction("Save project…", workspaceState.ui, [this] { saveProject(); });
    workspaceUi.widgets.files->addAction("Export workspace JSON (v1)…", workspaceState.ui,
                                         [this] { exportFile(true); });
    QAction* diagnostics{workspaceUi.widgets.files->addAction(
        "Export diagnostics…", workspaceState.ui,
        [this]
        {
            QString path{
                QFileDialog::getSaveFileName(workspaceState.ui, "Export run diagnostics", "run.json", "JSON (*.json)")};
            if (!path.isEmpty())
                try
                {
                    writeFile(path, workspaceState.runState.report);
                }
                catch (const std::exception& e)
                {
                    workspaceState.showIssue(e.what());
                }
        })};
    QObject::connect(
        workspaceUi.widgets.files, &QMenu::aboutToShow, workspaceState.ui, [=]
        { diagnostics->setEnabled(!workspaceState.runState.running && !workspaceState.runState.report.isEmpty()); });
    const QString initialIssue{workspaceState.files.restoreFiles()};
    buildDock(root);
    // Focused text fields handle undo locally; otherwise the graph history handles it.
    auto shortcut{[this](QKeySequence key, auto action)
                  {
                      auto keyShortcut{new QShortcut(key, workspaceState.ui)};
                      keyShortcut->setContext(Qt::WidgetWithChildrenShortcut);
                      QObject::connect(keyShortcut, &QShortcut::activated, workspaceState.ui,
                                       [=]
                                       {
                                           if (auto line{qobject_cast<QLineEdit*>(QApplication::focusWidget())})
                                           {
                                               if (key == QKeySequence::Undo)
                                                   line->undo();
                                               else
                                                   line->redo();
                                           }
                                           else
                                               action();
                                       });
                  }};
    shortcut(QKeySequence::Undo, [this] { workspaceState.ui->undo(); });
    shortcut(QKeySequence::Redo, [this] { workspaceState.ui->redo(); });
    workspaceState.projectState.announcedUse = workspaceState.ui->useMode(); // the initial mode is not a change
    workspaceState.fileState.constructing = false;
    refresh();
    if (!initialIssue.isEmpty())
        workspaceState.showIssue(initialIssue);
    if (workspaceState.runState.liveUpdates)
        workspaceState.execution.scheduleLive();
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
    header->addSpacing(8);
    workspaceUi.widgets.modeSelector = new QComboBox;
    workspaceUi.widgets.modeSelector->setObjectName("modeSelector");
    workspaceUi.widgets.modeSelector->setAccessibleName("Mode");
    workspaceUi.widgets.modeSelector->setToolTip("Build edits the graph. Use shows one component of it as a tool.");
    workspaceUi.widgets.modeSelector->addItems({"Build", "Use"});
    // A choice made through the API or an assistive tool counts like one made by hand.
    QObject::connect(workspaceUi.widgets.modeSelector, &QComboBox::currentIndexChanged, workspaceState.ui,
                     [this](int index) { workspaceState.ui->setUseMode(index == 1); });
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
        workspaceUi.widgets.graphs->addAction("New graph…", workspaceState.ui, [this] { newGraph(); });
    workspaceUi.widgets.removeGraphAction = workspaceUi.widgets.graphs->addAction(
        "Remove graph", workspaceState.ui,
        [this]
        {
            QString id{activeGraph(workspaceState.projectState.project)};
            QMessageBox::StandardButton answer{
                QMessageBox::question(workspaceState.ui, "Remove graph",
                                      QString("Remove the graph %1 from this project? This cannot be undone.").arg(id),
                                      QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel)};
            if (answer == QMessageBox::Yes)
                workspaceState.editing.removeGraph(id);
        });
    workspaceUi.widgets.graphs->addSeparator();
    workspaceUi.widgets.flows = workspaceUi.widgets.graphs->addMenu("Workflows");
    workspaceUi.widgets.flows->setObjectName("workflowMenu");
    workspaceUi.widgets.workflowSeparator = workspaceUi.widgets.flows->addSeparator();
    workspaceUi.widgets.flows->addAction("Import graph JSON…", workspaceState.ui, [this] { openFile(false); });
    workspaceUi.widgets.flows->addAction("Export graph JSON…", workspaceState.ui, [this] { exportFile(false); });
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
                                               if (workspaceState.runState.running)
                                                   workspaceState.ui->cancel();
                                               else
                                                   workspaceState.ui->start();
                                           });
    workspaceUi.widgets.runButton->setObjectName("run");
    workspaceUi.widgets.runButton->setAccessibleName("Run pipeline");
    buildRunSettings(header);
    for (QWidget* control : headerWidget->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly))
        if (qobject_cast<QPushButton*>(control) || qobject_cast<QComboBox*>(control))
            control->setFixedHeight(32);
}

void WorkspaceLayout::buildRunSettings(QHBoxLayout* header)
{
    workspaceUi.widgets.runSettingsButton = new QPushButton("Run &settings");
    workspaceUi.widgets.runSettingsButton->setObjectName("runSettingsButton");
    workspaceUi.widgets.runSettingsButton->setAccessibleName("Run settings");
    workspaceUi.widgets.runSettingsButton->setToolTip("Execution mode, thread budget and live updates");
    workspaceUi.widgets.runSettingsButton->setCheckable(true);
    header->addWidget(workspaceUi.widgets.runSettingsButton);
    workspaceUi.widgets.runSettings = new RunSettingsPopup(workspaceState.ui, workspaceUi.widgets.runSettingsButton);
    auto settings{new QFormLayout(workspaceUi.widgets.runSettings)};
    settings->setContentsMargins(16, 16, 16, 16);
    settings->setHorizontalSpacing(12);
    settings->setVerticalSpacing(12);
    settings->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    workspaceUi.widgets.modeBox = new QComboBox;
    workspaceUi.widgets.modeBox->setObjectName("executionMode");
    workspaceUi.widgets.modeBox->setAccessibleName("Execution mode");
    workspaceUi.widgets.modeBox->setToolTip(
        "Sequential runs one step at a time. Parallel runs every ready step that fits "
        "the thread budget. Changing this cancels the current run.");
    workspaceUi.widgets.modeBox->addItems({"Sequential", "Parallel"});
    workspaceUi.widgets.modeBox->setFixedHeight(32);
    auto executionLabel{new QLabel("&Execution")};
    executionLabel->setBuddy(workspaceUi.widgets.modeBox);
    settings->addRow(executionLabel, workspaceUi.widgets.modeBox);
    workspaceUi.widgets.threadLabel = new QLabel("&Threads");
    workspaceUi.widgets.threadLabel->setObjectName("threadLabel");
    workspaceUi.widgets.threadBox = new QSpinBox;
    workspaceUi.widgets.threadBox->setObjectName("threadCount");
    workspaceUi.widgets.threadBox->setAccessibleName("Threads");
    workspaceUi.widgets.threadBox->setToolTip("Threads shared by the steps running at once in Parallel mode (1–64). "
                                              "Changing this cancels the current run.");
    workspaceUi.widgets.threadBox->setRange(1, 64);
    workspaceUi.widgets.threadBox->setKeyboardTracking(false); // a typed number applies once, not per digit
    workspaceUi.widgets.threadBox->setFixedHeight(32);
    workspaceUi.widgets.threadLabel->setBuddy(workspaceUi.widgets.threadBox);
    settings->addRow(workspaceUi.widgets.threadLabel, workspaceUi.widgets.threadBox);
    workspaceUi.widgets.liveBox = new QCheckBox("&Live updates");
    workspaceUi.widgets.liveBox->setObjectName("liveUpdates");
    workspaceUi.widgets.liveBox->setToolTip("Run the pipeline again after each change to the graph or its inputs.");
    workspaceUi.widgets.liveBox->setAccessibleName("Live updates");
    workspaceUi.widgets.liveBox->setMinimumHeight(32);
    settings->addRow(workspaceUi.widgets.liveBox);
    QWidget::setTabOrder(workspaceUi.widgets.modeBox, workspaceUi.widgets.threadBox);
    QWidget::setTabOrder(workspaceUi.widgets.threadBox, workspaceUi.widgets.liveBox);
    QObject::connect(workspaceUi.widgets.runSettingsButton, &QPushButton::clicked, workspaceState.ui,
                     [this]
                     {
                         if (!workspaceUi.widgets.runSettingsButton->isChecked())
                         {
                             workspaceUi.widgets.runSettings->hide();
                             return;
                         }
                         workspaceUi.widgets.runSettings->adjustSize();
                         QPoint point{workspaceUi.widgets.runSettingsButton->mapToGlobal(QPoint(
                             workspaceUi.widgets.runSettingsButton->width() - workspaceUi.widgets.runSettings->width(),
                             workspaceUi.widgets.runSettingsButton->height() + 4))};
                         const QRect available{workspaceUi.widgets.runSettingsButton->screen()->availableGeometry()};
                         point.setX(qBound(
                             available.left(), point.x(),
                             qMax(available.left(), available.right() - workspaceUi.widgets.runSettings->width() + 1)));
                         point.setY(qBound(available.top(), point.y(),
                                           qMax(available.top(),
                                                available.bottom() - workspaceUi.widgets.runSettings->height() + 1)));
                         workspaceUi.widgets.runSettings->move(point);
                         workspaceUi.widgets.runSettings->show();
                         workspaceUi.widgets.modeBox->setFocus(Qt::PopupFocusReason);
                     });
    QObject::connect(workspaceUi.widgets.modeBox, &QComboBox::currentIndexChanged, workspaceState.ui,
                     [this](int index)
                     {
                         ExecutionOptions next{workspaceState.runState.execution};
                         next.mode = index == 1 ? ExecutionOptions::Parallel : ExecutionOptions::Sequential;
                         // Choosing Parallel with one thread would change nothing, so it starts with one per core.
                         if (index == 1 && next.maxThreads == 1)
                             next.maxThreads = qBound(1, QThread::idealThreadCount(), 64);
                         workspaceState.execution.setExecution(next);
                     });
    QObject::connect(workspaceUi.widgets.threadBox, &QSpinBox::valueChanged, workspaceState.ui, [this](int count)
                     { workspaceState.execution.setExecution({workspaceState.runState.execution.mode, count}); });
    QObject::connect(workspaceUi.widgets.liveBox, &QCheckBox::toggled, workspaceState.ui,
                     [this](bool on) { workspaceState.execution.setLive(on); });
    workspaceState.execution.setupLiveTimer();
    syncScheduling();
}

void WorkspaceLayout::syncScheduling()
{
    QSignalBlocker mode{workspaceUi.widgets.modeBox};
    QSignalBlocker threads{workspaceUi.widgets.threadBox};
    QSignalBlocker live{workspaceUi.widgets.liveBox};
    bool parallel{workspaceState.runState.execution.mode == ExecutionOptions::Parallel};
    workspaceUi.widgets.modeBox->setCurrentIndex(parallel ? 1 : 0);
    workspaceUi.widgets.threadBox->setValue(workspaceState.runState.execution.maxThreads);
    workspaceUi.widgets.threadBox->setEnabled(parallel);
    workspaceUi.widgets.threadLabel->setEnabled(parallel);
    workspaceUi.widgets.liveBox->setChecked(workspaceState.runState.liveUpdates);
}

void WorkspaceLayout::buildDock(QVBoxLayout* root)
{
    titles = {{"graph", "Pipeline graph"},
              {"viewer", viewerTitle},
              {"inspector", "Step inspector"},
              {"gantt", "Execution Gantt"},
              {"results", "Results"}};
    auto area{new DockArea};
    workspaceUi.widgets.dock = area;
    // The Use panel stands to the left of the panels and is hidden in Build mode.
    auto middle{new QHBoxLayout};
    middle->setContentsMargins(0, 0, 0, 0);
    middle->setSpacing(7);
    root->addLayout(middle, 1);
    middle->addWidget(workspaceUi.widgets.dock, 2);
    workspaceUi.use.buildUse(middle);
    buildGraph();
    workspaceUi.gantt.buildGantt();
    workspaceUi.widgets.inspector = new QScrollArea;
    workspaceUi.widgets.inspector->setFrameShape(QFrame::NoFrame);
    workspaceUi.widgets.inspector->setWidgetResizable(true);
    workspaceUi.widgets.contents["inspector"] = workspaceUi.widgets.inspector;
    if (!workspaceUi.widgets.hostViewer)
    {
        workspaceUi.widgets.defaultViewer = new QLabel;
        workspaceUi.widgets.defaultViewer->setAlignment(Qt::AlignCenter);
        workspaceUi.widgets.defaultViewer->setWordWrap(true);
        workspaceUi.widgets.defaultViewer->setObjectName("resultValue");
    }
    workspaceUi.widgets.contents["viewer"] =
        workspaceUi.widgets.hostViewer ? workspaceUi.widgets.hostViewer : workspaceUi.widgets.defaultViewer;
    if (!workspaceUi.widgets.hostResults)
    {
        workspaceUi.widgets.defaultResults = new QLabel;
        workspaceUi.widgets.defaultResults->setAlignment(Qt::AlignTop);
        workspaceUi.widgets.defaultResults->setMargin(14);
        workspaceUi.widgets.defaultResults->setWordWrap(true);
    }
    workspaceUi.widgets.contents["results"] =
        workspaceUi.widgets.hostResults ? workspaceUi.widgets.hostResults : workspaceUi.widgets.defaultResults;
    for (const QString& id : titles.keys())
    {
        auto frame{new QFrame(workspaceUi.widgets.dock)};
        frame->setObjectName("panel");
        QVBoxLayout* layout{column(frame, 1)};
        auto top{new QWidget};
        top->setObjectName("panelHeader");
        auto row{new QHBoxLayout(top)};
        row->setContentsMargins(10, 3, 6, 3);
        row->addWidget(new QLabel(titles[id]), 1);
        auto select{new QComboBox};
        select->setAccessibleName(titles[id] + " display");
        row->addWidget(select);
        select->setObjectName("selector");
        QPushButton* close{button(row, QString::fromUtf8("×"),
                                  [=]
                                  {
                                      Object next{workspaceState.projectState.activeWorkspace};
                                      auto panels{next["panels"].toArray()};
                                      if (panels.size() > 1)
                                      {
                                          panels.removeAt(panels.toVariantList().indexOf(id));
                                          next["panels"] = panels;
                                          workspaceState.editing.apply(next);
                                      }
                                  })};
        close->setAccessibleName("Close " + titles[id] + " panel");
        close->setObjectName("close");
        QObject::connect(select, &QComboBox::activated, workspaceState.ui,
                         [=](int index)
                         {
                             auto choice{select->itemData(index).toString()};
                             Object next{workspaceState.projectState.activeWorkspace};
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
                             workspaceState.editing.apply(next);
                         });
        layout->addWidget(top);
        layout->addWidget(workspaceUi.widgets.contents[id], 1);
        workspaceUi.widgets.frames[id] = frame;
    }
    for (bool vertical : {true, false})
    {
        auto divider{new Divider(workspaceUi.widgets.dock, vertical)};
        workspaceUi.widgets.handles.append(divider);
        divider->change = [=](int pixel, int delta)
        {
            int space{vertical ? workspaceUi.widgets.dock->width() : workspaceUi.widgets.dock->height()};
            if (vertical && shown.size() == 5)
                space -= qBound(180, int(space * .21), 368) + 7;
            QString key{vertical ? "column" : "row"};
            double value{delta ? workspaceState.projectState.activeWorkspace[key].toDouble() + delta
                               : 100. * pixel / qMax(1, space)};
            Object next{workspaceState.projectState.activeWorkspace};
            next[key] = qBound(vertical ? 27. : 30., value, vertical ? 73. : 75.);
            workspaceState.editing.apply(next);
        };
    }
    area->changed = [this] { layoutDock(); };
}

void WorkspaceLayout::buildGraph()
{
    workspaceUi.widgets.graphPanel = new QWidget;
    QVBoxLayout* layout{column(workspaceUi.widgets.graphPanel)};
    QHBoxLayout* tools{bar(layout)};
    workspaceUi.widgets.choices = new QComboBox;
    workspaceUi.widgets.choices->addItem("Choose a step");
    for (const Step& step : workspaceState.registry.steps())
        workspaceUi.widgets.choices->addItem(step.descriptor["title"].toString(), step.descriptor);
    tools->addWidget(workspaceUi.widgets.choices, 1);
    QPushButton* addButton{
        button(tools, "Add node",
               [this]
               {
                   const auto pos{workspaceState.projectState.activeWorkspace.value("positions").toObject()};
                   const QString selection{workspaceState.projectState.activeWorkspace.value("selection").toString()};
                   const auto origin{pos[selection].toObject()};
                   QPointF position{origin["x"].toDouble(16), origin["y"].toDouble(20) + 156};
                   workspaceState.editing.add(workspaceUi.widgets.choices->currentData().toJsonObject(),
                                              freeSpot(pos, position));
               })};
    addButton->setEnabled(false);
    QObject::connect(workspaceUi.widgets.choices, &QComboBox::currentIndexChanged, workspaceState.ui,
                     [=](int i) { addButton->setEnabled(i > 0); });
    workspaceUi.widgets.undoButton = button(tools, "Undo", [this] { workspaceState.ui->undo(); });
    workspaceUi.widgets.redoButton = button(tools, "Redo", [this] { workspaceState.ui->redo(); });
    workspaceUi.widgets.canvas = new CanvasWidget(workspaceState.registry, workspaceState.projectState.activeWorkspace);
    layout->addWidget(workspaceUi.widgets.canvas, 1);
    workspaceUi.widgets.canvas->select = [this](QString id) { workspaceState.editing.select(id); };
    workspaceUi.widgets.canvas->remove = [this](QString id) { workspaceState.editing.erase(id); };
    workspaceUi.widgets.canvas->message = [this](QString message) { workspaceState.showIssue(message); };
    workspaceUi.widgets.canvas->setView = [this](Object view) { workspaceState.editing.setView(view); };
    workspaceUi.widgets.canvas->add = [this](Object contract, QPointF position)
    { workspaceState.editing.add(contract, position); };
    workspaceUi.widgets.canvas->wire = [this](Object from, Object to, Object previous)
    { workspaceState.editing.connectPorts(from, to, previous); };
    workspaceUi.widgets.canvas->moveNode = [this](QString id, QPointF pt)
    {
        Object next{workspaceState.projectState.activeWorkspace};
        auto positions{next["positions"].toObject()};
        positions[id] = Object{{"x", pt.x()}, {"y", pt.y()}};
        next["positions"] = positions;
        workspaceState.editing.apply(next, true);
    };
    auto toolsOverlay{new QWidget(workspaceUi.widgets.canvas)};
    auto bottom{new QHBoxLayout(toolsOverlay)};
    bottom->setContentsMargins(0, 0, 0, 0);
    bottom->setSpacing(4);
    workspaceUi.widgets.canvas->viewTools = toolsOverlay;
    button(bottom, "−",
           [this] { workspaceUi.widgets.canvas->zoom(1 / 1.2, workspaceUi.widgets.canvas->rect().center()); });
    workspaceUi.widgets.zoomLabel = new QLabel;
    bottom->addWidget(workspaceUi.widgets.zoomLabel);
    button(bottom, "+", [this] { workspaceUi.widgets.canvas->zoom(1.2, workspaceUi.widgets.canvas->rect().center()); });
    button(bottom, "Fit graph", [this] { workspaceUi.widgets.canvas->fit(); });
    workspaceUi.widgets.contents["graph"] = workspaceUi.widgets.graphPanel;
}

void WorkspaceLayout::layoutDock()
{
    int count{static_cast<int>(shown.size())};
    if (!count)
        return;
    int w{workspaceUi.widgets.dock->width()};
    int h{workspaceUi.widgets.dock->height()};
    int gap{7};
    int side{count == 5 ? qBound(180, int(w * .21), 368) : 0};
    int main{w - (side ? side + gap : 0)};
    int left{qRound((main - gap) * workspaceState.projectState.activeWorkspace["column"].toDouble() / 100)};
    int top{qRound((h - gap) * workspaceState.projectState.activeWorkspace["row"].toDouble() / 100)};
    auto put{[&](int i, int x, int y, int width, int height)
             {
                 if (i < count)
                     workspaceUi.widgets.frames[shown[i].toString()]->setGeometry(x, y, qMax(1, width),
                                                                                  qMax(1, height));
             }};
    put(0, 0, 0, count == 1 ? w : left, count <= 2 ? h : top);
    put(1, left + gap, 0, main - left - gap, count <= 2 ? h : top);
    put(2, 0, top + gap, count == 3 ? main : left, h - top - gap);
    put(3, left + gap, top + gap, main - left - gap, h - top - gap);
    put(4, main + gap, 0, side, h);
    workspaceUi.widgets.handles[0]->setVisible(count >= 2);
    workspaceUi.widgets.handles[0]->setGeometry(left, 0, gap, count == 3 ? top : h);
    workspaceUi.widgets.handles[1]->setVisible(count >= 3);
    workspaceUi.widgets.handles[1]->setGeometry(0, top, main, gap);
}

void WorkspaceLayout::arrange()
{
    const auto panels{workspaceState.projectState.activeWorkspace["panels"].toArray()};
    const bool use{workspaceState.ui->useMode()};
    if (panels != arranged || use != arrangedUse)
    {
        arranged = panels;
        arrangedUse = use;
        // Use mode keeps the panels that show a result, without the controls that rearrange them.
        shown = {};
        for (const QJsonValue& panel : panels)
            if (!use || panel == "viewer" || panel == "results")
                shown.append(panel);
        for (const QString& id : workspaceUi.widgets.frames.keys())
        {
            QWidget* frame{workspaceUi.widgets.frames[id]};
            frame->setVisible(shown.contains(id));
            QComboBox* box{frame->findChild<QComboBox*>("selector")};
            box->setVisible(!use);
            frame->findChild<QPushButton*>("close")->setVisible(!use);
            box->clear();
            for (const QString& name : QStringList{"graph", "viewer", "gantt", "inspector", "results"})
                box->addItem(titles[name], name);
            for (const QString& name : titles.keys())
                if (!panels.contains(name))
                    box->addItem("Add " + titles[name] + " panel", "+" + name);
            box->setCurrentIndex(box->findData(id));
            frame->findChild<QPushButton*>("close")->setEnabled(panels.size() > 1);
        }
        workspaceUi.widgets.dock->setVisible(!shown.isEmpty());
    }
    layoutDock();
}

void WorkspaceLayout::refreshMenus()
{
    const QString activeId{activeGraph(workspaceState.projectState.project)};
    const QStringList ids{graphIds(workspaceState.projectState.project)};
    QStringList listed;
    for (QAction* action : workspaceUi.widgets.graphChoices->actions())
        listed << action->data().toString();
    // Keep an activated action alive until QMenu finishes closing its menu chain.
    if (listed != ids)
    {
        workspaceUi.widgets.graphChoices->clear();
        for (const QString& id : ids)
        {
            QAction* action{workspaceUi.widgets.graphChoices->addAction(id, workspaceState.ui, [this, id]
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
    const bool build{!workspaceState.ui->useMode()};
    workspaceUi.widgets.newGraphAction->setVisible(build);
    workspaceUi.widgets.removeGraphAction->setVisible(build);
    workspaceUi.widgets.flows->menuAction()->setVisible(build);
    workspaceUi.widgets.componentMenu->menuAction()->setVisible(build);
    QMap<QString, Object> entries{workspaceState.presets};
    for (auto i{workspaceState.fileState.library.begin()}; i != workspaceState.fileState.library.end(); ++i)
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
            QObject::connect(item, &QAction::triggered, workspaceState.ui,
                             [=]
                             {
                                 if (graph == workspaceState.ui->graph())
                                     return;
                                 Object nextWorkspace{workspaceFor(graph)};
                                 for (const char* key : {"panels", "row", "column"})
                                     nextWorkspace[key] = workspaceState.projectState.activeWorkspace[key];
                                 workspaceState.editing.apply(nextWorkspace, true);
                             });
            workspaceUi.widgets.flows->insertAction(workspaceUi.widgets.workflowSeparator, item);
            workspaceUi.widgets.workflowActions << item;
        }
    }
    for (QAction* action : workspaceUi.widgets.workflowActions)
        action->setChecked(entries.value(action->data().toString()) == workspaceState.ui->graph());
}

void WorkspaceLayout::refresh()
{
    arrange();
    workspaceUi.widgets.canvas->update();
    const double scale{workspaceState.projectState.activeWorkspace["viewport"].toObject()["scale"].toDouble()};
    workspaceUi.widgets.zoomLabel->setText(QString::number(qRound(scale * 100)) + "%");
    workspaceUi.widgets.undoButton->setEnabled(!workspaceState.projectState.activeHistory.undoEntries.isEmpty());
    workspaceUi.widgets.redoButton->setEnabled(!workspaceState.projectState.activeHistory.redoEntries.isEmpty());
    workspaceUi.widgets.removeGraphAction->setEnabled(graphIds(workspaceState.projectState.project).size() > 1);
    refreshMenus();
    workspaceUi.componentsMenu.refreshComponents();
    QStringList issues{validate(workspaceState.ui->graph(), workspaceState.registry)};
    workspaceState.showIssue(issues.join("\n"));
    workspaceUi.use.refreshUse(issues);
    workspaceUi.widgets.runButton->setEnabled(!workspaceState.runState.cancelling &&
                                              (workspaceState.runState.running || issues.isEmpty()));
    workspaceUi.widgets.runButton->setText(workspaceState.runState.cancelling ? "Cancelling…"
                                           : workspaceState.runState.running  ? "Cancel pipeline"
                                                                              : "Run pipeline");
    workspaceUi.widgets.runButton->setAccessibleName(workspaceUi.widgets.runButton->text());
    workspaceUi.inspection.refreshInspector();
    workspaceUi.inspection.refreshRun();
}

// Open accepts a project, workspace or graph. Import accepts a graph and names it in the workflow library.
void WorkspaceLayout::openFile(bool any)
{
    QString path{QFileDialog::getOpenFileName(
        workspaceState.ui, any ? "Open project, workspace or graph" : "Import graph", {}, "JSON (*.json)")};
    workspaceState.files.open(path, any);
}

void WorkspaceLayout::exportFile(bool workspace)
{
    WorkspaceFiles::Export choice{workspaceState.files.exportChoice(workspace)};
    if (choice.askName)
    {
        bool ok{false};
        choice.name = QInputDialog::getText(workspaceState.ui, "Export graph JSON", "Workflow name", QLineEdit::Normal,
                                            choice.name, &ok)
                          .trimmed();
        if (!ok || choice.name.isEmpty())
            return;
    }
    QString path{QFileDialog::getSaveFileName(workspaceState.ui, workspace ? "Export workspace" : "Export graph",
                                              choice.name + (workspace ? ".workspace.json" : ".json"),
                                              "JSON (*.json)")};
    workspaceState.files.save(path, choice);
}

void WorkspaceLayout::saveProject()
{
    QString path{QFileDialog::getSaveFileName(workspaceState.ui, "Save project",
                                              workspaceState.projectState.project["id"].toString() + ".project.json",
                                              "JSON (*.json)")};
    workspaceState.files.saveProject(path);
}

void WorkspaceLayout::newGraph()
{
    QStringList ids{graphIds(workspaceState.projectState.project)};
    bool ok{false};
    QString id{QInputDialog::getText(
                   workspaceState.ui, "New graph", "Graph ID (letters, digits, '.', '_' and '-')", QLineEdit::Normal,
                   unusedId("graph", [&](const QString& candidate) { return ids.contains(candidate); }), &ok)
                   .trimmed()};
    if (!ok)
        return;
    // One node makes the graph valid at startup: the first registered step that needs
    // no input, so the graph can run as it is, or else the first step.
    Object graph{{"schemaVersion", 1}, {"id", id}, {"nodes", Array{}}, {"edges", Array{}}};
    Object starter;
    for (const Step& step : workspaceState.registry.steps())
    {
        const Object node{workspaceState.editing.stepNode(step.descriptor, graph)};
        if (node.isEmpty())
            continue;
        bool open{false};
        for (const QString& input : step.descriptor["inputs"].toObject().keys())
            open |= !step.descriptor["optional"].toArray().contains(input);
        if (starter.isEmpty() || !open)
            starter = node;
        if (!open)
            break;
    }
    if (starter.isEmpty())
    {
        workspaceState.refuse("Register a step with an algorithm before adding a graph.");
        return;
    }
    graph["nodes"] = Array{starter};
    workspaceState.editing.addGraph(graph);
}
} // namespace smartflow
