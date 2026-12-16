#include "inspection.h"
#include "../../flow/graphTypes.h"
#include "../workspaceState.h"
#include "workspaceUi.h"
#include "canvasWidget.h"
#include "widgetHelpers.h"
#include <smartflow/workflowWorkspaceWidget.h>
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/validation.h>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <utility>

namespace smartflow
{
/// @brief Lets the workspace undo or redo edits after a parameter's local history is exhausted.
class InspectorTextField final : public QLineEdit
{
  public:
    using QLineEdit::QLineEdit;

  protected:
    bool event(QEvent* event) override
    {
        if (event->type() == QEvent::ShortcutOverride && !isModified())
        {
            const auto key{static_cast<QKeyEvent*>(event)};
            if ((key->matches(QKeySequence::Undo) && !isUndoAvailable()) ||
                (key->matches(QKeySequence::Redo) && !isRedoAvailable()))
            {
                event->ignore();
                return false;
            }
        }
        return QLineEdit::event(event);
    }
};

static QString jsonText(QJsonValue value)
{
    if (value.isUndefined())
        return {};
    QByteArray json{QJsonDocument(Array{value}).toJson(QJsonDocument::Compact)};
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
WorkspaceInspection::WorkspaceInspection(WorkspaceState& workspaceState, WorkspaceUi& workspaceUi)
    : workspaceState(workspaceState), workspaceUi(workspaceUi)
{
}

QList<WorkspaceInspection::Field>
WorkspaceInspection::buildFields(QVBoxLayout* layout, const Object& algorithm, const Object& params, QString prefix,
                                 std::shared_ptr<bool> live, std::function<void(QString, QJsonValue, bool)> commit)
{
    QList<Field> made;
    const auto fields{algorithm["parameters"].toObject()};
    // Two controls of a component can carry the same label, one from each step. They are told
    // apart by their own names.
    QMap<QString, int> labelled;
    for (const QString& name : fields.keys())
        ++labelled[fields[name].toObject().value("label").toString(name)];
    for (const QString& name : fields.keys())
    {
        const auto rule{fields[name].toObject()};
        QJsonValue fallback{rule.value("default")};
        QJsonValue val{params.value(name)};
        if (val.isUndefined())
            val = fallback;
        auto label{rule["label"].toString(name)};
        if (labelled[label] > 1)
            label += " (" + name + ")";
        layout->addWidget(widget_helpers::plainLabel(label));
        if (fallback.isBool())
        {
            auto check{new QCheckBox};
            check->setChecked(val.toBool());
            layout->addWidget(check);
            check->setAccessibleName(label);
            check->setObjectName(prefix + name);
            QObject::connect(check, &QCheckBox::toggled, &workspaceUi.editor,
                             [=](bool checked)
                             {
                                 if (*live)
                                     commit(name, checked, false);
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
        QLineEdit* field{prefix == "param-" ? new InspectorTextField(text(val)) : new QLineEdit(text(val))};
        field->setAccessibleName(label);
        field->setObjectName(prefix + name);
        layout->addWidget(field);
        auto error{new QLabel};
        widget_helpers::emphasize(*error);
        error->hide();
        layout->addWidget(error);
        const auto commitText{[=](bool keepFocus)
                              {
                                  if (!*live || !field->isModified())
                                      return;
                                  QString input{field->text()};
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
                                      const Array parsed(QJsonDocument::fromJson(("[" + input + "]").toUtf8()).array());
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
                                      commit(name, fieldValue, keepFocus && field->hasFocus());
                                  }
                              }};
        QObject::connect(field, &QLineEdit::returnPressed, field, [commitText] { commitText(true); });
        QObject::connect(field, &QLineEdit::editingFinished, field, [commitText] { commitText(false); });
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

void WorkspaceInspection::discardDrafts()
{
    silence();
    inspectorGraph = {};
    focusAfterCommit.clear();
}

void WorkspaceInspection::silence()
{
    if (inspectorLive)
        *inspectorLive = false;
}

void WorkspaceInspection::travelFromKeyboard(bool back)
{
    auto field{qobject_cast<QLineEdit*>(QApplication::focusWidget())};
    QWidget* body{workspaceUi.widgets.inspector->widget()};
    if (field)
    {
        const bool local{back ? field->isUndoAvailable() : field->isRedoAvailable()};
        if (!body || !body->isAncestorOf(field) || field->isModified() || local)
        {
            if (back)
                field->undo();
            else
                field->redo();
            return;
        }
        focusAfterCommit = field->objectName();
    }
    const QPointer<WorkflowWorkspaceWidget> owner{&workspaceUi.editor};
    workspaceState.editing.travel(back);
    if (owner)
        focusAfterCommit.clear();
}

void WorkspaceInspection::refreshInspector()
{
    auto id{workspaceState.projectState.workspace()["selection"].toString()};
    Object graph{workspaceState.graph()};
    Object node{findNode(graph, id)};
    if (inspectorGraph == graph && id == inspectorId)
        return;
    QString requestedFocus{std::exchange(focusAfterCommit, QString{})};
    if (inspectorId != id || inspectorGraph.value("id") != graph.value("id"))
        requestedFocus.clear();
    inspectorGraph = graph;
    inspectorId = id;
    workspaceUi.widgets.inspectReport = nullptr;
    // Taking the body away ends the edit of a field in it. What was typed there belongs to the step
    // that was shown, so that body's callbacks are switched off first.
    if (inspectorLive)
        *inspectorLive = false;
    std::shared_ptr<bool> live{inspectorLive = std::make_shared<bool>(true)};
    QWidget* old{workspaceUi.widgets.inspector->takeWidget()};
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
        workspaceUi.widgets.inspector->setWidget(body);
        return;
    }
    // A registered step offers its algorithms. A component instance has one definition, and its
    // exposed controls are edited like parameters and saved in the instance's params.
    const Step* step{workspaceState.registry.step(node["contract"].toObject())};
    const Object contract{contractOf(workspaceState.registry, node)};
    const Object algorithm{algorithmOf(workspaceState.registry, node)};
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
    widget_helpers::emphasize(*heading);
    layout->addWidget(heading);
    layout->addWidget(widget_helpers::plainLabel(id));
    if (step)
    {
        layout->addWidget(new QLabel("Algorithm"));
        auto box{new QComboBox};
        box->setAccessibleName("Algorithm");
        layout->addWidget(box);
        const detail::VersionedReference currentAlgorithm{
            detail::VersionedReference::fromJson(node["algorithm"].toObject())};
        int selectedIndex{-1};
        for (const Implementation& implementation : step->algorithms)
        {
            const Object& descriptor{implementation.descriptor};
            const detail::VersionedReference identity{detail::VersionedReference::fromJson(descriptor)};
            const Object reference{{"id", identity.id}, {"version", identity.version}};
            if (identity == currentAlgorithm)
                selectedIndex = box->count();
            box->addItem(descriptor["title"].toString(), reference);
        }
        box->setCurrentIndex(selectedIndex);
        QObject::connect(box, &QComboBox::activated, &workspaceUi.editor,
                         [=](int index)
                         {
                             if (!*live || index < 0 || index >= step->algorithms.size() || index == selectedIndex)
                                 return;
                             Object updatedNode{node};
                             Object selectedAlgorithm{step->algorithms[index].descriptor};
                             updatedNode["algorithm"] = box->itemData(index).toJsonObject();
                             Object next{defaults(selectedAlgorithm)};
                             auto prev{updatedNode["params"].toObject()};
                             for (const QString& name : next.keys())
                                 if (prev.value(name).type() == next.value(name).type())
                                     next[name] = prev[name];
                             updatedNode["params"] = next;
                             workspaceState.editing.updateNode(updatedNode);
                         });
    }
    if (!algorithm.isEmpty())
        buildFields(layout, algorithm, node["params"].toObject(), "param-", live,
                    [=](QString name, QJsonValue fieldValue, bool keepFocus)
                    {
                        Object current{findNode(workspaceState.graph(), id)};
                        if (current != node)
                            return;
                        auto settings{current["params"].toObject()};
                        settings[name] = fieldValue;
                        current["params"] = settings;
                        if (keepFocus)
                            focusAfterCommit = "param-" + name;
                        const QPointer<WorkflowWorkspaceWidget> owner{&workspaceUi.editor};
                        workspaceState.editing.updateNode(current);
                        if (owner)
                            focusAfterCommit.clear();
                    });
    if (!contract.isEmpty())
    {
        const auto inputs{contract["inputs"].toObject()};
        for (const QString& port : inputs.keys())
        {
            layout->addWidget(widget_helpers::plainLabel("Input · " + port + "  (" + inputs[port].toString() + ")"));
            auto choice{new QComboBox};
            choice->setAccessibleName(port + " input");
            Object to{endpoint(id, port)};
            choice->addItem("Disconnected", Object{});
            Object current;
            for (const QJsonValue& edgeValue : graph["edges"].toArray())
            {
                auto edge{edgeValue.toObject()};
                if (detail::sameEndpoint(edge["to"].toObject(), to))
                    current = edge["from"].toObject();
            }
            int idx{-1};
            for (const QJsonValue& nodeValue : graph["nodes"].toArray())
            {
                const auto candidate{nodeValue.toObject()};
                QStringList names{outputsOf(contractOf(workspaceState.registry, candidate)).keys()};
                for (const QString& name : names)
                {
                    Object from{endpoint(candidate["id"].toString(), name)};
                    if (wireIssue(graph, workspaceState.registry, from, to).isEmpty())
                    {
                        if (detail::sameEndpoint(from, current))
                            idx = choice->count();
                        choice->addItem(from["node"].toString() + (names.size() > 1 ? " · " : ".") + name, from);
                    }
                }
            }
            if (idx < 0 && !current.isEmpty())
            {
                choice->addItem("Unavailable · " + current["node"].toString(), current);
                idx = choice->count() - 1;
            }
            choice->setCurrentIndex(qMax(0, idx));
            layout->addWidget(choice);
            QObject::connect(choice, &QComboBox::activated, &workspaceUi.editor,
                             [=](int i)
                             {
                                 if (*live)
                                     workspaceState.editing.connectPorts(choice->itemData(i).toJsonObject(), to, {});
                             });
        }
    }
    workspaceUi.widgets.inspectReport = new QLabel;
    workspaceUi.widgets.inspectReport->setObjectName("inspectorReport");
    workspaceUi.widgets.inspectReport->setTextFormat(Qt::PlainText);
    workspaceUi.widgets.inspectReport->setWordWrap(true);
    layout->addWidget(workspaceUi.widgets.inspectReport);
    auto remove{new QPushButton("Remove node")};
    remove->setEnabled(graph["nodes"].toArray().size() > 1);
    layout->addWidget(remove);
    QObject::connect(remove, &QPushButton::clicked, &workspaceUi.editor,
                     [=]
                     {
                         if (*live)
                             workspaceState.editing.erase(id);
                     });
    workspaceUi.widgets.inspector->setWidget(body);
    if (!requestedFocus.isEmpty())
    {
        QLineEdit* field{body->findChild<QLineEdit*>(requestedFocus)};
        if (field && field->isVisible())
            field->setFocus(Qt::OtherFocusReason);
    }
}

// The result and progress of the Use panel: the chosen output of the chosen tool in the shown run.
void WorkspaceInspection::refreshUseRun()
{
    if (!workspaceUi.widgets.usePanel)
        return;
    const Object snapshot{workspaceState.execution.report()};
    const auto tool{workspaceUi.widgets.useTool->currentData().toString()};
    const auto output{workspaceUi.widgets.useOutput->currentData().toString()};
    const auto report{snapshot.value("nodes").toObject().value(tool).toObject()};
    const auto values{snapshot.value("values").toObject().value(tool).toObject()};
    const auto phase{snapshot.value("phase").toString()};
    QString text;
    bool problem{false};
    if (values.contains(output))
        text = display(values.value(output));
    else if (report.contains("reason"))
    {
        text = report.value("reason").toString();
        problem = true;
    }
    else if (workspaceState.execution.isRunning())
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
    QLabel* result{workspaceUi.widgets.useResult};
    if (result->property("problem").toBool() != problem)
        result->setProperty("problem", problem);
    result->setText(text);
    const int total{snapshot.value("total").toInt()};
    const int completed{snapshot.value("completed").toInt()};
    const QString count{QString("%1/%2 %3").arg(completed).arg(total).arg(total == 1 ? "step" : "steps")};
    workspaceUi.widgets.useProgress->setText(
        workspaceState.execution.isCancelling() ? (total > 0 ? count + " · cancelling" : QString("Cancelling…"))
        : workspaceState.execution.isRunning()  ? (total > 0 ? count + " · running" : QString("Starting…"))
        : phase.isEmpty()                       ? QString("Not run yet")
                                                : count + " · " + phase);
}

void WorkspaceInspection::refreshSelectedRun()
{
    if (!workspaceUi.widgets.inspectReport)
        return;
    const Object snapshot{workspaceState.execution.report()};
    const QString id{workspaceState.projectState.workspace().value("selection").toString()};
    const auto report{snapshot.value("nodes").toObject().value(id).toObject()};
    const auto ports{snapshot.value("values").toObject().value(id).toObject()};
    const auto outputs{snapshot.value("outputs").toObject()};
    QString text{report.value("status").toString("Run to inspect this step.")};
    if (ports.size() > 1)
        for (const QString& port : ports.keys())
            text += "\n" + port + " · " + display(ports.value(port));
    else if (outputs.contains(id))
        text += " · " + display(outputs.value(id));
    if (report.contains("preview"))
        text += " · Preview " + display(report.value("preview"));
    if (report.contains("reason"))
        text += "\n" + report.value("reason").toString();
    workspaceUi.widgets.inspectReport->setText(text);
}

void WorkspaceInspection::refreshRun()
{
    const Object snapshot{workspaceState.execution.report()};
    const auto reports{snapshot.value("nodes").toObject()};
    const auto outputs{snapshot.value("outputs").toObject()};
    const auto scopes{snapshot.value("scopes").toObject()};
    // A step of a component instance is named after both, as the run's own messages name it.
    auto named{[&](const QString& step)
               {
                   const auto scope{scopes.value(step).toObject()};
                   return scope.isEmpty() ? step : scope["instance"].toString() + " / " + scope["node"].toString();
               }};
    workspaceUi.widgets.canvas->reports = reports;
    workspaceUi.widgets.canvas->update();
    refreshUseRun();
    const auto phase{snapshot.value("phase").toString()};
    const int total{snapshot.value("total").toInt()};
    QString active{"Pipeline running…"};
    if (total > 0)
    {
        const int completed{snapshot.value("completed").toInt()};
        active += QString(" %1/%2 %3").arg(completed).arg(total).arg(total == 1 ? "step" : "steps");
    }
    workspaceUi.widgets.status->setText(workspaceState.execution.isCancelling() ? "Cancelling…"
                                        : workspaceState.execution.isRunning()  ? active
                                        : phase.isEmpty()                       ? "Ready"
                                                                                : QString("Pipeline %1.").arg(phase));
    workspaceUi.widgets.status->setToolTip(workspaceUi.widgets.status->text());
    refreshSelectedRun();
    if (workspaceUi.widgets.defaultViewer)
    {
        auto ns{workspaceState.graph()["nodes"].toArray()};
        auto key{ns.last().toObject()["id"].toString()};
        QString text{outputs.contains(key) ? display(outputs[key]) : "Run the pipeline to view its output"};
        workspaceUi.widgets.defaultViewer->setText(text);
    }
    if (workspaceUi.widgets.defaultResults)
    {
        QStringList lines;
        for (const QString& stepId : outputs.keys())
            lines << named(stepId) + "   " + display(outputs[stepId]);
        workspaceUi.widgets.defaultResults->setText(lines.isEmpty() ? "Run the pipeline to inspect results."
                                                                    : lines.join("\n"));
    }
}
} // namespace smartflow
