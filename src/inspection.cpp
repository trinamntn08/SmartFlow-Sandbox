#include "editor_state.h"
#include "canvas.h"
#include <QCheckBox>
#include <QComboBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QTreeWidget>
#include <QVBoxLayout>
namespace smartflow {
static QString jsonText(QJsonValue v) {
    if (v.isUndefined())
        return {};
    auto json = QJsonDocument(Array{v}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(json.mid(1, json.size() - 2));
}
static QString display(QJsonValue v) {
    const auto image = v.toObject();
    const auto width = image.value("width").toInteger(), height = image.value("height").toInteger();
    if (image.size() == 4 && image.value("format") == "png" && width > 0 && height > 0 &&
        image.value("data").toString().startsWith("iVBORw0KGgo"))
        return QString("PNG image · %1 × %2 pixels").arg(width).arg(height);
    return jsonText(v);
}
// The inspector and the Use panel edit parameters by the same rules: a checkbox for a boolean, and a
// line for a number within its range, a text or any other JSON value.
QList<Editor::State::Field> Editor::State::buildFields(QVBoxLayout* layout, const Object& algorithm,
                                                       const Object& params, QString prefix,
                                                       std::shared_ptr<bool> live,
                                                       std::function<void(QString, QJsonValue)> commit) {
    QList<Field> made;
    const auto fields = algorithm["parameters"].toObject();
    // Two controls of a component can carry the same label, one from each step. They are told
    // apart by their own names.
    QMap<QString, int> labelled;
    for (auto name : fields.keys())
        ++labelled[fields[name].toObject().value("label").toString(name)];
    for (auto name : fields.keys()) {
        const auto rule = fields[name].toObject();
        auto fallback = rule.value("default");
        auto val = params.value(name);
        if (val.isUndefined())
            val = fallback;
        auto label = rule["label"].toString(name);
        if (labelled[label] > 1)
            label += " (" + name + ")";
        layout->addWidget(new QLabel(label));
        if (fallback.isBool()) {
            auto check = new QCheckBox;
            check->setChecked(val.toBool());
            layout->addWidget(check);
            check->setAccessibleName(label);
            check->setObjectName(prefix + name);
            QObject::connect(check, &QCheckBox::toggled, ui, [=](bool b) {
                if (*live)
                    commit(name, b);
            });
            made << Field{name, check, [=](QJsonValue v) {
                              QSignalBlocker quiet(check);
                              check->setChecked((v.isUndefined() ? fallback : v).toBool());
                          }};
            continue;
        }
        auto text = [=](QJsonValue v) {
            if (v.isUndefined())
                v = fallback;
            return v.isString() ? v.toString() : jsonText(v);
        };
        auto field = new QLineEdit(text(val));
        field->setAccessibleName(label);
        field->setObjectName(prefix + name);
        layout->addWidget(field);
        auto error = new QLabel;
        error->setStyleSheet("color:#ffc49d;");
        error->hide();
        layout->addWidget(error);
        QObject::connect(field, &QLineEdit::editingFinished, field, [=] {
            if (!*live || !field->isModified())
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
                commit(name, v);
            }
        });
        // What the person is typing stays; anything else follows the saved value.
        made << Field{name, field, [=](QJsonValue v) {
                          if (field->isModified() || field->text() == text(v))
                              return;
                          field->setText(text(v));
                          error->hide();
                      }};
    }
    return made;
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
    // Taking the body away ends the edit of a field in it. What was typed there belongs to the step
    // that was shown, so that body's callbacks are switched off first.
    if (inspectorLive)
        *inspectorLive = false;
    auto live = inspectorLive = std::make_shared<bool>(true);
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
    // A registered step offers its algorithms. A component instance has one definition, and its
    // exposed controls are edited like parameters and saved in the instance's params.
    auto* step = options.registry.step(node["contract"].toObject());
    const auto contract = contractOf(options.registry, node), algorithm = algorithmOf(options.registry, node);
    auto heading = new QLabel;
    heading->setTextFormat(Qt::PlainText);
    heading->setObjectName("inspectorTitle");
    auto title = contract["title"].toString();
    if (title.isEmpty())
        title = isInstance(node) ? node["component"].toObject().value("title").toString("Component")
                                 : node["contract"].toObject().value("id").toString();
    if (!algorithm.isEmpty())
        title += " – " + algorithm["title"].toString();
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
            if (!*live)
                return;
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
    if (!algorithm.isEmpty())
        buildFields(layout, algorithm, node["params"].toObject(), "param-", live,
                    [=](QString name, QJsonValue v) {
                        auto current = findNode(ui->graph(), id);
                        if (current != node)
                            return;
                        auto settings = current["params"].toObject();
                        settings[name] = v;
                        current["params"] = settings;
                        updateNode(current);
                    });
    if (!contract.isEmpty()) {
        const auto inputs = contract["inputs"].toObject();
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
                const auto n = v.toObject();
                auto names = outputsOf(contractOf(options.registry, n)).keys();
                for (auto name : names) {
                    auto from = endpoint(n["id"].toString(), name);
                    if (wireIssue(graph, options.registry, from, to).isEmpty())
                        choice->addItem(from["node"].toString() + (names.size() > 1 ? " · " : ".") + name,
                                        from);
                }
            }
            int idx = choice->findData(current);
            if (idx < 0 && !current.isEmpty()) {
                choice->addItem("Unavailable · " + current["node"].toString(), current);
                idx = choice->count() - 1;
            }
            choice->setCurrentIndex(qMax(0, idx));
            layout->addWidget(choice);
            QObject::connect(choice, &QComboBox::activated, ui, [=](int i) {
                if (*live)
                    connectPorts(choice->itemData(i).toJsonObject(), to, {});
            });
        }
    }
    inspectReport = new QLabel;
    inspectReport->setTextFormat(Qt::PlainText);
    inspectReport->setWordWrap(true);
    layout->addWidget(inspectReport);
    auto remove = new QPushButton("Remove node");
    remove->setEnabled(graph["nodes"].toArray().size() > 1);
    layout->addWidget(remove);
    QObject::connect(remove, &QPushButton::clicked, ui, [=] {
        if (*live)
            erase(id);
    });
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
        // A step still waiting for a thread has queued from readyMs until now.
        QString queued = m.contains("startedMs") ? "startedMs" : m["status"] == "ready" ? "duration" : "";
        if (m.contains("readyMs") && !queued.isEmpty())
            p->fillRect(QRectF(x("readyMs"), rect.top(), qMax(1., x(queued) - x("readyMs")), rect.height()),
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
    // A row carries the node it selects: its own step, or the instance a component's step belongs to.
    QObject::connect(gantt, &QTreeWidget::itemClicked, ui,
                     [this](QTreeWidgetItem* item, int) { select(item->data(0, Qt::UserRole).toString()); });
    QObject::connect(gantt, &QTreeWidget::itemActivated, ui,
                     [this](QTreeWidgetItem* item, int) { select(item->data(0, Qt::UserRole).toString()); });
}
// The result and progress of the Use panel: the chosen output of the chosen tool in the shown run.
void Editor::State::refreshUseRun() {
    if (!usePanel)
        return;
    const auto tool = useTool->currentData().toString(), output = useOutput->currentData().toString();
    const auto report = run.value("nodes").toObject().value(tool).toObject();
    const auto values = run.value("values").toObject().value(tool).toObject();
    const auto phase = run.value("phase").toString();
    QString text;
    bool problem = false;
    if (values.contains(output))
        text = display(values.value(output));
    else if (report.contains("reason")) {
        text = report.value("reason").toString();
        problem = true;
    } else if (running)
        // Instance previews use the exposed output IDs, just like their settled values.
        text = report.value("preview").toObject().contains(output)
                   ? "Preview " + display(report.value("preview").toObject().value(output))
                   : QString("Running…");
    else if (phase == "cancelled" || phase == "failed" || phase == "complete") {
        text = phase == "cancelled" ? "The run was cancelled before this output was ready."
               : phase == "failed"  ? "The run failed before this output was ready."
                                    : "The run produced no value for this output.";
        problem = true;
    } else
        text = "Run the pipeline to view its output";
    if (useResult->property("problem").toBool() != problem) {
        useResult->setProperty("problem", problem);
        useResult->style()->unpolish(useResult);
        useResult->style()->polish(useResult);
    }
    useResult->setText(text);
    const int total = run.value("total").toInt();
    const auto count =
        QString("%1/%2 %3").arg(run.value("completed").toInt()).arg(total).arg(total == 1 ? "step" : "steps");
    useProgress->setText(cancelling        ? (total > 0 ? count + " · cancelling" : QString("Cancelling…"))
                         : running         ? (total > 0 ? count + " · running" : QString("Starting…"))
                         : phase.isEmpty() ? QString("Not run yet")
                                           : count + " · " + phase);
}
void Editor::State::refreshRun() {
    const auto reports = run.value("nodes").toObject(), outputs = run.value("outputs").toObject(),
               scopes = run.value("scopes").toObject();
    // A step of a component instance is named after both, as the run's own messages name it.
    auto named = [&](const QString& step) {
        const auto scope = scopes.value(step).toObject();
        return scope.isEmpty() ? step : scope["instance"].toString() + " / " + scope["node"].toString();
    };
    canvas->reports = reports;
    canvas->update();
    refreshUseRun();
    QString phase = run.value("phase").toString();
    int total = run.value("total").toInt();
    QString active = "Pipeline running…";
    if (total > 0)
        active += QString(" %1/%2 %3").arg(run.value("completed").toInt()).arg(total).arg(
            total == 1 ? "step" : "steps");
    status->setText(cancelling        ? "Cancelling…"
                    : running         ? active
                    : phase.isEmpty() ? "Ready"
                                      : QString("Pipeline %1.").arg(phase));
    status->setToolTip(status->text());
    auto id = doc["selection"].toString();
    auto report = reports.value(id).toObject();
    if (inspectReport) {
        QString text = report["status"].toString("Run to inspect this step.");
        const auto ports = run.value("values").toObject().value(id).toObject();
        if (ports.size() > 1)
            for (auto port : ports.keys())
                text += "\n" + port + " · " + display(ports[port]);
        else if (outputs.contains(id))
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
            lines << named(k) + "   " + display(outputs[k]);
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
    // One row per step in graph order. An instance has a row for each of its steps, in the order of
    // its definition, instead of one for itself.
    struct Row {
        QString label, step, node;
    };
    QList<Row> rows;
    for (auto v : ui->graph()["nodes"].toArray()) {
        const auto node = v.toObject();
        auto name = node["id"].toString();
        QMap<QString, QString> inner; // body node -> step ID
        for (auto i = scopes.begin(); i != scopes.end(); ++i)
            if (i.value().toObject().value("instance") == name)
                inner[i.value().toObject().value("node").toString()] = i.key();
        if (inner.isEmpty()) {
            rows << Row{name, name, name};
            continue;
        }
        for (auto b : node["component"].toObject().value("graph").toObject().value("nodes").toArray()) {
            auto local = b.toObject().value("id").toString();
            if (inner.contains(local))
                rows << Row{name + " / " + local, inner[local], name};
        }
    }
    const int first = scopes.isEmpty() ? 100 : 160; // room for "instance / step"
    gantt->setColumnWidth(0, first);
    gantt->setColumnWidth(1, 96);
    gantt->setColumnWidth(2, qMax(110, gantt->viewport()->width() - 266 - first) * timelineZoom);
    gantt->setColumnWidth(3, 78);
    gantt->setColumnWidth(4, 82);
    for (const auto& row : rows) {
        auto name = row.label;
        auto r = reports[row.step].toObject();
        auto elapsed = [&](QString end, QString begin) {
            return r.contains(end) && r.contains(begin)
                       ? QString::number(r[end].toDouble() - r[begin].toDouble(), 'f', 2) + " ms"
                       : QString("—");
        };
        auto state = r.value("status").toString();
        double fraction = r.value("fraction").toDouble();
        if (state == "running" && fraction > 0)
            state += QString(" %1%").arg(qRound(fraction * 100));
        auto item = new QTreeWidgetItem(
            gantt, {name, state, {}, elapsed("startedMs", "readyMs"), elapsed("finishedMs", "startedMs")});
        // Why a step failed or was skipped: the last line of the reason. The inspector shows all of it.
        auto lines = r.value("reason").toString().split('\n', Qt::SkipEmptyParts);
        if (!lines.isEmpty())
            for (int column = 0; column < gantt->columnCount(); ++column)
                item->setToolTip(column,
                                 Qt::convertFromPlainText(lines.last().trimmed(), Qt::WhiteSpaceNormal));
        r["duration"] = qMax(.001, run["elapsedMs"].toDouble());
        if (!r.contains("finishedMs") && r.contains("startedMs"))
            r["finishedMs"] = r["duration"];
        item->setData(0, Qt::UserRole, row.node);
        item->setData(2, Qt::UserRole, r);
        item->setSelected(row.node == id);
    }
}
} // namespace smartflow
