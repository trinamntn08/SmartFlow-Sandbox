#include "inspection.h"
#include "../workspaceState.h"
#include "canvasWidget.h"
#include <smartflow/workflowComponent.h>
#include <smartflow/graph.h>
#include <QCheckBox>
#include <QComboBox>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace smartflow
{
static QString jsonText(QJsonValue value)
{
    if (value.isUndefined())
        return {};
    auto json{QJsonDocument(Array{value}).toJson(QJsonDocument::Compact)};
    return QString::fromUtf8(json.mid(1, json.size() - 2));
}

static QString display(QJsonValue value)
{
    const auto image{value.toObject()};
    const auto width{image.value("width").toInteger()};
    const auto height{image.value("height").toInteger()};
    if (image.size() == 4 && image.value("format") == "png" && width > 0 && height > 0 &&
        image.value("data").toString().startsWith("iVBORw0KGgo"))
        return QString("PNG image · %1 × %2 pixels").arg(width).arg(height);
    return jsonText(value);
}

// The inspector and the Use panel edit parameters by the same rules: a checkbox for a boolean, and a
// line for a number within its range, a text or any other JSON value.
WorkspaceInspection::WorkspaceInspection(WorkspaceState& workspaceState) : workspaceState(workspaceState) {}

QList<WorkspaceInspection::Field> WorkspaceInspection::buildFields(QVBoxLayout* layout, const Object& algorithm,
                                                                   const Object& params, QString prefix,
                                                                   std::shared_ptr<bool> live,
                                                                   std::function<void(QString, QJsonValue)> commit)
{
    QList<Field> made;
    const auto fields{algorithm["parameters"].toObject()};
    // Two controls of a component can carry the same label, one from each step. They are told
    // apart by their own names.
    QMap<QString, int> labelled;
    for (auto name : fields.keys())
        ++labelled[fields[name].toObject().value("label").toString(name)];
    for (auto name : fields.keys())
    {
        const auto rule{fields[name].toObject()};
        auto fallback{rule.value("default")};
        auto val{params.value(name)};
        if (val.isUndefined())
            val = fallback;
        auto label{rule["label"].toString(name)};
        if (labelled[label] > 1)
            label += " (" + name + ")";
        layout->addWidget(new QLabel(label));
        if (fallback.isBool())
        {
            auto check{new QCheckBox};
            check->setChecked(val.toBool());
            layout->addWidget(check);
            check->setAccessibleName(label);
            check->setObjectName(prefix + name);
            QObject::connect(check, &QCheckBox::toggled, workspaceState.ui,
                             [=](bool checked)
                             {
                                 if (*live)
                                     commit(name, checked);
                             });
            made << Field{name, check,
                          [=](QJsonValue fieldValue)
                          {
                              QSignalBlocker quiet{check};
                              check->setChecked((fieldValue.isUndefined() ? fallback : fieldValue).toBool());
                          }};
            continue;
        }
        auto text{[=](QJsonValue fieldValue)
                  {
                      if (fieldValue.isUndefined())
                          fieldValue = fallback;
                      return fieldValue.isString() ? fieldValue.toString() : jsonText(fieldValue);
                  }};
        auto field{new QLineEdit(text(val))};
        field->setAccessibleName(label);
        field->setObjectName(prefix + name);
        layout->addWidget(field);
        auto error{new QLabel};
        error->setStyleSheet("color:#ffc49d;");
        error->hide();
        layout->addWidget(error);
        QObject::connect(field, &QLineEdit::editingFinished, field,
                         [=]
                         {
                             if (!*live || !field->isModified())
                                 return;
                             auto input{field->text()};
                             QJsonValue fieldValue;
                             QString reason;
                             if (fallback.isDouble())
                             {
                                 bool ok;
                                 double value{input.toDouble(&ok)};
                                 if (!ok || !std::isfinite(value))
                                     reason = "Enter a number.";
                                 else if ((rule.contains("min") && value < rule["min"].toDouble()) ||
                                          (rule.contains("max") && value > rule["max"].toDouble()))
                                     reason = "Value is outside the allowed range.";
                                 fieldValue = value;
                             }
                             else if (fallback.isString())
                                 fieldValue = input;
                             else
                             {
                                 auto parsed{QJsonDocument::fromJson(("[" + input + "]").toUtf8()).array()};
                                 if (parsed.size() != 1)
                                     reason = "Enter a JSON value.";
                                 else
                                     fieldValue = parsed.first();
                             }
                             error->setText(reason);
                             error->setVisible(!reason.isEmpty());
                             if (reason.isEmpty())
                             {
                                 field->setModified(false);
                                 commit(name, fieldValue);
                             }
                         });
        // What the person is typing stays; anything else follows the saved value.
        made << Field{name, field,
                      [=](QJsonValue fieldValue)
                      {
                          if (field->isModified() || field->text() == text(fieldValue))
                              return;
                          field->setText(text(fieldValue));
                          error->hide();
                      }};
    }
    return made;
}

void WorkspaceInspection::refreshInspector()
{
    auto id{workspaceState.projectState.activeWorkspace["selection"].toString()};
    auto graph{workspaceState.ui->graph()};
    auto node{findNode(graph, id)};
    if (workspaceState.widgets.inspectorGraph == graph && id == workspaceState.widgets.inspectorId)
        return;
    workspaceState.widgets.inspectorGraph = graph;
    workspaceState.widgets.inspectorId = id;
    workspaceState.widgets.inspectReport = nullptr;
    // Taking the body away ends the edit of a field in it. What was typed there belongs to the step
    // that was shown, so that body's callbacks are switched off first.
    if (workspaceState.widgets.inspectorLive)
        *workspaceState.widgets.inspectorLive = false;
    auto live{workspaceState.widgets.inspectorLive = std::make_shared<bool>(true)};
    auto old{workspaceState.widgets.inspector->takeWidget()};
    if (old)
    {
        old->hide();
        old->deleteLater();
    }
    auto body{new QWidget};
    auto layout{new QVBoxLayout(body)};
    layout->setAlignment(Qt::AlignTop);
    layout->setSpacing(6);
    if (node.isEmpty())
    {
        layout->addWidget(new QLabel("Select a step to inspect it."));
        workspaceState.widgets.inspector->setWidget(body);
        return;
    }
    // A registered step offers its algorithms. A component instance has one definition, and its
    // exposed controls are edited like parameters and saved in the instance's params.
    auto* step{workspaceState.registry.step(node["contract"].toObject())};
    const auto contract{contractOf(workspaceState.registry, node)};
    const auto algorithm{algorithmOf(workspaceState.registry, node)};
    auto heading{new QLabel};
    heading->setTextFormat(Qt::PlainText);
    heading->setObjectName("inspectorTitle");
    auto title{contract["title"].toString()};
    if (title.isEmpty())
        title = isInstance(node) ? node["component"].toObject().value("title").toString("Component")
                                 : node["contract"].toObject().value("id").toString();
    if (!algorithm.isEmpty())
        title += " – " + algorithm["title"].toString();
    heading->setText(title);
    auto font{heading->font()};
    font.setBold(true);
    heading->setFont(font);
    layout->addWidget(heading);
    layout->addWidget(new QLabel(id));
    if (step)
    {
        layout->addWidget(new QLabel("Algorithm"));
        auto box{new QComboBox};
        box->setAccessibleName("Algorithm");
        layout->addWidget(box);
        for (auto& implementation : step->algorithms)
        {
            auto descriptor{implementation.descriptor};
            box->addItem(descriptor["title"].toString(),
                         ref(descriptor["id"].toString(), descriptor["version"].toInt()));
        }
        box->setCurrentIndex(box->findData(node["algorithm"].toObject()));
        QObject::connect(box, &QComboBox::activated, workspaceState.ui,
                         [=](int index)
                         {
                             if (!*live)
                                 return;
                             auto updatedNode{node};
                             auto selectedAlgorithm{step->algorithms[index].descriptor};
                             updatedNode["algorithm"] = box->itemData(index).toJsonObject();
                             auto next{defaults(selectedAlgorithm)};
                             auto prev{updatedNode["params"].toObject()};
                             for (auto name : next.keys())
                                 if (prev.value(name).type() == next.value(name).type())
                                     next[name] = prev[name];
                             updatedNode["params"] = next;
                             workspaceState.editing.updateNode(updatedNode);
                         });
    }
    if (!algorithm.isEmpty())
        buildFields(layout, algorithm, node["params"].toObject(), "param-", live,
                    [=](QString name, QJsonValue fieldValue)
                    {
                        auto current{findNode(workspaceState.ui->graph(), id)};
                        if (current != node)
                            return;
                        auto settings{current["params"].toObject()};
                        settings[name] = fieldValue;
                        current["params"] = settings;
                        workspaceState.editing.updateNode(current);
                    });
    if (!contract.isEmpty())
    {
        const auto inputs{contract["inputs"].toObject()};
        for (auto port : inputs.keys())
        {
            layout->addWidget(new QLabel("Input · " + port + "  (" + inputs[port].toString() + ")"));
            auto choice{new QComboBox};
            choice->setAccessibleName(port + " input");
            auto to{endpoint(id, port)};
            choice->addItem("Disconnected", Object{});
            Object current;
            for (auto edgeValue : graph["edges"].toArray())
            {
                auto edge{edgeValue.toObject()};
                if (edge["to"] == to)
                    current = edge["from"].toObject();
            }
            for (auto nodeValue : graph["nodes"].toArray())
            {
                const auto candidate{nodeValue.toObject()};
                auto names{outputsOf(contractOf(workspaceState.registry, candidate)).keys()};
                for (auto name : names)
                {
                    auto from{endpoint(candidate["id"].toString(), name)};
                    if (wireIssue(graph, workspaceState.registry, from, to).isEmpty())
                        choice->addItem(from["node"].toString() + (names.size() > 1 ? " · " : ".") + name, from);
                }
            }
            int idx{choice->findData(current)};
            if (idx < 0 && !current.isEmpty())
            {
                choice->addItem("Unavailable · " + current["node"].toString(), current);
                idx = choice->count() - 1;
            }
            choice->setCurrentIndex(qMax(0, idx));
            layout->addWidget(choice);
            QObject::connect(choice, &QComboBox::activated, workspaceState.ui,
                             [=](int i)
                             {
                                 if (*live)
                                     workspaceState.editing.connectPorts(choice->itemData(i).toJsonObject(), to, {});
                             });
        }
    }
    workspaceState.widgets.inspectReport = new QLabel;
    workspaceState.widgets.inspectReport->setTextFormat(Qt::PlainText);
    workspaceState.widgets.inspectReport->setWordWrap(true);
    layout->addWidget(workspaceState.widgets.inspectReport);
    auto remove{new QPushButton("Remove node")};
    remove->setEnabled(graph["nodes"].toArray().size() > 1);
    layout->addWidget(remove);
    QObject::connect(remove, &QPushButton::clicked, workspaceState.ui,
                     [=]
                     {
                         if (*live)
                             workspaceState.editing.erase(id);
                     });
    workspaceState.widgets.inspector->setWidget(body);
}

// The result and progress of the Use panel: the chosen output of the chosen tool in the shown run.
void WorkspaceInspection::refreshUseRun()
{
    if (!workspaceState.widgets.usePanel)
        return;
    const auto tool{workspaceState.widgets.useTool->currentData().toString()};
    const auto output{workspaceState.widgets.useOutput->currentData().toString()};
    const auto report{workspaceState.runState.report.value("nodes").toObject().value(tool).toObject()};
    const auto values{workspaceState.runState.report.value("values").toObject().value(tool).toObject()};
    const auto phase{workspaceState.runState.report.value("phase").toString()};
    QString text;
    bool problem{false};
    if (values.contains(output))
        text = display(values.value(output));
    else if (report.contains("reason"))
    {
        text = report.value("reason").toString();
        problem = true;
    }
    else if (workspaceState.runState.running)
        // Instance previews use the exposed output IDs, just like their settled values.
        text = report.value("preview").toObject().contains(output)
                   ? "Preview " + display(report.value("preview").toObject().value(output))
                   : QString("Running…");
    else if (phase == "cancelled" || phase == "failed" || phase == "complete")
    {
        text = phase == "cancelled" ? "The run was cancelled before this output was ready."
               : phase == "failed"  ? "The run failed before this output was ready."
                                    : "The run produced no value for this output.";
        problem = true;
    }
    else
        text = "Run the pipeline to view its output";
    if (workspaceState.widgets.useResult->property("problem").toBool() != problem)
    {
        workspaceState.widgets.useResult->setProperty("problem", problem);
        workspaceState.widgets.useResult->style()->unpolish(workspaceState.widgets.useResult);
        workspaceState.widgets.useResult->style()->polish(workspaceState.widgets.useResult);
    }
    workspaceState.widgets.useResult->setText(text);
    const int total{workspaceState.runState.report.value("total").toInt()};
    const int completed{workspaceState.runState.report.value("completed").toInt()};
    const QString count{QString("%1/%2 %3").arg(completed).arg(total).arg(total == 1 ? "step" : "steps")};
    workspaceState.widgets.useProgress->setText(
        workspaceState.runState.cancelling ? (total > 0 ? count + " · cancelling" : QString("Cancelling…"))
        : workspaceState.runState.running  ? (total > 0 ? count + " · running" : QString("Starting…"))
        : phase.isEmpty()                  ? QString("Not run yet")
                                           : count + " · " + phase);
}

void WorkspaceInspection::refreshRun()
{
    const auto reports{workspaceState.runState.report.value("nodes").toObject()};
    const auto outputs{workspaceState.runState.report.value("outputs").toObject()};
    const auto scopes{workspaceState.runState.report.value("scopes").toObject()};
    // A step of a component instance is named after both, as the run's own messages name it.
    auto named{[&](const QString& step)
               {
                   const auto scope{scopes.value(step).toObject()};
                   return scope.isEmpty() ? step : scope["instance"].toString() + " / " + scope["node"].toString();
               }};
    workspaceState.widgets.canvas->reports = reports;
    workspaceState.widgets.canvas->update();
    refreshUseRun();
    QString phase{workspaceState.runState.report.value("phase").toString()};
    int total{workspaceState.runState.report.value("total").toInt()};
    QString active{"Pipeline running…"};
    if (total > 0)
    {
        const int completed{workspaceState.runState.report.value("completed").toInt()};
        active += QString(" %1/%2 %3").arg(completed).arg(total).arg(total == 1 ? "step" : "steps");
    }
    workspaceState.widgets.status->setText(workspaceState.runState.cancelling ? "Cancelling…"
                                           : workspaceState.runState.running  ? active
                                           : phase.isEmpty()                  ? "Ready"
                                                                              : QString("Pipeline %1.").arg(phase));
    workspaceState.widgets.status->setToolTip(workspaceState.widgets.status->text());
    auto id{workspaceState.projectState.activeWorkspace["selection"].toString()};
    auto report{reports.value(id).toObject()};
    if (workspaceState.widgets.inspectReport)
    {
        QString text{report["status"].toString("Run to inspect this step.")};
        const auto ports{workspaceState.runState.report.value("values").toObject().value(id).toObject()};
        if (ports.size() > 1)
            for (auto port : ports.keys())
                text += "\n" + port + " · " + display(ports[port]);
        else if (outputs.contains(id))
            text += " · " + display(outputs[id]);
        if (report.contains("preview"))
            text += " · Preview " + display(report["preview"]);
        if (report.contains("reason"))
            text += "\n" + report["reason"].toString();
        workspaceState.widgets.inspectReport->setText(text);
    }
    if (workspaceState.widgets.defaultViewer)
    {
        auto ns{workspaceState.ui->graph()["nodes"].toArray()};
        auto key{ns.last().toObject()["id"].toString()};
        QString text{outputs.contains(key) ? display(outputs[key]) : "Run the pipeline to view its output"};
        workspaceState.widgets.defaultViewer->setTextFormat(Qt::PlainText);
        workspaceState.widgets.defaultViewer->setText(text);
    }
    if (workspaceState.widgets.defaultResults)
    {
        QStringList lines;
        for (auto stepId : outputs.keys())
            lines << named(stepId) + "   " + display(outputs[stepId]);
        workspaceState.widgets.defaultResults->setTextFormat(Qt::PlainText);
        workspaceState.widgets.defaultResults->setText(lines.isEmpty() ? "Run the pipeline to inspect results."
                                                                       : lines.join("\n"));
    }
    workspaceState.gantt.refreshGantt();
}
} // namespace smartflow
