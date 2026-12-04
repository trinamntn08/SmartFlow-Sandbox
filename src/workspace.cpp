#include "editor_state.h"
namespace smartflow {
class Divider final : public QWidget {
  public:
    bool vertical;
    std::function<void(int, int)> change;
    Divider(QWidget* p, bool vertical) : QWidget(p), vertical(vertical) {
        setFocusPolicy(Qt::StrongFocus);
        setCursor(vertical ? Qt::SplitHCursor : Qt::SplitVCursor);
        setAccessibleName(vertical ? "Resize columns" : "Resize rows");
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if (e->buttons() & Qt::LeftButton) {
            auto pt = mapToParent(e->position().toPoint());
            change(vertical ? pt.x() : pt.y(), 0);
        }
    }
    void keyPressEvent(QKeyEvent* e) override {
        int k = e->key();
        if (k == (vertical ? Qt::Key_Left : Qt::Key_Up))
            change(0, -3);
        else if (k == (vertical ? Qt::Key_Right : Qt::Key_Down))
            change(0, 3);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setPen(hasFocus() ? QColor("#8be1e6") : QColor("#526772"));
        auto c = rect().center();
        auto d = vertical ? QPoint(0, 8) : QPoint(8, 0);
        p.drawLine(c - d, c + d);
    }
};
class DockArea final : public QWidget {
  public:
    std::function<void()> changed;
    void resizeEvent(QResizeEvent*) override {
        if (changed)
            changed();
    }
};
static QVBoxLayout* column(QWidget* w, int margins = 0) {
    auto l = new QVBoxLayout(w);
    l->setContentsMargins(margins, margins, margins, margins);
    l->setSpacing(0);
    return l;
}
static QHBoxLayout* bar(QVBoxLayout* parent) {
    auto row = new QHBoxLayout;
    row->setContentsMargins(8, 6, 8, 6);
    row->setSpacing(6);
    parent->addLayout(row);
    return row;
}
static QPushButton* button(QHBoxLayout* l, QString title, std::function<void()> action) {
    auto b = new QPushButton(title);
    l->addWidget(b);
    QObject::connect(b, &QPushButton::clicked, b, action);
    return b;
}
// The active graph stays readable without giving a long saved ID the whole toolbar.
class GraphMenuButton final : public QPushButton {
  public:
    QSize sizeHint() const override {
        auto hint = QPushButton::sizeHint();
        hint.setWidth(qBound(144, hint.width(), 280));
        return hint;
    }
    QSize minimumSizeHint() const override { return {144, 32}; }
    void paintEvent(QPaintEvent*) override {
        QStyleOptionButton option;
        initStyleOption(&option);
        option.text = fontMetrics().elidedText(text(), Qt::ElideMiddle, qMax(0, width() - 36));
        QStylePainter(this).drawControl(QStyle::CE_PushButton, option);
    }
};
// A form in a native popup keeps ordinary field editing and Tab navigation. Escape and a click
// outside close it; its button tracks that state without capturing the editor's shorter-lived State.
class RunSettingsPopup final : public QFrame {
    QPointer<QPushButton> owner;
  public:
    RunSettingsPopup(QWidget* parent, QPushButton* button) : QFrame(parent, Qt::Popup), owner(button) {
        setObjectName("runSettingsPanel");
        setAccessibleName("Run settings");
        setWindowTitle("Run settings");
        setAttribute(Qt::WA_NoMouseReplay); // dismissing on its own button must not reopen it
    }
    void keyPressEvent(QKeyEvent* event) override {
        if (event->key() == Qt::Key_Escape) {
            hide();
            event->accept();
        } else
            QFrame::keyPressEvent(event);
    }
    void hideEvent(QHideEvent* event) override {
        QFrame::hideEvent(event);
        if (owner) {
            owner->setChecked(false);
            // Qt restores the previous window's focus after hideEvent; return to the opener once
            // that restoration has completed. The context cancels this on widget destruction.
            QTimer::singleShot(0, owner.data(), [button = owner] {
                if (button && !QApplication::activePopupWidget()) {
                    button->setFocus(Qt::PopupFocusReason);
                }
            });
        }
    }
};
void Editor::State::build() {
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
    auto root = column(ui, 8);
    root->setSpacing(8);
    auto headerWidget = new QWidget;
    headerWidget->setObjectName("editorHeader");
    auto header = new QHBoxLayout(headerWidget);
    header->setContentsMargins(8, 4, 8, 4);
    header->setSpacing(4);
    root->addWidget(headerWidget);
    auto mark = new QLabel;
    QPixmap tile(32, 32);
    tile.fill(Qt::transparent);
    {
        QPainter p(&tile);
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
    auto brand = new QLabel("SmartFlow");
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
    auto file = new QPushButton("&File");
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
    removeGraphAction = graphs->addAction("Remove graph", ui, [this] {
        auto id = activeGraph(project);
        auto answer = QMessageBox::question(
            ui, "Remove graph", QString("Remove the graph %1 from this project? This cannot be undone.").arg(id),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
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
    runButton = button(header, "Run pipeline", [this] {
        if (running)
            ui->cancel();
        else
            ui->start();
    });
    runButton->setObjectName("run");
    runButton->setAccessibleName("Run pipeline");
    runSettingsButton = new QPushButton("Run &settings");
    runSettingsButton->setObjectName("runSettingsButton");
    runSettingsButton->setAccessibleName("Run settings");
    runSettingsButton->setToolTip("Execution mode, thread budget and live updates");
    runSettingsButton->setCheckable(true);
    header->addWidget(runSettingsButton);
    runSettings = new RunSettingsPopup(ui, runSettingsButton);
    auto settings = new QFormLayout(runSettings);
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
    auto executionLabel = new QLabel("&Execution");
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
    QObject::connect(runSettingsButton, &QPushButton::clicked, ui, [this] {
        if (!runSettingsButton->isChecked()) {
            runSettings->hide();
            return;
        }
        runSettings->adjustSize();
        auto point = runSettingsButton->mapToGlobal(QPoint(runSettingsButton->width() - runSettings->width(),
                                                          runSettingsButton->height() + 4));
        const auto available = runSettingsButton->screen()->availableGeometry();
        point.setX(qBound(available.left(), point.x(), qMax(available.left(), available.right() - runSettings->width() + 1)));
        point.setY(qBound(available.top(), point.y(), qMax(available.top(), available.bottom() - runSettings->height() + 1)));
        runSettings->move(point);
        runSettings->show();
        modeBox->setFocus(Qt::PopupFocusReason);
    });
    QObject::connect(modeBox, &QComboBox::currentIndexChanged, ui, [this](int index) {
        auto next = options.execution;
        next.mode = index == 1 ? ExecutionOptions::Parallel : ExecutionOptions::Sequential;
        // Choosing Parallel with one thread would change nothing, so it starts with one per core.
        if (index == 1 && next.maxThreads == 1)
            next.maxThreads = qBound(1, QThread::idealThreadCount(), 64);
        setExecution(next);
    });
    QObject::connect(threadBox, &QSpinBox::valueChanged, ui,
                     [this](int count) { setExecution({options.execution.mode, count}); });
    QObject::connect(liveBox, &QCheckBox::toggled, ui, [this](bool on) { setLive(on); });
    liveTimer = new QTimer(ui);
    liveTimer->setSingleShot(true);
    QObject::connect(liveTimer, &QTimer::timeout, ui, [this] { runLive(); });
    syncScheduling();
    for (auto control : headerWidget->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly))
        if (qobject_cast<QPushButton*>(control) || qobject_cast<QComboBox*>(control))
            control->setFixedHeight(32);
    banner = new QLabel;
    banner->setWordWrap(true);
    banner->setObjectName("banner");
    root->addWidget(banner);
    banner->hide();
    files->addAction("Open…", ui, [this] { open(true); });
    files->addAction("Save project…", ui, [this] { saveProject(); });
    files->addAction("Export workspace JSON (v1)…", ui, [this] { save(true); });
    auto diagnostics = files->addAction("Export diagnostics…", ui, [this] {
        auto path = QFileDialog::getSaveFileName(ui, "Export run diagnostics", "run.json", "JSON (*.json)");
        if (!path.isEmpty())
            try {
                writeFile(path, run);
            } catch (const std::exception& e) {
                showIssue(e.what());
            }
    });
    QObject::connect(files, &QMenu::aboutToShow, ui,
                     [=] { diagnostics->setEnabled(!running && !run.isEmpty()); });
    QString initialIssue;
    if (!options.autosaveFile.isEmpty() && QFile::exists(options.autosaveFile)) {
        try {
            // Recovery data is a project. A version-1 workspace written by an earlier build is migrated.
            auto data = readFile(options.autosaveFile);
            autosaveRevision = data["autosaveRevision"].toString();
            data.remove("autosaveRevision");
            auto restored = readProject(data, false);
            auto view = workspaceOf(restored);
            project = restored;
            doc = view;
        } catch (const std::exception& e) {
            // The next edit replaces the recovery file, so keep what could not be read beside it.
            auto kept = options.autosaveFile + ".unreadable";
            QFile::remove(kept);
            initialIssue = "Could not restore the last workspace. " + QString::fromUtf8(e.what()) +
                           (QFile::copy(options.autosaveFile, kept)
                                ? " A copy was kept as " + QFileInfo(kept).fileName() + "."
                                : QString());
        }
    }
    if (QFile::exists(libraryPath()))
        try {
            auto saved = readFile(libraryPath());
            for (auto k : saved.keys())
                if (structureIssue(saved[k].toObject()).isEmpty())
                    library[k] = saved[k].toObject();
        } catch (const std::exception& e) {
            initialIssue = e.what();
        }
    titles = {{"graph", "Pipeline graph"},
              {"viewer", options.viewerTitle},
              {"inspector", "Step inspector"},
              {"gantt", "Execution Gantt"},
              {"results", "Results"}};
    auto area = new DockArea;
    dock = area;
    // The Use panel stands to the left of the panels and is hidden in Build mode.
    auto middle = new QHBoxLayout;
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
    if (!options.viewer) {
        defaultViewer = new QLabel;
        defaultViewer->setAlignment(Qt::AlignCenter);
        defaultViewer->setWordWrap(true);
        defaultViewer->setObjectName("resultValue");
    }
    contents["viewer"] = options.viewer ? options.viewer : defaultViewer;
    if (!options.results) {
        defaultResults = new QLabel;
        defaultResults->setAlignment(Qt::AlignTop);
        defaultResults->setMargin(14);
        defaultResults->setWordWrap(true);
    }
    contents["results"] = options.results ? options.results : defaultResults;
    for (auto id : titles.keys()) {
        auto frame = new QFrame(dock);
        frame->setObjectName("panel");
        auto l = column(frame, 1);
        auto top = new QWidget;
        top->setObjectName("panelHeader");
        auto row = new QHBoxLayout(top);
        row->setContentsMargins(10, 3, 6, 3);
        row->addWidget(new QLabel(titles[id]), 1);
        auto select = new QComboBox;
        select->setAccessibleName(titles[id] + " display");
        row->addWidget(select);
        select->setObjectName("selector");
        auto close = button(row, QString::fromUtf8("×"), [=] {
            auto next = doc;
            auto p = next["panels"].toArray();
            if (p.size() > 1) {
                p.removeAt(p.toVariantList().indexOf(id));
                next["panels"] = p;
                apply(next);
            }
        });
        close->setAccessibleName("Close " + titles[id] + " panel");
        close->setObjectName("close");
        QObject::connect(select, &QComboBox::activated, ui, [=](int index) {
            auto choice = select->itemData(index).toString();
            auto next = doc;
            auto p = next["panels"].toArray();
            int slot = p.toVariantList().indexOf(id);
            if (choice.startsWith("+"))
                p.append(choice.mid(1));
            else {
                int other = p.toVariantList().indexOf(choice);
                if (other >= 0)
                    p[other] = id;
                p[slot] = choice;
            }
            next["panels"] = p;
            apply(next);
        });
        l->addWidget(top);
        l->addWidget(contents[id], 1);
        frames[id] = frame;
    }
    for (bool vertical : {true, false}) {
        auto d = new Divider(dock, vertical);
        handles.append(d);
        d->change = [=](int pixel, int delta) {
            int space = vertical ? dock->width() : dock->height();
            if (vertical && shown.size() == 5)
                space -= qBound(180, int(space * .21), 368) + 7;
            QString key = vertical ? "column" : "row";
            auto value = delta ? doc[key].toDouble() + delta : 100. * pixel / qMax(1, space);
            auto next = doc;
            next[key] = qBound(vertical ? 27. : 30., value, vertical ? 73. : 75.);
            apply(next);
        };
    }
    area->changed = [this] { layoutDock(); };
    auto shortcut = [this](QKeySequence key, auto action) {
        auto s = new QShortcut(key, ui);
        s->setContext(Qt::WidgetWithChildrenShortcut);
        QObject::connect(s, &QShortcut::activated, ui, [=] {
            if (auto line = qobject_cast<QLineEdit*>(QApplication::focusWidget())) {
                if (key == QKeySequence::Undo)
                    line->undo();
                else
                    line->redo();
            } else
                action();
        });
    };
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
void Editor::State::syncScheduling() {
    QSignalBlocker mode(modeBox), threads(threadBox), live(liveBox);
    bool parallel = options.execution.mode == ExecutionOptions::Parallel;
    modeBox->setCurrentIndex(parallel ? 1 : 0);
    threadBox->setValue(options.execution.maxThreads);
    threadBox->setEnabled(parallel);
    threadLabel->setEnabled(parallel);
    liveBox->setChecked(options.liveUpdates);
}
void Editor::State::buildGraph() {
    graphPanel = new QWidget;
    auto l = column(graphPanel);
    auto tools = bar(l);
    choices = new QComboBox;
    choices->addItem("Choose a step");
    for (auto s : options.registry.steps())
        choices->addItem(s.descriptor["title"].toString(), s.descriptor);
    tools->addWidget(choices, 1);
    auto addButton = button(tools, "Add node", [this] {
        const auto pos = doc.value("positions").toObject();
        const auto origin = pos[doc.value("selection").toString()].toObject();
        QPointF p(origin["x"].toDouble(16), origin["y"].toDouble(20) + 156);
        add(choices->currentData().toJsonObject(), freeSpot(pos, p));
    });
    addButton->setEnabled(false);
    QObject::connect(choices, &QComboBox::currentIndexChanged, ui,
                     [=](int i) { addButton->setEnabled(i > 0); });
    undoButton = button(tools, "Undo", [this] { ui->undo(); });
    redoButton = button(tools, "Redo", [this] { ui->redo(); });
    canvas = new Canvas(options.registry, doc);
    l->addWidget(canvas, 1);
    canvas->select = [this](QString id) { select(id); };
    canvas->remove = [this](QString id) { erase(id); };
    canvas->message = [this](QString s) { showIssue(s); };
    canvas->setView = [this](Object v) { setView(v); };
    canvas->add = [this](Object s, QPointF p) { add(s, p); };
    canvas->wire = [this](Object a, Object b, Object c) { connectPorts(a, b, c); };
    canvas->moveNode = [this](QString id, QPointF pt) {
        auto n = doc;
        auto pos = n["positions"].toObject();
        pos[id] = Object{{"x", pt.x()}, {"y", pt.y()}};
        n["positions"] = pos;
        apply(n, true);
    };
    auto toolsOverlay = new QWidget(canvas);
    auto bottom = new QHBoxLayout(toolsOverlay);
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
void Editor::State::layoutDock() {
    int count = shown.size();
    if (!count)
        return;
    int w = dock->width(), h = dock->height(), gap = 7;
    int side = count == 5 ? qBound(180, int(w * .21), 368) : 0, main = w - (side ? side + gap : 0);
    int left = qRound((main - gap) * doc["column"].toDouble() / 100),
        top = qRound((h - gap) * doc["row"].toDouble() / 100);
    auto put = [&](int i, int x, int y, int width, int height) {
        if (i < count)
            frames[shown[i].toString()]->setGeometry(x, y, qMax(1, width), qMax(1, height));
    };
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
void Editor::State::arrange() {
    const auto p = doc["panels"].toArray();
    const bool use = ui->useMode();
    if (p != arranged || use != arrangedUse) {
        arranged = p;
        arrangedUse = use;
        // Use mode keeps the panels that show a result, without the controls that rearrange them.
        shown = {};
        for (auto v : p)
            if (!use || v == "viewer" || v == "results")
                shown.append(v);
        for (auto id : frames.keys()) {
            auto f = frames[id];
            f->setVisible(shown.contains(id));
            auto box = f->findChild<QComboBox*>("selector");
            box->setVisible(!use);
            f->findChild<QPushButton*>("close")->setVisible(!use);
            box->clear();
            for (auto name : QStringList{"graph", "viewer", "gantt", "inspector", "results"})
                box->addItem(titles[name], name);
            for (auto name : titles.keys())
                if (!p.contains(name))
                    box->addItem("Add " + titles[name] + " panel", "+" + name);
            box->setCurrentIndex(box->findData(id));
            f->findChild<QPushButton*>("close")->setEnabled(p.size() > 1);
        }
        dock->setVisible(!shown.isEmpty());
    }
    layoutDock();
}
void Editor::State::refreshMenus() {
    const auto activeId = activeGraph(project);
    const auto ids = graphIds(project);
    QStringList listed;
    for (auto action : graphChoices->actions())
        listed << action->data().toString();
    // Keep an activated action alive until QMenu finishes closing its menu chain.
    if (listed != ids) {
        graphChoices->clear();
        for (const auto& id : ids) {
            auto action = graphChoices->addAction(id, ui, [this, id] { activate(id); });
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
    const bool build = !ui->useMode();
    newGraphAction->setVisible(build);
    removeGraphAction->setVisible(build);
    flows->menuAction()->setVisible(build);
    componentMenu->menuAction()->setVisible(build);
    auto entries = options.presets;
    for (auto i = library.begin(); i != library.end(); ++i)
        entries[i.key()] = i.value();
    if (entries != workflowsShown) {
        workflowsShown = entries;
        for (auto action : workflowActions) {
            flows->removeAction(action);
            action->deleteLater(); // a saved/imported workflow may be refreshing its own menu
        }
        workflowActions.clear();
        for (auto name : entries.keys()) {
            const auto graph = entries[name];
            auto item = new QAction(name, flows);
            item->setData(name);
            item->setCheckable(true);
            QObject::connect(item, &QAction::triggered, ui, [=] {
                if (graph == ui->graph())
                    return;
                auto n = workspaceFor(graph);
                for (auto key : {"panels", "row", "column"})
                    n[key] = doc[key];
                apply(n, true);
            });
            flows->insertAction(workflowSeparator, item);
            workflowActions << item;
        }
    }
    for (auto action : workflowActions)
        action->setChecked(entries.value(action->data().toString()) == ui->graph());
}
void Editor::State::refresh() {
    arrange();
    canvas->update();
    zoomLabel->setText(QString::number(qRound(doc["viewport"].toObject()["scale"].toDouble() * 100)) + "%");
    undoButton->setEnabled(!past.isEmpty());
    redoButton->setEnabled(!future.isEmpty());
    removeGraphAction->setEnabled(graphIds(project).size() > 1);
    refreshMenus();
    refreshComponents();
    auto issues = validate(ui->graph(), options.registry);
    showIssue(issues.join("\n"));
    refreshUse(issues);
    runButton->setEnabled(!cancelling && (running || issues.isEmpty()));
    runButton->setText(cancelling ? "Cancelling…" : running ? "Cancel pipeline" : "Run pipeline");
    runButton->setAccessibleName(runButton->text());
    refreshInspector();
    refreshRun();
}
// Components live with the graph's other editing actions; their submenus follow the library.
void Editor::State::buildComponents() {
    auto menu = componentMenu = graphs->addMenu("Components");
    menu->setObjectName("componentsMenu");
    menu->setAccessibleName("Components");
    menu->addAction("Create component…", ui, [this] { openComponentDialog(); });
    insertMenu = menu->addMenu("Insert");
    insertMenu->setObjectName("componentInsert");
    expandAction = menu->addAction("Expand selected component", ui,
                                   [this] { expandInstance(doc.value("selection").toString()); });
    updateAction = menu->addAction("Update selected from library", ui,
                                   [this] { updateInstance(doc.value("selection").toString()); });
    copyAction = menu->addAction("Edit a copy of selected…", ui, [this] {
        editCopy(findNode(ui->graph(), doc.value("selection").toString()).value("component").toObject());
    });
    menu->addSeparator();
    removeMenu = menu->addMenu("Remove from library");
    removeMenu->setObjectName("componentRemove");
    menu->addAction("Import component…", ui, [this] { importComponent(); });
    exportMenu = menu->addMenu("Export component…");
    exportMenu->setObjectName("componentExport");
}
void Editor::State::refreshComponents() {
    const auto selected = findNode(ui->graph(), doc.value("selection").toString());
    const Object state{{"components", project.value("components")}, {"selected", selected}};
    if (state == componentsShown)
        return;
    componentsShown = state;
    const bool instance = isInstance(selected) && componentIssue(selected["component"].toObject()).isEmpty();
    expandAction->setEnabled(instance);
    copyAction->setEnabled(instance);
    updateAction->setEnabled(!libraryUpdate(selected).isEmpty());
    // A submenu that is replaced may be the one whose action is running, so it is deleted later.
    for (auto menu : {insertMenu, removeMenu, exportMenu}) {
        for (auto old : menu->findChildren<QMenu*>(QString(), Qt::FindDirectChildrenOnly))
            old->deleteLater();
        menu->clear();
    }
    auto label = [](const Object& c) {
        return QString("%1 (%2 v%3)")
            .arg(c["title"].toString(), c["id"].toString())
            .arg(c["version"].toInt())
            .replace("&", "&&");
    };
    const auto entries = components();
    auto held = exportMenu->addAction("Selected instance", ui, [this] {
        exportComponent(
            findNode(ui->graph(), doc.value("selection").toString()).value("component").toObject());
    });
    held->setEnabled(instance);
    for (const auto& c : entries) {
        auto choice = insertMenu->addMenu(label(c));
        auto whole = choice->addAction("As one node", ui, [this, c] { insertComponent(c, true); });
        choice->addAction("As separate steps", ui, [this, c] { insertComponent(c, false); });
        choice->setDefaultAction(whole);
        removeMenu->addAction(label(c), ui, [this, c] {
            auto answer = QMessageBox::question(
                ui, "Remove from library",
                QString("Remove %1 version %2 from the library? This cannot be undone. Nodes that use it keep "
                        "their own copy and keep working.")
                    .arg(c["title"].toString())
                    .arg(c["version"].toInt()),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
            if (answer == QMessageBox::Yes)
                removeComponent(c["id"].toString(), c["version"].toInt());
        });
        exportMenu->addAction(label(c), ui, [this, c] { exportComponent(c); });
    }
    if (entries.isEmpty())
        for (auto menu : {insertMenu, removeMenu})
            menu->addAction("No components in this project")->setEnabled(false);
}
void Editor::State::newGraph() {
    auto ids = graphIds(project);
    bool ok = false;
    auto id = QInputDialog::getText(ui, "New graph", "Graph ID (letters, digits, '.', '_' and '-')",
                                    QLineEdit::Normal,
                                    unusedId("graph", [&](const QString& s) { return ids.contains(s); }), &ok)
                  .trimmed();
    if (!ok)
        return;
    // One node makes the graph a valid document to start from: the first registered step that needs
    // no input, so the graph can run as it is, or else the first step.
    Object graph{{"schemaVersion", 1}, {"id", id}, {"nodes", Array{}}, {"edges", Array{}}};
    Object starter;
    for (const auto& step : options.registry.steps()) {
        const auto node = stepNode(step.descriptor, graph);
        if (node.isEmpty())
            continue;
        bool open = false;
        for (auto input : step.descriptor["inputs"].toObject().keys())
            open |= !step.descriptor["optional"].toArray().contains(input);
        if (starter.isEmpty() || !open)
            starter = node;
        if (!open)
            break;
    }
    if (starter.isEmpty()) {
        refuse("Register a step with an algorithm before adding a graph.");
        return;
    }
    graph["nodes"] = Array{starter};
    addGraph(graph);
}
void Editor::State::importComponent() {
    auto path = QFileDialog::getOpenFileName(ui, "Import component", {}, "JSON (*.json)");
    if (path.isEmpty())
        return;
    try {
        addComponent(readFile(path));
    } catch (const std::exception& e) {
        refuse(QString::fromUtf8(e.what()));
    }
}
void Editor::State::exportComponent(Object component) {
    auto path = QFileDialog::getSaveFileName(
        ui, "Export component", component.value("id").toString() + ".component.json", "JSON (*.json)");
    if (path.isEmpty())
        return;
    try {
        writeFile(path, component);
    } catch (const std::exception& e) {
        showIssue(QString::fromUtf8(e.what()));
    }
}
// Chooses the steps a new component replaces and what it exposes. The dialog stays open, with the
// reason shown in it, while the choice is refused.
void Editor::State::openComponentDialog() {
    if (componentDialog) {
        componentDialog->raise();
        componentDialog->activateWindow();
        return;
    }
    auto dialog = new QDialog(ui);
    componentDialog = dialog;
    dialog->setObjectName("componentDialog");
    dialog->setWindowTitle("Create component");
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->resize(660, 620);
    auto layout = new QVBoxLayout(dialog);
    layout->setSpacing(6);
    auto labelled = [layout](QString text, QWidget* field, int stretch = 0) {
        auto label = new QLabel(text);
        label->setBuddy(field);
        layout->addWidget(label);
        layout->addWidget(field, stretch);
    };
    auto title = new QLineEdit;
    title->setObjectName("componentTitle");
    title->setAccessibleName("Title");
    title->setPlaceholderText("Shown on the node, for example Scale twice");
    labelled("&Title", title);
    auto steps = new QListWidget;
    steps->setObjectName("componentNodes");
    steps->setAccessibleName("Steps to package");
    labelled("&Steps to package", steps, 1);
    const auto graph = ui->graph();
    auto selection = doc.value("selection").toString();
    for (auto v : graph["nodes"].toArray()) {
        const auto node = v.toObject();
        auto id = node["id"].toString(), name = contractOf(options.registry, node)["title"].toString();
        auto item = new QListWidgetItem(name.isEmpty() ? id : id + " · " + name, steps);
        item->setData(Qt::UserRole, id);
        if (isInstance(node)) {
            item->setText(item->text() + " (a component; nesting is not supported)");
            item->setFlags(Qt::NoItemFlags);
        } else
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        item->setCheckState(id == selection && !isInstance(node) ? Qt::Checked : Qt::Unchecked);
    }
    auto tabs = new QTabWidget;
    tabs->setObjectName("componentTabs");
    const QStringList sections{"inputs", "outputs", "controls"}, names{"Inputs", "Outputs", "Controls"};
    QList<QTableWidget*> tables;
    for (int s = 0; s < 3; ++s) {
        auto table = new QTableWidget(0, 4);
        table->setObjectName("component" + names[s]);
        table->setAccessibleName(names[s] + " to expose");
        table->setHorizontalHeaderLabels({"Expose", "Step", s == 2 ? "Parameter" : "Port", "Name"});
        table->horizontalHeaderItem(3)->setToolTip(
            "The ID the component uses for it: letters, digits, '.', '_' and '-'.");
        table->verticalHeader()->hide();
        table->horizontalHeader()->setStretchLastSection(true);
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        table->setSelectionMode(QAbstractItemView::SingleSelection);
        table->setTabKeyNavigation(false); // Tab leaves the table; the arrow keys move inside it
        tabs->addTab(table, "&" + names[s]);
        tables << table;
    }
    layout->addWidget(tabs, 2);
    auto note = new QLabel("The checked steps become one node of this graph. Undo brings the steps back; "
                           "the component stays in the project library.");
    note->setObjectName("componentNote");
    note->setWordWrap(true);
    layout->addWidget(note);
    auto issue = new QLabel;
    issue->setObjectName("componentIssue");
    issue->setTextFormat(Qt::PlainText);
    issue->setWordWrap(true);
    issue->hide();
    layout->addWidget(issue);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    // rows holds what the checked steps offer; edits what the user changed, by table and row target.
    auto rows = std::make_shared<Object>();
    auto edits = std::make_shared<QMap<QString, Object>>();
    auto filling = std::make_shared<bool>(false), refused = std::make_shared<bool>(false);
    auto chosen = [steps] {
        QStringList ids;
        for (int i = 0; i < steps->count(); ++i)
            if (steps->item(i)->checkState() == Qt::Checked)
                ids << steps->item(i)->data(Qt::UserRole).toString();
        return ids;
    };
    auto fill = [=] {
        *filling = true;
        *rows = componentCandidates(graph, options.registry, chosen());
        for (int s = 0; s < 3; ++s) {
            const auto offered = rows->value(sections[s]).toArray();
            tables[s]->setRowCount(int(offered.size()));
            for (int r = 0; r < offered.size(); ++r) {
                const auto row = offered[r].toObject();
                auto member = row[s == 2 ? "param" : "port"].toString();
                auto key = QString("%1/%2/%3").arg(s).arg(row["node"].toString(), member);
                const auto edit = edits->value(key);
                // A row that is wired to a step outside the choice is always exposed.
                bool required = row["required"].toBool();
                auto expose = new QTableWidgetItem;
                expose->setData(Qt::UserRole, key);
                expose->setFlags(required ? Qt::NoItemFlags
                                          : Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
                expose->setCheckState(required || edit.value("exposed").toBool(row["exposed"].toBool())
                                          ? Qt::Checked
                                          : Qt::Unchecked);
                if (required)
                    expose->setToolTip("Connected to a step outside the component.");
                tables[s]->setItem(r, 0, expose);
                for (int column : {1, 2}) {
                    auto fixed = new QTableWidgetItem(column == 1 ? row["node"].toString() : member);
                    fixed->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
                    tables[s]->setItem(r, column, fixed);
                }
                tables[s]->setItem(r, 3, new QTableWidgetItem(edit.value("id").toString(row["id"].toString())));
            }
        }
        *filling = false;
    };
    for (auto table : tables)
        QObject::connect(table, &QTableWidget::itemChanged, dialog, [=](QTableWidgetItem* item) {
            if (*filling)
                return;
            issue->hide(); // the reason was about the choice before this change
            auto key = table->item(item->row(), 0)->data(Qt::UserRole).toString();
            auto edit = edits->value(key);
            if (item->column() == 0)
                edit["exposed"] = item->checkState() == Qt::Checked;
            if (item->column() == 3)
                edit["id"] = item->text();
            edits->insert(key, edit);
        });
    QObject::connect(steps, &QListWidget::itemChanged, dialog, fill);
    QObject::connect(steps, &QListWidget::itemChanged, issue, &QWidget::hide);
    QObject::connect(title, &QLineEdit::textEdited, issue, &QWidget::hide);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, [=] {
        Object choice;
        for (int s = 0; s < 3; ++s) {
            Array list;
            const auto offered = rows->value(sections[s]).toArray();
            for (int r = 0; r < offered.size(); ++r) {
                auto row = offered[r].toObject();
                row["exposed"] = tables[s]->item(r, 0)->checkState() == Qt::Checked;
                row["id"] = tables[s]->item(r, 3)->text().trimmed();
                list.append(row);
            }
            choice[sections[s]] = list;
        }
        QString reason;
        if (ui->graph() != graph)
            reason = "The graph changed while this dialog was open. Close it and start again.";
        else if (ui->createComponent(chosen(), title->text(), choice).isEmpty())
            reason = refusal;
        if (reason.isEmpty()) {
            dialog->accept();
            return;
        }
        *refused = true;
        issue->setText(reason);
        issue->show();
    });
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    // A refusal is on the banner too. Leaving without a component shows the graph's own state again.
    QObject::connect(dialog, &QDialog::rejected, ui, [this, refused] {
        if (*refused)
            refresh();
    });
    fill();
    title->setFocus();
    dialog->open();
}
void Editor::State::buildUse(QHBoxLayout* middle) {
    auto frame = new QFrame;
    usePanel = frame;
    usePanel->setObjectName("usePanel");
    usePanel->setAccessibleName("Use");
    usePanel->setMinimumWidth(300);
    usePanel->hide();
    auto outer = column(usePanel, 1);
    auto top = new QWidget;
    top->setObjectName("panelHeader");
    auto heading = new QHBoxLayout(top);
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
    auto scroll = new QScrollArea;
    scroll->setObjectName("useScroll");
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    useBody = scroll;
    outer->addWidget(scroll, 1);
    auto page = new QWidget;
    auto layout = new QVBoxLayout(page);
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
    auto history = new QHBoxLayout;
    history->setSpacing(6);
    layout->addLayout(history);
    useUndo = button(history, "Undo", [this] { ui->undo(); });
    useUndo->setObjectName("useUndo");
    useRedo = button(history, "Redo", [this] { ui->redo(); });
    useRedo->setObjectName("useRedo");
    history->addStretch();
    scroll->setWidget(page);
    middle->insertWidget(0, usePanel, 1);
    QObject::connect(useTool, &QComboBox::currentIndexChanged, ui, [this](int index) {
        if (index >= 0)
            setUse("tool", useTool->itemData(index).toString());
    });
    QObject::connect(useOutput, &QComboBox::currentIndexChanged, ui, [this](int index) {
        if (index >= 0)
            setUse("output", useOutput->itemData(index).toString());
    });
}
// Fills a combo with labelled IDs when they changed and selects the wanted one, or the first.
static void choose(QComboBox* box, const QStringList& labels, const QStringList& ids, const QString& wanted) {
    QSignalBlocker quiet(box);
    QStringList listed, held;
    for (int i = 0; i < box->count(); ++i) {
        listed << box->itemText(i);
        held << box->itemData(i).toString();
    }
    if (listed != labels || held != ids) {
        box->clear();
        for (int i = 0; i < ids.size(); ++i)
            box->addItem(labels[i], ids[i]);
    }
    box->setCurrentIndex(ids.isEmpty() ? -1 : qMax(0, int(ids.indexOf(wanted))));
}
void Editor::State::refreshUse(const QStringList& issues) {
    const bool on = ui->useMode();
    {
        QSignalBlocker quiet(modeSelector);
        modeSelector->setCurrentIndex(on ? 1 : 0);
    }
    usePanel->setVisible(on);
    useUndo->setEnabled(!past.isEmpty());
    useRedo->setEnabled(!future.isEmpty());
    if (!on)
        return;
    const Object graph = ui->graph(), saved = viewValue(project, "use").toObject();
    QList<Object> tools;
    QStringList labels, ids;
    for (auto v : graph["nodes"].toArray()) {
        const auto node = v.toObject();
        if (!isInstance(node))
            continue;
        auto title = contractOf(options.registry, node).value("title").toString();
        if (title.isEmpty())
            title = node["component"].toObject().value("title").toString("Component");
        tools << node;
        ids << node["id"].toString();
        labels << title + " (" + ids.last() + ")";
    }
    choose(useTool, labels, ids, saved.value("tool").toString());
    useEmpty->setVisible(tools.isEmpty());
    useBody->setVisible(!tools.isEmpty());
    const Object node = tools.value(useTool->currentIndex());
    const QString tool = node["id"].toString();
    const Object algorithm = algorithmOf(options.registry, node), params = node["params"].toObject();
    const Object built{{"tool", tool}, {"parameters", algorithm["parameters"]}};
    if (built != useShown) {
        useShown = built;
        // The controls of another tool. What was typed into the old ones belonged to that tool.
        if (useLive)
            *useLive = false;
        auto live = useLive = std::make_shared<bool>(true);
        useFields.clear();
        if (auto old = useControls->findChild<QWidget*>("useFields", Qt::FindDirectChildrenOnly)) {
            old->setObjectName({});
            old->hide();
            old->deleteLater();
        }
        auto body = new QWidget;
        body->setObjectName("useFields");
        auto fields = column(body);
        fields->setSpacing(6);
        fields->setContentsMargins(0, 6, 0, 8);
        useControls->layout()->addWidget(body);
        if (!tool.isEmpty())
            useFields = buildFields(fields, algorithm, params, "use-", live, [=](QString name, QJsonValue v) {
                auto current = findNode(ui->graph(), tool);
                if (!isInstance(current))
                    return;
                auto settings = current.value("params").toObject();
                settings[name] = v;
                current["params"] = settings;
                updateNode(current);
            });
        if (!tool.isEmpty() && useFields.isEmpty())
            fields->addWidget(new QLabel("This component has no controls."));
        // Tab moves down the panel, although the controls were made after what follows them.
        QWidget* before = useTool;
        for (const auto& field : useFields) {
            QWidget::setTabOrder(before, field.editor);
            before = field.editor;
        }
        for (QWidget* after : QList<QWidget*>{useOutput, useUndo, useRedo}) {
            QWidget::setTabOrder(before, after);
            before = after;
        }
    } else
        for (const auto& field : useFields)
            field.show(params.value(field.name));
    QStringList ports, portLabels;
    const Object schemas = outputsOf(contractOf(options.registry, node));
    for (auto v : node["component"].toObject().value("outputs").toArray()) {
        auto id = v.toObject().value("id").toString();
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
