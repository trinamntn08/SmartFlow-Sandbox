#include "workspaceLayout.h"
#include "../workspaceState.h"
#include "canvasWidget.h"
#include "widgetHelpers.h"
#include <smartflow/workflowData.h>
#include <smartflow/graph.h>
#include <smartflow/workflowProject.h>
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
            auto position{mapToParent(event->position().toPoint())};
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
        auto center{rect().center()};
        auto offset{vertical ? QPoint(0, 8) : QPoint(8, 0)};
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

static QHBoxLayout* bar(QVBoxLayout* parent)
{
    auto row{new QHBoxLayout};
    row->setContentsMargins(8, 6, 8, 6);
    row->setSpacing(6);
    parent->addLayout(row);
    return row;
}

// The active graph stays readable without giving a long saved ID the whole toolbar.
class GraphMenuButton final : public QPushButton
{
  public:
    QSize sizeHint() const override
    {
        auto hint{QPushButton::sizeHint()};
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

WorkspaceLayout::WorkspaceLayout(WorkspaceState& workspaceState) : workspaceState(workspaceState) {}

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
    auto root{column(workspaceState.ui, 8)};
    root->setSpacing(8);
    buildHeader(root);
    workspaceState.widgets.banner = new QLabel;
    workspaceState.widgets.banner->setWordWrap(true);
    workspaceState.widgets.banner->setObjectName("banner");
    root->addWidget(workspaceState.widgets.banner);
    workspaceState.widgets.banner->hide();
    workspaceState.widgets.files->addAction("Open…", workspaceState.ui, [this] { workspaceState.files.open(true); });
    workspaceState.widgets.files->addAction("Save project…", workspaceState.ui,
                                            [this] { workspaceState.files.saveProject(); });
    workspaceState.widgets.files->addAction("Export workspace JSON (v1)…", workspaceState.ui,
                                            [this] { workspaceState.files.save(true); });
    auto diagnostics{workspaceState.widgets.files->addAction(
        "Export diagnostics…", workspaceState.ui,
        [this]
        {
            auto path{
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
        workspaceState.widgets.files, &QMenu::aboutToShow, workspaceState.ui,
        [=]
        { diagnostics->setEnabled(!workspaceState.runState.running && !workspaceState.runState.report.isEmpty()); });
    const auto initialIssue{workspaceState.files.restoreFiles()};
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
    workspaceState.widgets.announcedUse = workspaceState.ui->useMode(); // the initial mode is not a change
    workspaceState.constructing = false;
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
        for (auto pt : {QPoint(9, 11), QPoint(9, 22), QPoint(22, 18)})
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
    workspaceState.widgets.modeSelector = new QComboBox;
    workspaceState.widgets.modeSelector->setObjectName("modeSelector");
    workspaceState.widgets.modeSelector->setAccessibleName("Mode");
    workspaceState.widgets.modeSelector->setToolTip("Build edits the graph. Use shows one component of it as a tool.");
    workspaceState.widgets.modeSelector->addItems({"Build", "Use"});
    // A choice made through the API or an assistive tool counts like one made by hand.
    QObject::connect(workspaceState.widgets.modeSelector, &QComboBox::currentIndexChanged, workspaceState.ui,
                     [this](int index) { workspaceState.ui->setUseMode(index == 1); });
    auto file{new QPushButton("&File")};
    file->setObjectName("fileButton");
    file->setAccessibleName("File");
    workspaceState.widgets.files = new QMenu(file);
    file->setMenu(workspaceState.widgets.files);
    header->addWidget(file);
    workspaceState.widgets.graphButton = new GraphMenuButton;
    workspaceState.widgets.graphButton->setObjectName("graphButton");
    workspaceState.widgets.graphButton->setAccessibleName("Graph");
    workspaceState.widgets.graphButton->setMinimumWidth(144);
    workspaceState.widgets.graphButton->setMaximumWidth(280);
    workspaceState.widgets.graphs = new QMenu(workspaceState.widgets.graphButton);
    workspaceState.widgets.graphs->setObjectName("graphMenu");
    workspaceState.widgets.graphButton->setMenu(workspaceState.widgets.graphs);
    header->addWidget(workspaceState.widgets.graphButton);
    workspaceState.widgets.graphChoices = workspaceState.widgets.graphs->addMenu("Switch graph");
    workspaceState.widgets.graphChoices->setObjectName("graphChoices");
    workspaceState.widgets.graphGroup = new QActionGroup(workspaceState.widgets.graphChoices);
    workspaceState.widgets.graphs->addSeparator();
    workspaceState.widgets.newGraphAction =
        workspaceState.widgets.graphs->addAction("New graph…", workspaceState.ui, [this] { newGraph(); });
    workspaceState.widgets.removeGraphAction = workspaceState.widgets.graphs->addAction(
        "Remove graph", workspaceState.ui,
        [this]
        {
            auto id{activeGraph(workspaceState.projectState.project)};
            auto answer{
                QMessageBox::question(workspaceState.ui, "Remove graph",
                                      QString("Remove the graph %1 from this project? This cannot be undone.").arg(id),
                                      QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel)};
            if (answer == QMessageBox::Yes)
                workspaceState.editing.removeGraph(id);
        });
    workspaceState.widgets.graphs->addSeparator();
    workspaceState.widgets.flows = workspaceState.widgets.graphs->addMenu("Workflows");
    workspaceState.widgets.flows->setObjectName("workflowMenu");
    workspaceState.widgets.workflowSeparator = workspaceState.widgets.flows->addSeparator();
    workspaceState.widgets.flows->addAction("Import graph JSON…", workspaceState.ui,
                                            [this] { workspaceState.files.open(false); });
    workspaceState.widgets.flows->addAction("Export graph JSON…", workspaceState.ui,
                                            [this] { workspaceState.files.save(false); });
    workspaceState.componentsMenu.buildComponents();
    header->addSpacing(8);
    header->addWidget(workspaceState.widgets.modeSelector);
    header->addStretch(1);
    workspaceState.widgets.status = new QLabel;
    workspaceState.widgets.status->setObjectName("status");
    workspaceState.widgets.status->setMaximumWidth(200);
    workspaceState.widgets.status->setMinimumWidth(0);
    workspaceState.widgets.status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    header->addWidget(workspaceState.widgets.status, 1);
    header->addSpacing(8);
    workspaceState.widgets.runButton = button(header, "Run pipeline",
                                              [this]
                                              {
                                                  if (workspaceState.runState.running)
                                                      workspaceState.ui->cancel();
                                                  else
                                                      workspaceState.ui->start();
                                              });
    workspaceState.widgets.runButton->setObjectName("run");
    workspaceState.widgets.runButton->setAccessibleName("Run pipeline");
    buildRunSettings(header);
    for (auto control : headerWidget->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly))
        if (qobject_cast<QPushButton*>(control) || qobject_cast<QComboBox*>(control))
            control->setFixedHeight(32);
}

void WorkspaceLayout::buildRunSettings(QHBoxLayout* header)
{
    workspaceState.widgets.runSettingsButton = new QPushButton("Run &settings");
    workspaceState.widgets.runSettingsButton->setObjectName("runSettingsButton");
    workspaceState.widgets.runSettingsButton->setAccessibleName("Run settings");
    workspaceState.widgets.runSettingsButton->setToolTip("Execution mode, thread budget and live updates");
    workspaceState.widgets.runSettingsButton->setCheckable(true);
    header->addWidget(workspaceState.widgets.runSettingsButton);
    workspaceState.widgets.runSettings =
        new RunSettingsPopup(workspaceState.ui, workspaceState.widgets.runSettingsButton);
    auto settings{new QFormLayout(workspaceState.widgets.runSettings)};
    settings->setContentsMargins(16, 16, 16, 16);
    settings->setHorizontalSpacing(12);
    settings->setVerticalSpacing(12);
    settings->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    workspaceState.widgets.modeBox = new QComboBox;
    workspaceState.widgets.modeBox->setObjectName("executionMode");
    workspaceState.widgets.modeBox->setAccessibleName("Execution mode");
    workspaceState.widgets.modeBox->setToolTip(
        "Sequential runs one step at a time. Parallel runs every ready step that fits "
        "the thread budget. Changing this cancels the current run.");
    workspaceState.widgets.modeBox->addItems({"Sequential", "Parallel"});
    workspaceState.widgets.modeBox->setFixedHeight(32);
    auto executionLabel{new QLabel("&Execution")};
    executionLabel->setBuddy(workspaceState.widgets.modeBox);
    settings->addRow(executionLabel, workspaceState.widgets.modeBox);
    workspaceState.widgets.threadLabel = new QLabel("&Threads");
    workspaceState.widgets.threadLabel->setObjectName("threadLabel");
    workspaceState.widgets.threadBox = new QSpinBox;
    workspaceState.widgets.threadBox->setObjectName("threadCount");
    workspaceState.widgets.threadBox->setAccessibleName("Threads");
    workspaceState.widgets.threadBox->setToolTip("Threads shared by the steps running at once in Parallel mode (1–64). "
                                                 "Changing this cancels the current run.");
    workspaceState.widgets.threadBox->setRange(1, 64);
    workspaceState.widgets.threadBox->setKeyboardTracking(false); // a typed number applies once, not per digit
    workspaceState.widgets.threadBox->setFixedHeight(32);
    workspaceState.widgets.threadLabel->setBuddy(workspaceState.widgets.threadBox);
    settings->addRow(workspaceState.widgets.threadLabel, workspaceState.widgets.threadBox);
    workspaceState.widgets.liveBox = new QCheckBox("&Live updates");
    workspaceState.widgets.liveBox->setObjectName("liveUpdates");
    workspaceState.widgets.liveBox->setToolTip("Run the pipeline again after each change to the graph or its inputs.");
    workspaceState.widgets.liveBox->setAccessibleName("Live updates");
    workspaceState.widgets.liveBox->setMinimumHeight(32);
    settings->addRow(workspaceState.widgets.liveBox);
    QWidget::setTabOrder(workspaceState.widgets.modeBox, workspaceState.widgets.threadBox);
    QWidget::setTabOrder(workspaceState.widgets.threadBox, workspaceState.widgets.liveBox);
    QObject::connect(
        workspaceState.widgets.runSettingsButton, &QPushButton::clicked, workspaceState.ui,
        [this]
        {
            if (!workspaceState.widgets.runSettingsButton->isChecked())
            {
                workspaceState.widgets.runSettings->hide();
                return;
            }
            workspaceState.widgets.runSettings->adjustSize();
            auto point{workspaceState.widgets.runSettingsButton->mapToGlobal(
                QPoint(workspaceState.widgets.runSettingsButton->width() - workspaceState.widgets.runSettings->width(),
                       workspaceState.widgets.runSettingsButton->height() + 4))};
            const auto available{workspaceState.widgets.runSettingsButton->screen()->availableGeometry()};
            point.setX(
                qBound(available.left(), point.x(),
                       qMax(available.left(), available.right() - workspaceState.widgets.runSettings->width() + 1)));
            point.setY(
                qBound(available.top(), point.y(),
                       qMax(available.top(), available.bottom() - workspaceState.widgets.runSettings->height() + 1)));
            workspaceState.widgets.runSettings->move(point);
            workspaceState.widgets.runSettings->show();
            workspaceState.widgets.modeBox->setFocus(Qt::PopupFocusReason);
        });
    QObject::connect(workspaceState.widgets.modeBox, &QComboBox::currentIndexChanged, workspaceState.ui,
                     [this](int index)
                     {
                         auto next{workspaceState.runState.execution};
                         next.mode = index == 1 ? ExecutionOptions::Parallel : ExecutionOptions::Sequential;
                         // Choosing Parallel with one thread would change nothing, so it starts with one per core.
                         if (index == 1 && next.maxThreads == 1)
                             next.maxThreads = qBound(1, QThread::idealThreadCount(), 64);
                         workspaceState.execution.setExecution(next);
                     });
    QObject::connect(workspaceState.widgets.threadBox, &QSpinBox::valueChanged, workspaceState.ui,
                     [this](int count) {
                         workspaceState.execution.setExecution({workspaceState.runState.execution.mode, count});
                     });
    QObject::connect(workspaceState.widgets.liveBox, &QCheckBox::toggled, workspaceState.ui,
                     [this](bool on) { workspaceState.execution.setLive(on); });
    workspaceState.execution.setupLiveTimer();
    syncScheduling();
}

void WorkspaceLayout::syncScheduling()
{
    QSignalBlocker mode{workspaceState.widgets.modeBox};
    QSignalBlocker threads{workspaceState.widgets.threadBox};
    QSignalBlocker live{workspaceState.widgets.liveBox};
    bool parallel{workspaceState.runState.execution.mode == ExecutionOptions::Parallel};
    workspaceState.widgets.modeBox->setCurrentIndex(parallel ? 1 : 0);
    workspaceState.widgets.threadBox->setValue(workspaceState.runState.execution.maxThreads);
    workspaceState.widgets.threadBox->setEnabled(parallel);
    workspaceState.widgets.threadLabel->setEnabled(parallel);
    workspaceState.widgets.liveBox->setChecked(workspaceState.runState.liveUpdates);
}

void WorkspaceLayout::buildDock(QVBoxLayout* root)
{
    workspaceState.widgets.titles = {{"graph", "Pipeline graph"},
                                     {"viewer", workspaceState.widgets.viewerTitle},
                                     {"inspector", "Step inspector"},
                                     {"gantt", "Execution Gantt"},
                                     {"results", "Results"}};
    auto area{new DockArea};
    workspaceState.widgets.dock = area;
    // The Use panel stands to the left of the panels and is hidden in Build mode.
    auto middle{new QHBoxLayout};
    middle->setContentsMargins(0, 0, 0, 0);
    middle->setSpacing(7);
    root->addLayout(middle, 1);
    middle->addWidget(workspaceState.widgets.dock, 2);
    workspaceState.use.buildUse(middle);
    buildGraph();
    workspaceState.gantt.buildGantt();
    workspaceState.widgets.inspector = new QScrollArea;
    workspaceState.widgets.inspector->setFrameShape(QFrame::NoFrame);
    workspaceState.widgets.inspector->setWidgetResizable(true);
    workspaceState.widgets.contents["inspector"] = workspaceState.widgets.inspector;
    if (!workspaceState.widgets.hostViewer)
    {
        workspaceState.widgets.defaultViewer = new QLabel;
        workspaceState.widgets.defaultViewer->setAlignment(Qt::AlignCenter);
        workspaceState.widgets.defaultViewer->setWordWrap(true);
        workspaceState.widgets.defaultViewer->setObjectName("resultValue");
    }
    workspaceState.widgets.contents["viewer"] =
        workspaceState.widgets.hostViewer ? workspaceState.widgets.hostViewer : workspaceState.widgets.defaultViewer;
    if (!workspaceState.widgets.hostResults)
    {
        workspaceState.widgets.defaultResults = new QLabel;
        workspaceState.widgets.defaultResults->setAlignment(Qt::AlignTop);
        workspaceState.widgets.defaultResults->setMargin(14);
        workspaceState.widgets.defaultResults->setWordWrap(true);
    }
    workspaceState.widgets.contents["results"] =
        workspaceState.widgets.hostResults ? workspaceState.widgets.hostResults : workspaceState.widgets.defaultResults;
    for (auto id : workspaceState.widgets.titles.keys())
    {
        auto frame{new QFrame(workspaceState.widgets.dock)};
        frame->setObjectName("panel");
        auto layout{column(frame, 1)};
        auto top{new QWidget};
        top->setObjectName("panelHeader");
        auto row{new QHBoxLayout(top)};
        row->setContentsMargins(10, 3, 6, 3);
        row->addWidget(new QLabel(workspaceState.widgets.titles[id]), 1);
        auto select{new QComboBox};
        select->setAccessibleName(workspaceState.widgets.titles[id] + " display");
        row->addWidget(select);
        select->setObjectName("selector");
        auto close{button(row, QString::fromUtf8("×"),
                          [=]
                          {
                              auto next{workspaceState.projectState.activeWorkspace};
                              auto panels{next["panels"].toArray()};
                              if (panels.size() > 1)
                              {
                                  panels.removeAt(panels.toVariantList().indexOf(id));
                                  next["panels"] = panels;
                                  workspaceState.editing.apply(next);
                              }
                          })};
        close->setAccessibleName("Close " + workspaceState.widgets.titles[id] + " panel");
        close->setObjectName("close");
        QObject::connect(select, &QComboBox::activated, workspaceState.ui,
                         [=](int index)
                         {
                             auto choice{select->itemData(index).toString()};
                             auto next{workspaceState.projectState.activeWorkspace};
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
        layout->addWidget(workspaceState.widgets.contents[id], 1);
        workspaceState.widgets.frames[id] = frame;
    }
    for (bool vertical : {true, false})
    {
        auto divider{new Divider(workspaceState.widgets.dock, vertical)};
        workspaceState.widgets.handles.append(divider);
        divider->change = [=](int pixel, int delta)
        {
            int space{vertical ? workspaceState.widgets.dock->width() : workspaceState.widgets.dock->height()};
            if (vertical && workspaceState.widgets.shown.size() == 5)
                space -= qBound(180, int(space * .21), 368) + 7;
            QString key{vertical ? "column" : "row"};
            auto value{delta ? workspaceState.projectState.activeWorkspace[key].toDouble() + delta
                             : 100. * pixel / qMax(1, space)};
            auto next{workspaceState.projectState.activeWorkspace};
            next[key] = qBound(vertical ? 27. : 30., value, vertical ? 73. : 75.);
            workspaceState.editing.apply(next);
        };
    }
    area->changed = [this] { layoutDock(); };
}

void WorkspaceLayout::buildGraph()
{
    workspaceState.widgets.graphPanel = new QWidget;
    auto layout{column(workspaceState.widgets.graphPanel)};
    auto tools{bar(layout)};
    workspaceState.widgets.choices = new QComboBox;
    workspaceState.widgets.choices->addItem("Choose a step");
    for (auto step : workspaceState.registry.steps())
        workspaceState.widgets.choices->addItem(step.descriptor["title"].toString(), step.descriptor);
    tools->addWidget(workspaceState.widgets.choices, 1);
    auto addButton{button(tools, "Add node",
                          [this]
                          {
                              const auto pos{workspaceState.projectState.activeWorkspace.value("positions").toObject()};
                              const QString selection{
                                  workspaceState.projectState.activeWorkspace.value("selection").toString()};
                              const auto origin{pos[selection].toObject()};
                              QPointF position{origin["x"].toDouble(16), origin["y"].toDouble(20) + 156};
                              workspaceState.editing.add(workspaceState.widgets.choices->currentData().toJsonObject(),
                                                         freeSpot(pos, position));
                          })};
    addButton->setEnabled(false);
    QObject::connect(workspaceState.widgets.choices, &QComboBox::currentIndexChanged, workspaceState.ui,
                     [=](int i) { addButton->setEnabled(i > 0); });
    workspaceState.widgets.undoButton = button(tools, "Undo", [this] { workspaceState.ui->undo(); });
    workspaceState.widgets.redoButton = button(tools, "Redo", [this] { workspaceState.ui->redo(); });
    workspaceState.widgets.canvas =
        new CanvasWidget(workspaceState.registry, workspaceState.projectState.activeWorkspace);
    layout->addWidget(workspaceState.widgets.canvas, 1);
    workspaceState.widgets.canvas->select = [this](QString id) { workspaceState.editing.select(id); };
    workspaceState.widgets.canvas->remove = [this](QString id) { workspaceState.editing.erase(id); };
    workspaceState.widgets.canvas->message = [this](QString message) { workspaceState.showIssue(message); };
    workspaceState.widgets.canvas->setView = [this](Object view) { workspaceState.editing.setView(view); };
    workspaceState.widgets.canvas->add = [this](Object contract, QPointF position)
    { workspaceState.editing.add(contract, position); };
    workspaceState.widgets.canvas->wire = [this](Object from, Object to, Object previous)
    { workspaceState.editing.connectPorts(from, to, previous); };
    workspaceState.widgets.canvas->moveNode = [this](QString id, QPointF pt)
    {
        auto next{workspaceState.projectState.activeWorkspace};
        auto positions{next["positions"].toObject()};
        positions[id] = Object{{"x", pt.x()}, {"y", pt.y()}};
        next["positions"] = positions;
        workspaceState.editing.apply(next, true);
    };
    auto toolsOverlay{new QWidget(workspaceState.widgets.canvas)};
    auto bottom{new QHBoxLayout(toolsOverlay)};
    bottom->setContentsMargins(0, 0, 0, 0);
    bottom->setSpacing(4);
    workspaceState.widgets.canvas->viewTools = toolsOverlay;
    button(bottom, "−",
           [this] { workspaceState.widgets.canvas->zoom(1 / 1.2, workspaceState.widgets.canvas->rect().center()); });
    workspaceState.widgets.zoomLabel = new QLabel;
    bottom->addWidget(workspaceState.widgets.zoomLabel);
    button(bottom, "+",
           [this] { workspaceState.widgets.canvas->zoom(1.2, workspaceState.widgets.canvas->rect().center()); });
    button(bottom, "Fit graph", [this] { workspaceState.widgets.canvas->fit(); });
    workspaceState.widgets.contents["graph"] = workspaceState.widgets.graphPanel;
}

void WorkspaceLayout::layoutDock()
{
    int count{static_cast<int>(workspaceState.widgets.shown.size())};
    if (!count)
        return;
    int w{workspaceState.widgets.dock->width()};
    int h{workspaceState.widgets.dock->height()};
    int gap{7};
    int side{count == 5 ? qBound(180, int(w * .21), 368) : 0};
    int main{w - (side ? side + gap : 0)};
    int left{qRound((main - gap) * workspaceState.projectState.activeWorkspace["column"].toDouble() / 100)};
    int top{qRound((h - gap) * workspaceState.projectState.activeWorkspace["row"].toDouble() / 100)};
    auto put{[&](int i, int x, int y, int width, int height)
             {
                 if (i < count)
                     workspaceState.widgets.frames[workspaceState.widgets.shown[i].toString()]->setGeometry(
                         x, y, qMax(1, width), qMax(1, height));
             }};
    put(0, 0, 0, count == 1 ? w : left, count <= 2 ? h : top);
    put(1, left + gap, 0, main - left - gap, count <= 2 ? h : top);
    put(2, 0, top + gap, count == 3 ? main : left, h - top - gap);
    put(3, left + gap, top + gap, main - left - gap, h - top - gap);
    put(4, main + gap, 0, side, h);
    workspaceState.widgets.handles[0]->setVisible(count >= 2);
    workspaceState.widgets.handles[0]->setGeometry(left, 0, gap, count == 3 ? top : h);
    workspaceState.widgets.handles[1]->setVisible(count >= 3);
    workspaceState.widgets.handles[1]->setGeometry(0, top, main, gap);
}

void WorkspaceLayout::arrange()
{
    const auto panels{workspaceState.projectState.activeWorkspace["panels"].toArray()};
    const bool use{workspaceState.ui->useMode()};
    if (panels != workspaceState.widgets.arranged || use != workspaceState.widgets.arrangedUse)
    {
        workspaceState.widgets.arranged = panels;
        workspaceState.widgets.arrangedUse = use;
        // Use mode keeps the panels that show a result, without the controls that rearrange them.
        workspaceState.widgets.shown = {};
        for (auto panel : panels)
            if (!use || panel == "viewer" || panel == "results")
                workspaceState.widgets.shown.append(panel);
        for (auto id : workspaceState.widgets.frames.keys())
        {
            auto frame{workspaceState.widgets.frames[id]};
            frame->setVisible(workspaceState.widgets.shown.contains(id));
            auto box{frame->findChild<QComboBox*>("selector")};
            box->setVisible(!use);
            frame->findChild<QPushButton*>("close")->setVisible(!use);
            box->clear();
            for (auto name : QStringList{"graph", "viewer", "gantt", "inspector", "results"})
                box->addItem(workspaceState.widgets.titles[name], name);
            for (auto name : workspaceState.widgets.titles.keys())
                if (!panels.contains(name))
                    box->addItem("Add " + workspaceState.widgets.titles[name] + " panel", "+" + name);
            box->setCurrentIndex(box->findData(id));
            frame->findChild<QPushButton*>("close")->setEnabled(panels.size() > 1);
        }
        workspaceState.widgets.dock->setVisible(!workspaceState.widgets.shown.isEmpty());
    }
    layoutDock();
}

void WorkspaceLayout::refreshMenus()
{
    const auto activeId{activeGraph(workspaceState.projectState.project)};
    const auto ids{graphIds(workspaceState.projectState.project)};
    QStringList listed;
    for (auto action : workspaceState.widgets.graphChoices->actions())
        listed << action->data().toString();
    // Keep an activated action alive until QMenu finishes closing its menu chain.
    if (listed != ids)
    {
        workspaceState.widgets.graphChoices->clear();
        for (const auto& id : ids)
        {
            auto action{workspaceState.widgets.graphChoices->addAction(
                id, workspaceState.ui, [this, id] { workspaceState.editing.activate(id); })};
            action->setData(id);
            action->setCheckable(true);
            workspaceState.widgets.graphGroup->addAction(action);
        }
    }
    for (auto action : workspaceState.widgets.graphChoices->actions())
        action->setChecked(action->data().toString() == activeId);
    workspaceState.widgets.graphButton->setText("&Graph · " + activeId);
    workspaceState.widgets.graphButton->setAccessibleDescription("Active graph: " + activeId);
    workspaceState.widgets.graphButton->setToolTip("Active graph: " + activeId);
    const bool build{!workspaceState.ui->useMode()};
    workspaceState.widgets.newGraphAction->setVisible(build);
    workspaceState.widgets.removeGraphAction->setVisible(build);
    workspaceState.widgets.flows->menuAction()->setVisible(build);
    workspaceState.widgets.componentMenu->menuAction()->setVisible(build);
    auto entries{workspaceState.presets};
    for (auto i{workspaceState.library.begin()}; i != workspaceState.library.end(); ++i)
        entries[i.key()] = i.value();
    if (entries != workspaceState.widgets.workflowsShown)
    {
        workspaceState.widgets.workflowsShown = entries;
        for (auto action : workspaceState.widgets.workflowActions)
        {
            workspaceState.widgets.flows->removeAction(action);
            action->deleteLater(); // a saved/imported workflow may be refreshing its own menu
        }
        workspaceState.widgets.workflowActions.clear();
        for (auto name : entries.keys())
        {
            const auto graph{entries[name]};
            auto item{new QAction(name, workspaceState.widgets.flows)};
            item->setData(name);
            item->setCheckable(true);
            QObject::connect(item, &QAction::triggered, workspaceState.ui,
                             [=]
                             {
                                 if (graph == workspaceState.ui->graph())
                                     return;
                                 auto nextWorkspace{workspaceFor(graph)};
                                 for (auto key : {"panels", "row", "column"})
                                     nextWorkspace[key] = workspaceState.projectState.activeWorkspace[key];
                                 workspaceState.editing.apply(nextWorkspace, true);
                             });
            workspaceState.widgets.flows->insertAction(workspaceState.widgets.workflowSeparator, item);
            workspaceState.widgets.workflowActions << item;
        }
    }
    for (auto action : workspaceState.widgets.workflowActions)
        action->setChecked(entries.value(action->data().toString()) == workspaceState.ui->graph());
}

void WorkspaceLayout::refresh()
{
    arrange();
    workspaceState.widgets.canvas->update();
    const double scale{workspaceState.projectState.activeWorkspace["viewport"].toObject()["scale"].toDouble()};
    workspaceState.widgets.zoomLabel->setText(QString::number(qRound(scale * 100)) + "%");
    workspaceState.widgets.undoButton->setEnabled(!workspaceState.projectState.activeHistory.undoEntries.isEmpty());
    workspaceState.widgets.redoButton->setEnabled(!workspaceState.projectState.activeHistory.redoEntries.isEmpty());
    workspaceState.widgets.removeGraphAction->setEnabled(graphIds(workspaceState.projectState.project).size() > 1);
    refreshMenus();
    workspaceState.componentsMenu.refreshComponents();
    auto issues{validate(workspaceState.ui->graph(), workspaceState.registry)};
    workspaceState.showIssue(issues.join("\n"));
    workspaceState.use.refreshUse(issues);
    workspaceState.widgets.runButton->setEnabled(!workspaceState.runState.cancelling &&
                                                 (workspaceState.runState.running || issues.isEmpty()));
    workspaceState.widgets.runButton->setText(workspaceState.runState.cancelling ? "Cancelling…"
                                              : workspaceState.runState.running  ? "Cancel pipeline"
                                                                                 : "Run pipeline");
    workspaceState.widgets.runButton->setAccessibleName(workspaceState.widgets.runButton->text());
    workspaceState.inspection.refreshInspector();
    workspaceState.inspection.refreshRun();
}

void WorkspaceLayout::newGraph()
{
    auto ids{graphIds(workspaceState.projectState.project)};
    bool ok{false};
    auto id{QInputDialog::getText(
                workspaceState.ui, "New graph", "Graph ID (letters, digits, '.', '_' and '-')", QLineEdit::Normal,
                unusedId("graph", [&](const QString& candidate) { return ids.contains(candidate); }), &ok)
                .trimmed()};
    if (!ok)
        return;
    // One node makes the graph valid at startup: the first registered step that needs
    // no input, so the graph can run as it is, or else the first step.
    Object graph{{"schemaVersion", 1}, {"id", id}, {"nodes", Array{}}, {"edges", Array{}}};
    Object starter;
    for (const auto& step : workspaceState.registry.steps())
    {
        const auto node{workspaceState.editing.stepNode(step.descriptor, graph)};
        if (node.isEmpty())
            continue;
        bool open{false};
        for (auto input : step.descriptor["inputs"].toObject().keys())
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
