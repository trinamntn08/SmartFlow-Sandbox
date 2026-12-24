#include "parameterForm.h"
#include "displayText.h"
#include "widgetHelpers.h"
#include <QApplication>
#include <QCheckBox>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <cmath>
#include <utility>

namespace smartflow
{
/// @brief Commits parameter drafts and optionally defers to workspace undo.
class ParameterTextField final : public QLineEdit
{
  public:
    ParameterTextField(const QString& text, const QWidget* owner, bool workspaceUndo)
        : QLineEdit(text), owner(owner), workspaceUndo(workspaceUndo)
    {
    }

    void finishDraft(const QWidget& widget)
    {
        if (owner == &widget && isModified())
        {
            const std::function<void(bool)> finish{commitDraft};
            finish(false);
        }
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
    const QWidget* owner;
    const bool workspaceUndo;
};

ParsedParameter parseParameter(const Object& declaration, const QString& text)
{
    const QJsonValue fallback{declaration.value("default")};
    if (fallback.isString())
        return {text, {}};
    if (fallback.isDouble())
    {
        bool ok{false};
        const double value{text.toDouble(&ok)};
        if (!ok || !std::isfinite(value))
            return {{}, "Enter a number."};
        if ((declaration.contains("min") && value < declaration["min"].toDouble()) ||
            (declaration.contains("max") && value > declaration["max"].toDouble()))
            return {{}, "Value is outside the allowed range."};
        return {value, {}};
    }
    const Array parsed(QJsonDocument::fromJson(("[" + text + "]").toUtf8()).array());
    if (parsed.size() != 1)
        return {{}, "Enter a JSON value."};
    return {parsed.first(), {}};
}

static QString fieldText(const QJsonValue& value)
{
    return value.isString() ? value.toString() : jsonText(value);
}

ParameterForm::ParameterForm(QVBoxLayout& layout, const Object& algorithm, const Object& params,
                             const QString& objectPrefix, Undo undo, Commit commit, const QWidget* owner)
    : commit(std::move(commit)), owner(owner)
{
    const auto parameters{algorithm["parameters"].toObject()};
    // Two controls of a component can carry the same label, one from each step. They are told
    // apart by their own names.
    QMap<QString, int> labelled;
    for (const QString& name : parameters.keys())
        ++labelled[parameters[name].toObject().value("label").toString(name)];
    for (const QString& name : parameters.keys())
    {
        const auto declaration{parameters[name].toObject()};
        const QJsonValue value{params.contains(name) ? params.value(name) : declaration.value("default")};
        auto label{declaration["label"].toString(name)};
        if (labelled[label] > 1)
            label += " (" + name + ")";
        layout.addWidget(widget_helpers::plainLabel(label));
        fields << (declaration.value("default").isBool() ? checkField(layout, name, declaration, value)
                                                         : textField(layout, name, declaration, value, undo));
        fields.last().editor->setAccessibleName(label);
        fields.last().editor->setObjectName(objectPrefix + name);
    }
}

ParameterForm::~ParameterForm()
{
    silence();
}

ParameterForm::Field ParameterForm::checkField(QVBoxLayout& layout, const QString& name, const Object& declaration,
                                               const QJsonValue& value)
{
    auto check{new QCheckBox};
    check->setChecked(value.toBool());
    layout.addWidget(check);
    QObject::connect(check, &QCheckBox::toggled, check,
                     [live = live, commit = commit, name](bool checked)
                     {
                         if (*live)
                             commit(name, checked, false);
                     });
    return {name, check,
            [check, fallback = declaration.value("default")](const QJsonValue& saved)
            {
                QSignalBlocker quiet{check};
                check->setChecked((saved.isUndefined() ? fallback : saved).toBool());
            }};
}

ParameterForm::Field ParameterForm::textField(QVBoxLayout& layout, const QString& name, const Object& declaration,
                                              const QJsonValue& value, Undo undo)
{
    auto field{new ParameterTextField(fieldText(value), owner, undo == Undo::ThenWorkspace)};
    layout.addWidget(field);
    auto error{new QLabel};
    widget_helpers::emphasize(*error);
    error->hide();
    layout.addWidget(error);
    const auto commitText{[live = live, commit = commit, name, declaration, field, error](bool keepFocus)
                          {
                              if (!*live || !field->isModified())
                                  return;
                              const ParsedParameter parsed{parseParameter(declaration, field->text())};
                              error->setText(parsed.issue);
                              error->setVisible(!parsed.issue.isEmpty());
                              if (!parsed.issue.isEmpty())
                                  return;
                              field->setModified(false);
                              commit(name, parsed.value, keepFocus && field->hasFocus());
                          }};
    field->commitDraft = commitText;
    QObject::connect(field, &QLineEdit::returnPressed, field, [commitText] { commitText(true); });
    QObject::connect(field, &QLineEdit::editingFinished, field, [commitText] { commitText(false); });
    // What the person is typing stays; anything else follows the saved value.
    return {name, field,
            [field, error, fallback = declaration.value("default")](const QJsonValue& saved)
            {
                const QString text{fieldText(saved.isUndefined() ? fallback : saved)};
                if (field->isModified() || field->text() == text)
                    return;
                field->setText(text);
                error->hide();
            }};
}

void ParameterForm::commitFocusedDraft(const QWidget& owner)
{
    auto field{dynamic_cast<ParameterTextField*>(QApplication::focusWidget())};
    if (field)
        field->finishDraft(owner);
}

void ParameterForm::show(const Object& params)
{
    for (const Field& field : std::as_const(fields))
        field.show(params.value(field.name));
}

void ParameterForm::silence()
{
    *live = false;
}

QList<QWidget*> ParameterForm::editors() const
{
    QList<QWidget*> widgets;
    for (const Field& field : fields)
        widgets << field.editor;
    return widgets;
}
} // namespace smartflow
