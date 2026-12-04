#include "workspace.h"
#include "canvas.h"
#include "workspaceWidgets.h"
#include <smartflow/document.h>
#include <smartflow/graph.h>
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
using workspace_widgets::button;
using workspace_widgets::column;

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

void Editor::State::build()
{
    ui->setObjectName("SmartFlowEditor");
    ui->setStyleSheet(R"(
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
    auto root{column(ui, 8)};
    root->setSpacing(8);
    buildHeader(root);
    banner = new QLabel;
    banner->setWordWrap(true);
    banner->setObjectName("banner");
    root->addWidget(banner);
    banner->hide();
    files->addAction("Open…", ui, [this] { open(true); });
    files->addAction("Save project…", ui, [this] { saveProject(); });
    files->addAction("Export workspace JSON (v1)…", ui, [this] { save(true); });
    auto diagnostics{files->addAction("Export diagnostics…", ui,
                                      [this]
                                      {
                                          auto path{QFileDialog::getSaveFileName(ui, "Export run diagnostics",
                                                                                 "run.json", "JSON (*.json)")};
                                          if (!path.isEmpty())
                                              try
                                              {
                                                  writeFile(path, run);
                                              }
                                              catch (const std::exception& e)
                                              {
                                                  showIssue(e.what());
                                              }
                                      })};
    QObject::connect(files, &QMenu::aboutToShow, ui, [=] { diagnostics->setEnabled(!running && !run.isEmpty()); });
    const auto initialIssue{restoreFiles()};
    buildDock(root);
    // Focused text fields handle undo locally; otherwise the graph history handles it.
    auto shortcut{[this](QKeySequence key, auto action)
                  {
                      auto keyShortcut{new QShortcut(key, ui)};
                      keyShortcut->setContext(Qt::WidgetWithChildrenShortcut);
                      QObject::connect(keyShortcut, &QShortcut::activated, ui,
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
    shortcut(QKeySequence::Undo, [this] { ui->undo(); });
    shortcut(QKeySequence::Redo, [this] { ui->redo(); });
    announcedUse = ui->useMode(); // the mode a document opens in is not a change
    constructing = false;
    refresh();
    if (!initialIssue.isEmpty())
        showIssue(initialIssue);
    if (options.liveUpdates)
        scheduleLive();
}

void Editor::State::buildHeader(QVBoxLayout* root)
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
    modeSelector = new QComboBox;
    modeSelector->setObjectName("modeSelector");
    modeSelector->setAccessibleName("Mode");
    modeSelector->setToolTip("Build edits the graph. Use shows one component of it as a tool.");
    modeSelector->addItems({"Build", "Use"});
    // A choice made through the API or an assistive tool counts like one made by hand.
    QObject::connect(modeSelector, &QComboBox::currentIndexChanged, ui,
                     [this](int index) { ui->setUseMode(index == 1); });
    auto file{new QPushButton("&File")};
    file->setObjectName("fileButton");
    file->setAccessibleName("File");
    files = new QMenu(file);
    file->setMenu(files);
    header->addWidget(file);
    graphButton = new GraphMenuButton;
    graphButton->setObjectName("graphButton");
    graphButton->setAccessibleName("Graph");
    graphButton->setMinimumWidth(144);
    graphButton->setMaximumWidth(280);
    graphs = new QMenu(graphButton);
    graphs->setObjectName("graphMenu");
    graphButton->setMenu(graphs);
    header->addWidget(graphButton);
    graphChoices = graphs->addMenu("Switch graph");
    graphChoices->setObjectName("graphChoices");
    graphGroup = new QActionGroup(graphChoices);
    graphs->addSeparator();
    newGraphAction = graphs->addAction("New graph…", ui, [this] { newGraph(); });
    removeGraphAction = graphs->addAction(
        "Remove graph", ui,
        [this]
        {
            auto id{activeGraph(project)};
            auto answer{QMessageBox::question(
                ui, "Remove graph", QString("Remove the graph %1 from this project? This cannot be undone.").arg(id),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel)};
            if (answer == QMessageBox::Yes)
                removeGraph(id);
        });
    graphs->addSeparator();
    flows = graphs->addMenu("Workflows");
    flows->setObjectName("workflowMenu");
    workflowSeparator = flows->addSeparator();
    flows->addAction("Import graph JSON…", ui, [this] { open(false); });
    flows->addAction("Export graph JSON…", ui, [this] { save(false); });
    buildComponents();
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
                           if (running)
                               ui->cancel();
                           else
                               ui->start();
                       });
    runButton->setObjectName("run");
    runButton->setAccessibleName("Run pipeline");
    buildRunSettings(header);
    for (auto control : headerWidget->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly))
        if (qobject_cast<QPushButton*>(control) || qobject_cast<QComboBox*>(control))
            control->setFixedHeight(32);
}

void Editor::State::buildRunSettings(QHBoxLayout* header)
{
    runSettingsButton = new QPushButton("Run &settings");
    runSettingsButton->setObjectName("runSettingsButton");
    runSettingsButton->setAccessibleName("Run settings");
    runSettingsButton->setToolTip("Execution mode, thread budget and live updates");
    runSettingsButton->setCheckable(true);
    header->addWidget(runSettingsButton);
    runSettings = new RunSettingsPopup(ui, runSettingsButton);
    auto settings{new QFormLayout(runSettings)};
    settings->setContentsMargins(16, 16, 16, 16);
    settings->setHorizontalSpacing(12);
    settings->setVerticalSpacing(12);
    settings->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    modeBox = new QComboBox;
    modeBox->setObjectName("executionMode");
    modeBox->setAccessibleName("Execution mode");
    modeBox->setToolTip("Sequential runs one step at a time. Parallel runs every ready step that fits "
                        "the thread budget. Changing this cancels the current run.");
    modeBox->addItems({"Sequential", "Parallel"});
    modeBox->setFixedHeight(32);
    auto executionLabel{new QLabel("&Execution")};
    executionLabel->setBuddy(modeBox);
    settings->addRow(executionLabel, modeBox);
    threadLabel = new QLabel("&Threads");
    threadLabel->setObjectName("threadLabel");
    threadBox = new QSpinBox;
    threadBox->setObjectName("threadCount");
    threadBox->setAccessibleName("Threads");
    threadBox->setToolTip("Threads shared by the steps running at once in Parallel mode (1–64). "
                          "Changing this cancels the current run.");
    threadBox->setRange(1, 64);
    threadBox->setKeyboardTracking(false); // a typed number applies once, not per digit
    threadBox->setFixedHeight(32);
    threadLabel->setBuddy(threadBox);
    settings->addRow(threadLabel, threadBox);
    liveBox = new QCheckBox("&Live updates");
    liveBox->setObjectName("liveUpdates");
    liveBox->setToolTip("Run the pipeline again after each change to the graph or its inputs.");
    liveBox->setAccessibleName("Live updates");
    liveBox->setMinimumHeight(32);
    settings->addRow(liveBox);
    QWidget::setTabOrder(modeBox, threadBox);
    QWidget::setTabOrder(threadBox, liveBox);
    QObject::connect(runSettingsButton, &QPushButton::clicked, ui,
                     [this]
                     {
                         if (!runSettingsButton->isChecked())
                         {
                             runSettings->hide();
                             return;
                         }
                         runSettings->adjustSize();
                         auto point{runSettingsButton->mapToGlobal(QPoint(
                             runSettingsButton->width() - runSettings->width(), runSettingsButton->height() + 4))};
                         const auto available{runSettingsButton->screen()->availableGeometry()};
                         point.setX(qBound(available.left(), point.x(),
                                           qMax(available.left(), available.right() - runSettings->width() + 1)));
                         point.setY(qBound(available.top(), point.y(),
                                           qMax(available.top(), available.bottom() - runSettings->height() + 1)));
                         runSettings->move(point);
                         runSettings->show();
                         modeBox->setFocus(Qt::PopupFocusReason);
                     });
    QObject::connect(modeBox, &QComboBox::currentIndexChanged, ui,
                     [this](int index)
                     {
                         auto next{options.execution};
                         next.mode = index == 1 ? ExecutionOptions::Parallel : ExecutionOptions::Sequential;
                         // Choosing Parallel with one thread would change nothing, so it starts with one per core.
                         if (index == 1 && next.maxThreads == 1)
                             next.maxThreads = qBound(1, QThread::idealThreadCount(), 64);
                         setExecution(next);
                     });
    QObject::connect(threadBox, &QSpinBox::valueChanged, ui,
                     [this](int count) {
                         setExecution({options.execution.mode, count});
                     });
    QObject::connect(liveBox, &QCheckBox::toggled, ui, [this](bool on) { setLive(on); });
    setupLiveTimer();
    syncScheduling();
}

void Editor::State::syncScheduling()
{
    QSignalBlocker mode{modeBox};
    QSignalBlocker threads{threadBox};
    QSignalBlocker live{liveBox};
    bool parallel{options.execution.mode == ExecutionOptions::Parallel};
    modeBox->setCurrentIndex(parallel ? 1 : 0);
    threadBox->setValue(options.execution.maxThreads);
    threadBox->setEnabled(parallel);
    threadLabel->setEnabled(parallel);
    liveBox->setChecked(options.liveUpdates);
}

void Editor::State::buildDock(QVBoxLayout* root)
{
    titles = {{"graph", "Pipeline graph"},
              {"viewer", options.viewerTitle},
              {"inspector", "Step inspector"},
              {"gantt", "Execution Gantt"},
              {"results", "Results"}};
    auto area{new DockArea};
    dock = area;
    // The Use panel stands to the left of the panels and is hidden in Build mode.
    auto middle{new QHBoxLayout};
    middle->setContentsMargins(0, 0, 0, 0);
    middle->setSpacing(7);
    root->addLayout(middle, 1);
    middle->addWidget(dock, 2);
    buildUse(middle);
    buildGraph();
    buildGantt();
    inspector = new QScrollArea;
    inspector->setFrameShape(QFrame::NoFrame);
    inspector->setWidgetResizable(true);
    contents["inspector"] = inspector;
    if (!options.viewer)
    {
        defaultViewer = new QLabel;
        defaultViewer->setAlignment(Qt::AlignCenter);
        defaultViewer->setWordWrap(true);
        defaultViewer->setObjectName("resultValue");
    }
    contents["viewer"] = options.viewer ? options.viewer : defaultViewer;
    if (!options.results)
    {
        defaultResults = new QLabel;
        defaultResults->setAlignment(Qt::AlignTop);
        defaultResults->setMargin(14);
        defaultResults->setWordWrap(true);
    }
    contents["results"] = options.results ? options.results : defaultResults;
    for (auto id : titles.keys())
    {
        auto frame{new QFrame(dock)};
        frame->setObjectName("panel");
        auto layout{column(frame, 1)};
        auto top{new QWidget};
        top->setObjectName("panelHeader");
        auto row{new QHBoxLayout(top)};
        row->setContentsMargins(10, 3, 6, 3);
        row->addWidget(new QLabel(titles[id]), 1);
        auto select{new QComboBox};
        select->setAccessibleName(titles[id] + " display");
        row->addWidget(select);
        select->setObjectName("selector");
        auto close{button(row, QString::fromUtf8("×"),
                          [=]
                          {
                              auto next{doc};
                              auto panels{next["panels"].toArray()};
                              if (panels.size() > 1)
                              {
                                  panels.removeAt(panels.toVariantList().indexOf(id));
                                  next["panels"] = panels;
                                  apply(next);
                              }
                          })};
        close->setAccessibleName("Close " + titles[id] + " panel");
        close->setObjectName("close");
        QObject::connect(select, &QComboBox::activated, ui,
                         [=](int index)
                         {
                             auto choice{select->itemData(index).toString()};
                             auto next{doc};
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
                             apply(next);
                         });
        layout->addWidget(top);
        layout->addWidget(contents[id], 1);
        frames[id] = frame;
    }
    for (bool vertical : {true, false})
    {
        auto divider{new Divider(dock, vertical)};
        handles.append(divider);
        divider->change = [=](int pixel, int delta)
        {
            int space{vertical ? dock->width() : dock->height()};
            if (vertical && shown.size() == 5)
                space -= qBound(180, int(space * .21), 368) + 7;
            QString key{vertical ? "column" : "row"};
            auto value{delta ? doc[key].toDouble() + delta : 100. * pixel / qMax(1, space)};
            auto next{doc};
            next[key] = qBound(vertical ? 27. : 30., value, vertical ? 73. : 75.);
            apply(next);
        };
    }
    area->changed = [this] { layoutDock(); };
}

void Editor::State::buildGraph()
{
    graphPanel = new QWidget;
    auto layout{column(graphPanel)};
    auto tools{bar(layout)};
    choices = new QComboBox;
    choices->addItem("Choose a step");
    for (auto step : options.registry.steps())
        choices->addItem(step.descriptor["title"].toString(), step.descriptor);
    tools->addWidget(choices, 1);
    auto addButton{button(tools, "Add node",
                          [this]
                          {
                              const auto pos{doc.value("positions").toObject()};
                              const auto origin{pos[doc.value("selection").toString()].toObject()};
                              QPointF position{origin["x"].toDouble(16), origin["y"].toDouble(20) + 156};
                              add(choices->currentData().toJsonObject(), freeSpot(pos, position));
                          })};
    addButton->setEnabled(false);
    QObject::connect(choices, &QComboBox::currentIndexChanged, ui, [=](int i) { addButton->setEnabled(i > 0); });
    undoButton = button(tools, "Undo", [this] { ui->undo(); });
    redoButton = button(tools, "Redo", [this] { ui->redo(); });
    canvas = new Canvas(options.registry, doc);
    layout->addWidget(canvas, 1);
    canvas->select = [this](QString id) { select(id); };
    canvas->remove = [this](QString id) { erase(id); };
    canvas->message = [this](QString message) { showIssue(message); };
    canvas->setView = [this](Object view) { setView(view); };
    canvas->add = [this](Object contract, QPointF position) { add(contract, position); };
    canvas->wire = [this](Object from, Object to, Object previous) { connectPorts(from, to, previous); };
    canvas->moveNode = [this](QString id, QPointF pt)
    {
        auto next{doc};
        auto positions{next["positions"].toObject()};
        positions[id] = Object{{"x", pt.x()}, {"y", pt.y()}};
        next["positions"] = positions;
        apply(next, true);
    };
    auto toolsOverlay{new QWidget(canvas)};
    auto bottom{new QHBoxLayout(toolsOverlay)};
    bottom->setContentsMargins(0, 0, 0, 0);
    bottom->setSpacing(4);
    canvas->viewTools = toolsOverlay;
    button(bottom, "−", [this] { canvas->zoom(1 / 1.2, canvas->rect().center()); });
    zoomLabel = new QLabel;
    bottom->addWidget(zoomLabel);
    button(bottom, "+", [this] { canvas->zoom(1.2, canvas->rect().center()); });
    button(bottom, "Fit graph", [this] { canvas->fit(); });
    contents["graph"] = graphPanel;
}

void Editor::State::layoutDock()
{
    int count{static_cast<int>(shown.size())};
    if (!count)
        return;
    int w{dock->width()};
    int h{dock->height()};
    int gap{7};
    int side{count == 5 ? qBound(180, int(w * .21), 368) : 0};
    int main{w - (side ? side + gap : 0)};
    int left{qRound((main - gap) * doc["column"].toDouble() / 100)};
    int top{qRound((h - gap) * doc["row"].toDouble() / 100)};
    auto put{[&](int i, int x, int y, int width, int height)
             {
                 if (i < count)
                     frames[shown[i].toString()]->setGeometry(x, y, qMax(1, width), qMax(1, height));
             }};
    put(0, 0, 0, count == 1 ? w : left, count <= 2 ? h : top);
    put(1, left + gap, 0, main - left - gap, count <= 2 ? h : top);
    put(2, 0, top + gap, count == 3 ? main : left, h - top - gap);
    put(3, left + gap, top + gap, main - left - gap, h - top - gap);
    put(4, main + gap, 0, side, h);
    handles[0]->setVisible(count >= 2);
    handles[0]->setGeometry(left, 0, gap, count == 3 ? top : h);
    handles[1]->setVisible(count >= 3);
    handles[1]->setGeometry(0, top, main, gap);
}

void Editor::State::arrange()
{
    const auto panels{doc["panels"].toArray()};
    const bool use{ui->useMode()};
    if (panels != arranged || use != arrangedUse)
    {
        arranged = panels;
        arrangedUse = use;
        // Use mode keeps the panels that show a result, without the controls that rearrange them.
        shown = {};
        for (auto panel : panels)
            if (!use || panel == "viewer" || panel == "results")
                shown.append(panel);
        for (auto id : frames.keys())
        {
            auto frame{frames[id]};
            frame->setVisible(shown.contains(id));
            auto box{frame->findChild<QComboBox*>("selector")};
            box->setVisible(!use);
            frame->findChild<QPushButton*>("close")->setVisible(!use);
            box->clear();
            for (auto name : QStringList{"graph", "viewer", "gantt", "inspector", "results"})
                box->addItem(titles[name], name);
            for (auto name : titles.keys())
                if (!panels.contains(name))
                    box->addItem("Add " + titles[name] + " panel", "+" + name);
            box->setCurrentIndex(box->findData(id));
            frame->findChild<QPushButton*>("close")->setEnabled(panels.size() > 1);
        }
        dock->setVisible(!shown.isEmpty());
    }
    layoutDock();
}

void Editor::State::refreshMenus()
{
    const auto activeId{activeGraph(project)};
    const auto ids{graphIds(project)};
    QStringList listed;
    for (auto action : graphChoices->actions())
        listed << action->data().toString();
    // Keep an activated action alive until QMenu finishes closing its menu chain.
    if (listed != ids)
    {
        graphChoices->clear();
        for (const auto& id : ids)
        {
            auto action{graphChoices->addAction(id, ui, [this, id] { activate(id); })};
            action->setData(id);
            action->setCheckable(true);
            graphGroup->addAction(action);
        }
    }
    for (auto action : graphChoices->actions())
        action->setChecked(action->data().toString() == activeId);
    graphButton->setText("&Graph · " + activeId);
    graphButton->setAccessibleDescription("Active graph: " + activeId);
    graphButton->setToolTip("Active graph: " + activeId);
    const bool build{!ui->useMode()};
    newGraphAction->setVisible(build);
    removeGraphAction->setVisible(build);
    flows->menuAction()->setVisible(build);
    componentMenu->menuAction()->setVisible(build);
    auto entries{options.presets};
    for (auto i{library.begin()}; i != library.end(); ++i)
        entries[i.key()] = i.value();
    if (entries != workflowsShown)
    {
        workflowsShown = entries;
        for (auto action : workflowActions)
        {
            flows->removeAction(action);
            action->deleteLater(); // a saved/imported workflow may be refreshing its own menu
        }
        workflowActions.clear();
        for (auto name : entries.keys())
        {
            const auto graph{entries[name]};
            auto item{new QAction(name, flows)};
            item->setData(name);
            item->setCheckable(true);
            QObject::connect(item, &QAction::triggered, ui,
                             [=]
                             {
                                 if (graph == ui->graph())
                                     return;
                                 auto nextWorkspace{workspaceFor(graph)};
                                 for (auto key : {"panels", "row", "column"})
                                     nextWorkspace[key] = doc[key];
                                 apply(nextWorkspace, true);
                             });
            flows->insertAction(workflowSeparator, item);
            workflowActions << item;
        }
    }
    for (auto action : workflowActions)
        action->setChecked(entries.value(action->data().toString()) == ui->graph());
}

void Editor::State::refresh()
{
    arrange();
    canvas->update();
    zoomLabel->setText(QString::number(qRound(doc["viewport"].toObject()["scale"].toDouble() * 100)) + "%");
    undoButton->setEnabled(!past.isEmpty());
    redoButton->setEnabled(!future.isEmpty());
    removeGraphAction->setEnabled(graphIds(project).size() > 1);
    refreshMenus();
    refreshComponents();
    auto issues{validate(ui->graph(), options.registry)};
    showIssue(issues.join("\n"));
    refreshUse(issues);
    runButton->setEnabled(!cancelling && (running || issues.isEmpty()));
    runButton->setText(cancelling ? "Cancelling…" : running ? "Cancel pipeline" : "Run pipeline");
    runButton->setAccessibleName(runButton->text());
    refreshInspector();
    refreshRun();
}

void Editor::State::newGraph()
{
    auto ids{graphIds(project)};
    bool ok{false};
    auto id{QInputDialog::getText(ui, "New graph", "Graph ID (letters, digits, '.', '_' and '-')", QLineEdit::Normal,
                                  unusedId("graph", [&](const QString& candidate) { return ids.contains(candidate); }),
                                  &ok)
                .trimmed()};
    if (!ok)
        return;
    // One node makes the graph a valid document to start from: the first registered step that needs
    // no input, so the graph can run as it is, or else the first step.
    Object graph{{"schemaVersion", 1}, {"id", id}, {"nodes", Array{}}, {"edges", Array{}}};
    Object starter;
    for (const auto& step : options.registry.steps())
    {
        const auto node{stepNode(step.descriptor, graph)};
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
        refuse("Register a step with an algorithm before adding a graph.");
        return;
    }
    graph["nodes"] = Array{starter};
    addGraph(graph);
}
} // namespace smartflow
