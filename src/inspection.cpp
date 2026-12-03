#include "editor_state.h"
namespace smartflow {
static QString display(QJsonValue v) {
    if (v.isUndefined())
        return {};
    auto json = QJsonDocument(Array{v}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(json.mid(1, json.size() - 2));
}
void Editor::State::refreshInspector() {
    auto id = doc["selection"].toString();
    auto graph = ui->graph();
    auto node = findNode(graph, id);
    if (inspectorGraph == graph && id == inspectorId)
        return;
    inspectorGraph = graph;
    inspectorId = id;
    inspectReport = nullptr;
    auto old = inspector->takeWidget();
    if (old) {
        old->hide();
        old->deleteLater();
    }
    auto body = new QWidget;
    auto layout = new QVBoxLayout(body);
    layout->setAlignment(Qt::AlignTop);
    layout->setSpacing(6);
    if (node.isEmpty()) {
        layout->addWidget(new QLabel("Select a step to inspect it."));
        inspector->setWidget(body);
        return;
    }
    auto* step = options.registry.step(node["contract"].toObject());
    auto* impl = options.registry.algorithm(step, node["algorithm"].toObject());
    auto heading = new QLabel;
    heading->setTextFormat(Qt::PlainText);
    auto title = step ? step->descriptor["title"].toString() : node["contract"].toObject()["id"].toString();
    if (impl)
        title += " – " + impl->descriptor["title"].toString();
    heading->setText(title);
    auto font = heading->font();
    font.setBold(true);
    heading->setFont(font);
    layout->addWidget(heading);
    layout->addWidget(new QLabel(id));
    if (step) {
        layout->addWidget(new QLabel("Algorithm"));
        auto box = new QComboBox;
        box->setAccessibleName("Algorithm");
        layout->addWidget(box);
        for (auto& a : step->algorithms) {
            auto desc = a.descriptor;
            box->addItem(desc["title"].toString(), ref(desc["id"].toString(), desc["version"].toInt()));
        }
        box->setCurrentIndex(box->findData(node["algorithm"].toObject()));
        QObject::connect(box, &QComboBox::activated, ui, [=](int index) {
            auto n = node;
            auto a = step->algorithms[index].descriptor;
            n["algorithm"] = box->itemData(index).toJsonObject();
            auto next = defaults(a), prev = n["params"].toObject();
            for (auto name : next.keys())
                if (prev.value(name).type() == next.value(name).type())
                    next[name] = prev[name];
            n["params"] = next;
            updateNode(n);
        });
    }
    if (impl) {
        auto fields = impl->descriptor["parameters"].toObject(), params = node["params"].toObject();
        for (auto name : fields.keys()) {
            auto rule = fields[name].toObject();
            auto fallback = rule.value("default");
            auto val = params.value(name);
            if (val.isUndefined())
                val = fallback;
            auto label = rule["label"].toString(name);
            layout->addWidget(new QLabel(label));
            auto commit = [=](QJsonValue v) {
                auto current = findNode(ui->graph(), id);
                if (current != node)
                    return;
                auto settings = current["params"].toObject();
                settings[name] = v;
                current["params"] = settings;
                updateNode(current);
            };
            if (fallback.isBool()) {
                auto check = new QCheckBox;
                check->setChecked(val.toBool());
                layout->addWidget(check);
                QObject::connect(check, &QCheckBox::toggled, ui, [=](bool b) { commit(b); });
                continue;
            }
            auto field = new QLineEdit(val.isString() ? val.toString() : display(val));
            field->setAccessibleName(label);
            field->setObjectName("param-" + name);
            layout->addWidget(field);
            auto error = new QLabel;
            error->setStyleSheet("color:#ffc49d;");
            error->hide();
            layout->addWidget(error);
            QObject::connect(field, &QLineEdit::editingFinished, body, [=] {
                if (!field->isModified() || inspector->widget() != body)
                    return;
                auto input = field->text();
                QJsonValue v;
                QString reason;
                if (fallback.isDouble()) {
                    bool ok;
                    double value = input.toDouble(&ok);
                    if (!ok || !std::isfinite(value))
                        reason = "Enter a number.";
                    else if ((rule.contains("min") && value < rule["min"].toDouble()) ||
                             (rule.contains("max") && value > rule["max"].toDouble()))
                        reason = "Value is outside the allowed range.";
                    v = value;
                } else if (fallback.isString())
                    v = input;
                else {
                    auto parsed = QJsonDocument::fromJson(("[" + input + "]").toUtf8()).array();
                    if (parsed.size() != 1)
                        reason = "Enter a JSON value.";
                    else
                        v = parsed.first();
                }
                error->setText(reason);
                error->setVisible(!reason.isEmpty());
                if (reason.isEmpty()) {
                    field->setModified(false);
                    commit(v);
                }
            });
        }
    }
    if (step) {
        auto inputs = step->descriptor["inputs"].toObject();
        for (auto port : inputs.keys()) {
            layout->addWidget(new QLabel("Input · " + port + "  (" + inputs[port].toString() + ")"));
            auto choice = new QComboBox;
            choice->setAccessibleName(port + " input");
            auto to = endpoint(id, port);
            choice->addItem("Disconnected", Object{});
            Object current;
            for (auto v : graph["edges"].toArray()) {
                auto e = v.toObject();
                if (e["to"] == to)
                    current = e["from"].toObject();
            }
            for (auto v : graph["nodes"].toArray()) {
                auto n = v.toObject();
                auto producer = options.registry.step(n["contract"].toObject());
                if (!producer)
                    continue;
                auto from = endpoint(n["id"].toString(),
                                     producer->descriptor["output"].toObject()["port"].toString());
                if (wireIssue(graph, options.registry, from, to).isEmpty())
                    choice->addItem(from["node"].toString() + "." + from["port"].toString(), from);
            }
            int idx = choice->findData(current);
            if (idx < 0 && !current.isEmpty()) {
                choice->addItem("Unavailable · " + current["node"].toString(), current);
                idx = choice->count() - 1;
            }
            choice->setCurrentIndex(qMax(0, idx));
            layout->addWidget(choice);
            QObject::connect(choice, &QComboBox::activated, ui,
                             [=](int i) { connectPorts(choice->itemData(i).toJsonObject(), to, {}); });
        }
    }
    inspectReport = new QLabel;
    inspectReport->setTextFormat(Qt::PlainText);
    inspectReport->setWordWrap(true);
    layout->addWidget(inspectReport);
    auto remove = new QPushButton("Remove node");
    remove->setEnabled(graph["nodes"].toArray().size() > 1);
    layout->addWidget(remove);
    QObject::connect(remove, &QPushButton::clicked, ui, [=] { erase(id); });
    inspector->setWidget(body);
}
class TimelineDelegate final : public QStyledItemDelegate {
  public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter* p, const QStyleOptionViewItem& opt, const QModelIndex& idx) const override {
        QStyledItemDelegate::paint(p, opt, idx);
        auto m = idx.data(Qt::UserRole).toJsonObject();
        if (m.isEmpty())
            return;
        auto rect = opt.rect.adjusted(4, 6, -4, -6);
        auto duration = m["duration"].toDouble(1);
        auto x = [&](QString key) { return rect.left() + rect.width() * m[key].toDouble() / duration; };
        if (m.contains("readyMs") && m.contains("startedMs"))
            p->fillRect(
                QRectF(x("readyMs"), rect.top(), qMax(1., x("startedMs") - x("readyMs")), rect.height()),
                QColor("#e7ba75"));
        QString begin = m.contains("startedMs") ? "startedMs" : "finishedMs";
        if (m.contains(begin))
            p->fillRect(QRectF(x(begin), rect.top(), qMax(2., x("finishedMs") - x(begin)), rect.height()),
                        QColor("#83dce2"));
    }
};
void Editor::State::buildGantt() {
    ganttPanel = new QWidget;
    auto layout = new QVBoxLayout(ganttPanel);
    ganttEmpty = new QLabel("Run the graph to measure queue and execution time.");
    layout->addWidget(ganttEmpty);
    auto tools = new QWidget;
    tools->setObjectName("timelineTools");
    auto row = new QHBoxLayout(tools);
    row->setContentsMargins(0, 0, 0, 0);
    row->addWidget(new QLabel("Ready queue   /   Execution"));
    row->addStretch();
    auto control = [&](QString label, double factor) {
        auto b = new QPushButton(label);
        row->addWidget(b);
        QObject::connect(b, &QPushButton::clicked, ui, [=] {
            timelineZoom = factor == 0 ? 1 : qBound(1., timelineZoom * factor, 8.);
            refreshRun();
        });
    };
    control("−", .5);
    control("+", 2);
    control("Fit run", 0);
    layout->addWidget(tools);
    gantt = new QTreeWidget;
    gantt->setObjectName("ganttRows");
    gantt->setRootIsDecorated(false);
    gantt->setHeaderLabels({"Step", "State", "Timeline", "Queue", "Run"});
    gantt->header()->setStretchLastSection(false);
    gantt->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    gantt->setItemDelegateForColumn(2, new TimelineDelegate(gantt));
    layout->addWidget(gantt, 1);
    contents["gantt"] = ganttPanel;
    QObject::connect(gantt, &QTreeWidget::itemClicked, ui,
                     [this](QTreeWidgetItem* item, int) { select(item->text(0)); });
    QObject::connect(gantt, &QTreeWidget::itemActivated, ui,
                     [this](QTreeWidgetItem* item, int) { select(item->text(0)); });
}
void Editor::State::refreshRun() {
    const auto reports = run.value("nodes").toObject(), outputs = run.value("outputs").toObject();
    canvas->reports = reports;
    canvas->update();
    QString phase = run.value("phase").toString();
    status->setText(cancelling        ? "Cancelling…"
                    : running         ? "Pipeline running…"
                    : phase.isEmpty() ? "Ready"
                                      : QString("Pipeline %1.").arg(phase));
    auto id = doc["selection"].toString();
    auto report = reports.value(id).toObject();
    if (inspectReport) {
        QString text = report["status"].toString("Run to inspect this step.");
        if (outputs.contains(id))
            text += " · " + display(outputs[id]);
        if (report.contains("preview"))
            text += " · Preview " + display(report["preview"]);
        if (report.contains("reason"))
            text += "\n" + report["reason"].toString();
        inspectReport->setText(text);
    }
    if (defaultViewer) {
        auto ns = ui->graph()["nodes"].toArray();
        auto key = ns.last().toObject()["id"].toString();
        QString text = outputs.contains(key) ? display(outputs[key]) : "Run the pipeline to view its output";
        defaultViewer->setTextFormat(Qt::PlainText);
        defaultViewer->setText(text);
    }
    if (defaultResults) {
        QStringList lines;
        for (auto k : outputs.keys())
            lines << k + "   " + display(outputs[k]);
        defaultResults->setTextFormat(Qt::PlainText);
        defaultResults->setText(lines.isEmpty() ? "Run the pipeline to inspect results." : lines.join("\n"));
    }
    gantt->setVisible(!reports.isEmpty());
    ganttPanel->findChild<QWidget*>("timelineTools")->setVisible(!reports.isEmpty());
    ganttEmpty->setAlignment(Qt::AlignTop);
    ganttEmpty->setVisible(reports.isEmpty());
    gantt->clear();
    if (reports.isEmpty())
        return;
    gantt->setColumnWidth(0, 100);
    gantt->setColumnWidth(1, 80);
    gantt->setColumnWidth(2, qMax(110, gantt->viewport()->width() - 350) * timelineZoom);
    gantt->setColumnWidth(3, 78);
    gantt->setColumnWidth(4, 82);
    for (auto v : ui->graph()["nodes"].toArray()) {
        auto name = v.toObject()["id"].toString();
        auto r = reports[name].toObject();
        auto elapsed = [&](QString end, QString begin) {
            return r.contains(end) && r.contains(begin)
                       ? QString::number(r[end].toDouble() - r[begin].toDouble(), 'f', 2) + " ms"
                       : QString("—");
        };
        auto item = new QTreeWidgetItem(gantt, {name,
                                                r["status"].toString(),
                                                {},
                                                elapsed("startedMs", "readyMs"),
                                                elapsed("finishedMs", "startedMs")});
        r["duration"] = qMax(.001, run["elapsedMs"].toDouble());
        if (!r.contains("finishedMs") && r.contains("startedMs"))
            r["finishedMs"] = r["duration"];
        item->setData(2, Qt::UserRole, r);
        item->setSelected(name == id);
    }
}
} // namespace smartflow
