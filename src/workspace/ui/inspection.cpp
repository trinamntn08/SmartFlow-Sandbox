#include "inspection.h"
#include "../../flow/graphTypes.h"
#include "../workspaceState.h"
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
/// @brief Commits parameter drafts and lets Inspector fields defer to workspace undo.
class ParameterTextField final : public QLineEdit
{
  public:
    ParameterTextField(const QString& text, const WorkflowWorkspaceWidget& owner, bool workspaceUndo)
        : QLineEdit(text), owner(owner), workspaceUndo(workspaceUndo)
    {
    }

    void finishDraft(const WorkflowWorkspaceWidget& workspaceWidget)
    {
        if (&owner != &workspaceWidget || !isModified())
            return;
        const std::function<void(bool)> finish{commitDraft};
        finish(false);
    }

    std::function<void(bool)> commitDraft;

  protected:
    bool event(QEvent* event) override
    {
        if (workspaceUndo && event->type() == QEvent::ShortcutOverride && !isModified())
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

  private:
    const WorkflowWorkspaceWidget& owner;
    const bool workspaceUndo;
};

static void connectCheckField(QCheckBox* check, WorkflowWorkspaceWidget* owner, const QString& name,
                              const std::shared_ptr<bool>& live,
                              const std::function<void(QString, QJsonValue, bool)>& commit)
{
    QObject::connect(check, &QCheckBox::toggled, owner,
                     [name, live, commit](bool checked)
                     {
                         if (*live)
                             commit(name, checked, false);
                     });
}

template <typename Commit> static void connectTextField(QLineEdit* field, const Commit& commit)
{
    QObject::connect(field, &QLineEdit::returnPressed, field, [commit] { commit(true); });
    QObject::connect(field, &QLineEdit::editingFinished, field, [commit] { commit(false); });
}

// The inspector and the Use panel edit parameters by the same rules: a checkbox for a boolean, and a
// line for a number within its range, a text or any other JSON value.
WorkspaceInspection::WorkspaceInspection(WorkspaceState& workspaceState, WorkflowWorkspaceWidget& workspaceWidget)
    : workspaceState(workspaceState), workspaceWidget(workspaceWidget)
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
            connectCheckField(check, &workspaceWidget, name, live, commit);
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
                      return fieldValue.isString() ? fieldValue.toString() : widget_helpers::jsonText(fieldValue);
                  }};
        auto field{new ParameterTextField(text(val), workspaceWidget, prefix == "param-")};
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
        field->commitDraft = commitText;
        connectTextField(field, commitText);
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

QWidget& WorkspaceInspection::build()
{
    inspector = new QScrollArea;
    inspector->setFrameShape(QFrame::NoFrame);
    inspector->setWidgetResizable(true);
    return *inspector;
}

void WorkspaceInspection::commitFocusedParameter()
{
    auto field{dynamic_cast<ParameterTextField*>(QApplication::focusWidget())};
    if (field)
        field->finishDraft(workspaceWidget);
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
    QWidget* body{inspector->widget()};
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
    const QPointer<WorkflowWorkspaceWidget> owner{&workspaceWidget};
    workspaceState.editing.travel(back);
    if (owner)
        focusAfterCommit.clear();
}

void WorkspaceInspection::refreshInspector()
{
    auto id{workspaceState.projectState.workspace()["selection"].toString()};
    Object graph{workspaceState.activeGraph()};
    Object node{findNode(graph, id)};
    if (inspectorGraph == graph && id == inspectorId)
        return;
    QString requestedFocus{std::exchange(focusAfterCommit, QString{})};
    if (inspectorId != id || inspectorGraph.value("id") != graph.value("id"))
        requestedFocus.clear();
    inspectorGraph = graph;
    inspectorId = id;
    reportLabel = nullptr;
    // Taking the body away ends the edit of a field in it. What was typed there belongs to the step
    // that was shown, so that body's callbacks are switched off first.
    if (inspectorLive)
        *inspectorLive = false;
    std::shared_ptr<bool> live{inspectorLive = std::make_shared<bool>(true)};
    QWidget* old{inspector->takeWidget()};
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
        inspector->setWidget(body);
        return;
    }
    // A registered step offers its algorithms. A component instance has one definition, and its
    // exposed controls are edited like parameters and saved in the instance's params.
    const Step* step{workspaceState.registry.step(node["stepType"].toObject())};
    const Object stepType{stepTypeOf(workspaceState.registry, node)};
    const Object algorithm{algorithmOf(workspaceState.registry, node)};
    auto heading{new QLabel};
    heading->setTextFormat(Qt::PlainText);
    heading->setObjectName("inspectorTitle");
    auto title{stepType["title"].toString()};
    if (title.isEmpty())
        title = isInstance(node) ? node["component"].toObject().value("title").toString("Component")
                                 : node["stepType"].toObject().value("id").toString();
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
        connectAlgorithmChoice(box, step, selectedIndex, node, live);
    }
    if (!algorithm.isEmpty())
        buildFields(layout, algorithm, node["params"].toObject(), "param-", live,
                    [=](QString name, QJsonValue fieldValue, bool keepFocus)
                    {
                        Object current{findNode(workspaceState.activeGraph(), id)};
                        if (current != node)
                            return;
                        auto settings{current["params"].toObject()};
                        settings[name] = fieldValue;
                        current["params"] = settings;
                        if (keepFocus)
                            focusAfterCommit = "param-" + name;
                        const QPointer<WorkflowWorkspaceWidget> owner{&workspaceWidget};
                        workspaceState.editing.updateNode(current);
                        if (owner)
                            focusAfterCommit.clear();
                    });
    if (!stepType.isEmpty())
    {
        const auto inputs{stepType["inputs"].toObject()};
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
                QStringList names{outputsOf(stepTypeOf(workspaceState.registry, candidate)).keys()};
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
            connectInputChoice(choice, to, live);
        }
    }
    reportLabel = new QLabel;
    reportLabel->setObjectName("inspectorReport");
    reportLabel->setTextFormat(Qt::PlainText);
    reportLabel->setWordWrap(true);
    layout->addWidget(reportLabel);
    auto remove{new QPushButton("Remove node")};
    remove->setEnabled(graph["nodes"].toArray().size() > 1);
    layout->addWidget(remove);
    connectNodeRemoval(remove, id, live);
    inspector->setWidget(body);
    if (!requestedFocus.isEmpty())
    {
        QLineEdit* field{body->findChild<QLineEdit*>(requestedFocus)};
        if (field && field->isVisible())
            field->setFocus(Qt::OtherFocusReason);
    }
}

void WorkspaceInspection::connectAlgorithmChoice(QComboBox* box, const Step* step, int selectedIndex,
                                                 const Object& node, const std::shared_ptr<bool>& live)
{
    QObject::connect(box, &QComboBox::activated, &workspaceWidget,
                     [this, box, step, selectedIndex, node, live](int index)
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

void WorkspaceInspection::connectInputChoice(QComboBox* choice, const Object& to, const std::shared_ptr<bool>& live)
{
    QObject::connect(choice, &QComboBox::activated, &workspaceWidget,
                     [this, choice, to, live](int index)
                     {
                         if (*live)
                             workspaceState.editing.connectPorts(choice->itemData(index).toJsonObject(), to, {});
                     });
}

void WorkspaceInspection::connectNodeRemoval(QPushButton* remove, const QString& id, const std::shared_ptr<bool>& live)
{
    QObject::connect(remove, &QPushButton::clicked, &workspaceWidget,
                     [this, id, live]
                     {
                         if (*live)
                             workspaceState.editing.erase(id);
                     });
}

void WorkspaceInspection::refreshSelectedRun()
{
    if (!reportLabel)
        return;
    const Object snapshot{workspaceState.execution.report()};
    const QString id{workspaceState.projectState.workspace().value("selection").toString()};
    const auto report{snapshot.value("nodes").toObject().value(id).toObject()};
    const auto ports{snapshot.value("values").toObject().value(id).toObject()};
    const auto outputs{snapshot.value("outputs").toObject()};
    QString text{report.value("status").toString("Run to inspect this step.")};
    if (ports.size() > 1)
        for (const QString& port : ports.keys())
            text += "\n" + port + " · " + widget_helpers::displayValue(ports.value(port));
    else if (outputs.contains(id))
        text += " · " + widget_helpers::displayValue(outputs.value(id));
    if (report.contains("preview"))
        text += " · Preview " + widget_helpers::displayValue(report.value("preview"));
    if (report.contains("reason"))
        text += "\n" + report.value("reason").toString();
    reportLabel->setText(text);
}

} // namespace smartflow
