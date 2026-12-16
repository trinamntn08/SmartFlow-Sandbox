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
#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QScreen>
#include <QScrollArea>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStyleOptionButton>
#include <QStylePainter>
#include <QThread>
#include <QTimer>
#include <QToolButton>

namespace smartflow
{
using widget_helpers::bar;
using widget_helpers::button;
using widget_helpers::column;
using widget_helpers::emphasize;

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
            const std::function<void(int, int)> commit{change};
            commit(vertical ? position.x() : position.y(), 0);
        }
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        int key{event->key()};
        if (key == (vertical ? Qt::Key_Left : Qt::Key_Up))
        {
            const std::function<void(int, int)> commit{change};
            commit(0, -3);
        }
        else if (key == (vertical ? Qt::Key_Right : Qt::Key_Down))
        {
            const std::function<void(int, int)> commit{change};
            commit(0, 3);
        }
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter{this};
        const bool focused{hasFocus()};
        QColor grip{palette().color(focused ? QPalette::Highlight : QPalette::WindowText)};
        if (!focused)
            grip.setAlphaF(.65);
        painter.setPen(QPen(grip, focused ? 2 : 1));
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
        setFrameShape(QFrame::StyledPanel);
        setAutoFillBackground(true);
        setAttribute(Qt::WA_WindowPropagation);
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
            QString path{
                QFileDialog::getSaveFileName(&workspaceUi.editor, "Export run diagnostics", "run.json", "JSON (*.json)")};
            if (!path.isEmpty())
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
    buildDock(root);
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
    buildRunSettings(header);
    for (QWidget* control : QList<QWidget*>{file, workspaceUi.widgets.graphButton, workspaceUi.widgets.modeSelector,
                                            workspaceUi.widgets.runButton, workspaceUi.widgets.runSettingsButton})
        control->setMinimumHeight(32);
}

void WorkspaceLayout::buildRunSettings(QHBoxLayout* header)
{
    workspaceUi.widgets.runSettingsButton = new QPushButton("Run &settings");
    workspaceUi.widgets.runSettingsButton->setObjectName("runSettingsButton");
    workspaceUi.widgets.runSettingsButton->setAccessibleName("Run settings");
    workspaceUi.widgets.runSettingsButton->setToolTip("Execution mode, thread budget and live updates");
    workspaceUi.widgets.runSettingsButton->setCheckable(true);
    header->addWidget(workspaceUi.widgets.runSettingsButton);
    workspaceUi.widgets.runSettings = new RunSettingsPopup(&workspaceUi.editor, workspaceUi.widgets.runSettingsButton);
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
    workspaceUi.widgets.modeBox->setMinimumHeight(32);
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
    workspaceUi.widgets.threadBox->setMinimumHeight(32);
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
    QObject::connect(workspaceUi.widgets.runSettingsButton, &QPushButton::clicked, &workspaceUi.editor,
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
                         const QPointer<QComboBox> mode{workspaceUi.widgets.modeBox};
                         workspaceUi.widgets.runSettings->show();
                         if (mode)
                             mode->setFocus(Qt::PopupFocusReason);
                     });
    QObject::connect(workspaceUi.widgets.modeBox, &QComboBox::currentIndexChanged, &workspaceUi.editor,
                     [this](int index)
                     {
                         ExecutionOptions next{workspaceState.execution.options()};
                         next.mode = index == 1 ? ExecutionOptions::Parallel : ExecutionOptions::Sequential;
                         // Choosing Parallel with one thread would change nothing, so it starts with one per core.
                         if (index == 1 && next.maxThreads == 1)
                             next.maxThreads = qBound(1, QThread::idealThreadCount(), 64);
                         workspaceState.execution.setExecution(next);
                     });
    QObject::connect(workspaceUi.widgets.threadBox, &QSpinBox::valueChanged, &workspaceUi.editor,
                     [this](int count) {
                         workspaceState.execution.setExecution({workspaceState.execution.options().mode, count});
                     });
    QObject::connect(workspaceUi.widgets.liveBox, &QCheckBox::toggled, &workspaceUi.editor,
                     [this](bool on) { workspaceState.execution.setLive(on); });
    syncScheduling();
}

void WorkspaceLayout::syncScheduling()
{
    QSignalBlocker mode{workspaceUi.widgets.modeBox};
    QSignalBlocker threads{workspaceUi.widgets.threadBox};
    QSignalBlocker live{workspaceUi.widgets.liveBox};
    const ExecutionOptions options{workspaceState.execution.options()};
    const bool parallel{options.mode == ExecutionOptions::Parallel};
    workspaceUi.widgets.modeBox->setCurrentIndex(parallel ? 1 : 0);
    workspaceUi.widgets.threadBox->setValue(options.maxThreads);
    workspaceUi.widgets.threadBox->setEnabled(parallel);
    workspaceUi.widgets.threadLabel->setEnabled(parallel);
    workspaceUi.widgets.liveBox->setChecked(workspaceState.execution.liveUpdates());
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
        workspaceUi.widgets.defaultViewer->setTextFormat(Qt::PlainText);
        workspaceUi.widgets.defaultViewer->setWordWrap(true);
        workspaceUi.widgets.defaultViewer->setObjectName("resultValue");
        emphasize(*workspaceUi.widgets.defaultViewer);
    }
    workspaceUi.widgets.contents["viewer"] =
        workspaceUi.widgets.hostViewer ? workspaceUi.widgets.hostViewer : workspaceUi.widgets.defaultViewer;
    if (!workspaceUi.widgets.hostResults)
    {
        workspaceUi.widgets.defaultResults = new QLabel;
        workspaceUi.widgets.defaultResults->setAlignment(Qt::AlignTop);
        workspaceUi.widgets.defaultResults->setTextFormat(Qt::PlainText);
        workspaceUi.widgets.defaultResults->setMargin(14);
        workspaceUi.widgets.defaultResults->setWordWrap(true);
    }
    workspaceUi.widgets.contents["results"] =
        workspaceUi.widgets.hostResults ? workspaceUi.widgets.hostResults : workspaceUi.widgets.defaultResults;
    for (const QString& id : titles.keys())
    {
        auto frame{new QFrame(workspaceUi.widgets.dock)};
        frame->setObjectName("panel");
        frame->setFrameShape(QFrame::StyledPanel);
        QVBoxLayout* layout{column(frame)};
        auto top{new QWidget(frame)};
        top->setObjectName("panelHeader");
        auto row{new QHBoxLayout(top)};
        row->setContentsMargins(10, 3, 6, 3);
        QLabel* title{widget_helpers::plainLabel(titles[id], top)};
        title->setObjectName("panelTitle");
        title->setWordWrap(true);
        emphasize(*title);
        row->addWidget(title, 1);
        auto select{new QComboBox};
        select->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        select->setMinimumContentsLength(14);
        select->setMinimumWidth(84);
        select->setAccessibleName(titles[id] + " display");
        row->addWidget(select, 1);
        select->setObjectName("selector");
        auto close{new QToolButton(top)};
        close->setIcon(close->style()->standardIcon(QStyle::SP_TitleBarCloseButton, nullptr, close));
        close->setFocusPolicy(Qt::StrongFocus);
        close->setAccessibleName("Close " + titles[id] + " panel");
        close->setToolTip(close->accessibleName());
        close->setObjectName("close");
        row->addWidget(close);
        QObject::connect(close, &QToolButton::clicked, &workspaceUi.editor,
                         [=]
                         {
                             Object next{workspaceState.projectState.workspace()};
                             auto panels{next["panels"].toArray()};
                             if (panels.size() > 1)
                             {
                                 panels.removeAt(panels.toVariantList().indexOf(id));
                                 next["panels"] = panels;
                                 workspaceState.editing.apply(next);
                             }
                         });
        QObject::connect(select, &QComboBox::activated, &workspaceUi.editor,
                         [=](int index)
                         {
                             auto choice{select->itemData(index).toString()};
                             Object next{workspaceState.projectState.workspace()};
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
            double value{delta ? workspaceState.projectState.workspace()[key].toDouble() + delta
                               : 100. * pixel / qMax(1, space)};
            Object next{workspaceState.projectState.workspace()};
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
    workspaceUi.widgets.canvas->setView = [this](Object view) { workspaceState.editing.setView(view); };
    workspaceUi.widgets.canvas->add = [this](Object contract, QPointF position)
    { workspaceState.editing.add(contract, position); };
    workspaceUi.widgets.canvas->wire = [this](Object from, Object to, Object previous)
    { workspaceState.editing.connectPorts(from, to, previous); };
    workspaceUi.widgets.canvas->moveNode = [this](QString id, QPointF pt)
    {
        Object next{workspaceState.projectState.workspace()};
        auto positions{next["positions"].toObject()};
        positions[id] = Object{{"x", pt.x()}, {"y", pt.y()}};
        next["positions"] = positions;
        workspaceState.editing.apply(next, true);
    };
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
    int left{qRound((main - gap) * workspaceState.projectState.workspace()["column"].toDouble() / 100)};
    int top{qRound((h - gap) * workspaceState.projectState.workspace()["row"].toDouble() / 100)};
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
    if (shown.contains("gantt"))
        workspaceUi.gantt.refreshLayout();
}

void WorkspaceLayout::refreshPanels()
{
    const auto panels{workspaceState.projectState.workspace()["panels"].toArray()};
    const bool use{workspaceState.useMode()};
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
            QLabel* title{frame->findChild<QLabel*>("panelTitle")};
            QComboBox* box{frame->findChild<QComboBox*>("selector")};
            QToolButton* close{frame->findChild<QToolButton*>("close")};
            title->setVisible(use);
            box->setVisible(!use);
            close->setVisible(!use);
            box->clear();
            for (const QString& name : QStringList{"graph", "viewer", "gantt", "inspector", "results"})
                box->addItem(titles[name], name);
            for (const QString& name : titles.keys())
                if (!panels.contains(name))
                    box->addItem("Add " + titles[name] + " panel", "+" + name);
            box->setCurrentIndex(box->findData(id));
            close->setEnabled(panels.size() > 1);
        }
        workspaceUi.widgets.dock->setVisible(!shown.isEmpty());
    }
    layoutDock();
}

void WorkspaceLayout::refreshMenus()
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
        workspaceUi.widgets.graphChoices->clear();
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
                                 const bool active{graph == workspaceState.graph()};
                                 item->setChecked(active);
                                 if (active)
                                     return;
                                 Object nextWorkspace{workspaceFor(graph)};
                                 for (const char* key : {"panels", "row", "column"})
                                     nextWorkspace[key] = workspaceState.projectState.workspace()[key];
                                 workspaceState.editing.load(nextWorkspace);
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
