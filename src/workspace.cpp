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
void Editor::State::build() {
    ui->setObjectName("SmartFlowEditor");
    ui->setStyleSheet(R"(
#SmartFlowEditor, #SmartFlowEditor QWidget {background:#141d25;color:#eaf3f7;font-family:"Segoe UI";font-size:13px;}
#SmartFlowEditor {background:#0c141b}
#SmartFlowEditor QPushButton,#SmartFlowEditor QComboBox,#SmartFlowEditor QLineEdit {background:#202b34;border:1px solid #33434e;border-radius:3px;padding:4px 8px;min-height:20px;}
#SmartFlowEditor QComboBox,#SmartFlowEditor QLineEdit {background:#111a22;}
#SmartFlowEditor QPushButton:hover {background:#304350;}
#SmartFlowEditor QPushButton:disabled {color:#73818b;}
#SmartFlowEditor QPushButton#run {background:#8be1e6;color:#102127;font-weight:600;min-width:108px;}
#SmartFlowEditor QFrame#panel {border:1px solid #33434e;}
#SmartFlowEditor QWidget#panelHeader,#SmartFlowEditor QWidget#panelHeader QLabel {background:#1c2832;font-weight:600;}
#SmartFlowEditor QLabel#banner {background:#382723;color:#ffe2cc;padding:5px 12px;}
#SmartFlowEditor QLabel#resultValue {font-size:18px;font-weight:600;}
#SmartFlowEditor QMenu {background:#141d25;color:#eaf3f7;}
#SmartFlowEditor QMenu::item:selected {background:#304350;}
#SmartFlowEditor QHeaderView::section {background:#1c2832;color:#c5d5df;border:0;padding:4px;}
)");
    auto root = column(ui, 8);
    root->setSpacing(7);
    auto header = bar(root);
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
    mark->setPixmap(tile);
    header->addWidget(mark);
    auto brand = new QLabel(
        "<small>Pipeline sandbox</small><br><span style='font-size:18px;font-weight:650'>SmartFlow</span>");
    header->addWidget(brand);
    auto file = new QPushButton("&File");
    files = new QMenu(file);
    file->setMenu(files);
    header->addWidget(file);
    workflowButton = new QPushButton;
    flows = new QMenu(workflowButton);
    workflowButton->setMenu(flows);
    header->addWidget(workflowButton);
    runButton = button(header, "Run pipeline", [this] {
        if (running)
            ui->cancel();
        else
            ui->start();
    });
    runButton->setObjectName("run");
    header->addStretch();
    status = new QLabel;
    header->addWidget(status);
    banner = new QLabel;
    banner->setWordWrap(true);
    banner->setObjectName("banner");
    root->addWidget(banner);
    banner->hide();
    files->addAction("Open workspace…", ui, [this] { open(true); });
    files->addAction("Save workspace…", ui, [this] { save(true); });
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
            auto data = readFile(options.autosaveFile);
            autosaveRevision = data["autosaveRevision"].toString();
            doc = readWorkspace(data, false);
        } catch (const std::exception& e) {
            initialIssue = "Could not restore the last workspace. " + QString::fromUtf8(e.what());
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
    root->addWidget(dock, 1);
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
    constructing = false;
    refresh();
    if (!initialIssue.isEmpty())
        showIssue(initialIssue);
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
        auto pos = doc["positions"].toObject();
        auto origin = pos[doc["selection"].toString()].toObject();
        QPointF p(origin["x"].toDouble(16), origin["y"].toDouble(20) + 156);
        for (bool occupied = true; occupied;) {
            occupied = false;
            for (auto val : pos) {
                auto q = val.toObject();
                if (qAbs(q["x"].toDouble() - p.x()) < 198 && qAbs(q["y"].toDouble() - p.y()) < 140) {
                    occupied = true;
                    p.ry() += 156;
                    break;
                }
            }
        }
        add(choices->currentData().toJsonObject(), p);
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
    auto p = doc["panels"].toArray();
    if (p != shown) {
        shown = p;
        for (auto id : frames.keys()) {
            auto f = frames[id];
            f->setVisible(p.contains(id));
            auto box = f->findChild<QComboBox*>("selector");
            box->clear();
            for (auto name : QStringList{"graph", "viewer", "gantt", "inspector", "results"})
                box->addItem(titles[name], name);
            for (auto name : titles.keys())
                if (!p.contains(name))
                    box->addItem("Add " + titles[name] + " panel", "+" + name);
            box->setCurrentIndex(box->findData(id));
            f->findChild<QPushButton*>("close")->setEnabled(p.size() > 1);
        }
    }
    layoutDock();
}
void Editor::State::refreshMenus() {
    flows->clear();
    QString active = "Custom graph";
    auto entries = options.presets;
    for (auto i = library.begin(); i != library.end(); ++i)
        entries[i.key()] = i.value();
    for (auto name : entries.keys()) {
        auto graph = entries[name];
        auto item = flows->addAction(name, ui, [=] {
            if (graph == ui->graph())
                return;
            auto n = workspaceFor(graph);
            for (auto key : {"panels", "row", "column"})
                n[key] = doc[key];
            apply(n, true);
        });
        if (graph == ui->graph()) {
            active = name;
            item->setCheckable(true);
            item->setChecked(true);
        }
    }
    flows->addSeparator();
    flows->addAction("Import graph JSON…", ui, [this] { open(false); });
    flows->addAction("Export graph JSON…", ui, [this] { save(false); });
    workflowButton->setText("&Workflow · " + active);
}
void Editor::State::refresh() {
    arrange();
    canvas->update();
    zoomLabel->setText(QString::number(qRound(doc["viewport"].toObject()["scale"].toDouble() * 100)) + "%");
    undoButton->setEnabled(!past.isEmpty());
    redoButton->setEnabled(!future.isEmpty());
    refreshMenus();
    auto issues = validate(ui->graph(), options.registry);
    showIssue(issues.join("\n"));
    runButton->setEnabled(!cancelling && (running || issues.isEmpty()));
    runButton->setText(cancelling ? "Cancelling…" : running ? "Cancel pipeline" : "Run pipeline");
    refreshInspector();
    refreshRun();
}
} // namespace smartflow
