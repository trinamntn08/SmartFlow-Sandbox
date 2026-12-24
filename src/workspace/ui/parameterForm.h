#pragma once
#include <smartflow/types.h>
#include <QJsonValue>
#include <QList>
#include <QString>
#include <functional>
#include <memory>

QT_BEGIN_NAMESPACE
class QVBoxLayout;
class QWidget;
QT_END_NAMESPACE

namespace smartflow
{
struct ParsedParameter
{
    QJsonValue value;
    QString issue; // why the text was refused, or empty
};

// Reads the text of a field as its declaration asks: a number within its range, a text or any other JSON value.
ParsedParameter parseParameter(const Object& declaration, const QString& text);

/// @brief Edits the parameters of one step or component and reports accepted values: a checkbox for a
/// boolean, and a line for anything else.
class ParameterForm final
{
  public:
    // Whether Undo and Redo reach the workspace once the field has no edits of its own left.
    enum class Undo
    {
        FieldOnly,
        ThenWorkspace
    };
    // keepFocus: the value was entered with the keyboard still in its field.
    using Commit = std::function<void(QString name, QJsonValue value, bool keepFocus)>;

    ParameterForm(QVBoxLayout& layout, const Object& algorithm, const Object& params, const QString& objectPrefix,
                  Undo undo, Commit commit, const QWidget* owner = nullptr);
    ~ParameterForm(); // silences the fields, which can outlive the form
    Q_DISABLE_COPY_MOVE(ParameterForm)

    static void commitFocusedDraft(const QWidget& owner);
    void show(const Object& params); // leaves a field alone while the person is typing in it
    void silence();                  // no more commits
    QList<QWidget*> editors() const; // in the order they are shown

  private:
    struct Field
    {
        QString name;
        QWidget* editor;
        std::function<void(const QJsonValue&)> show;
    };

    Field checkField(QVBoxLayout& layout, const QString& name, const Object& declaration, const QJsonValue& value);
    Field textField(QVBoxLayout& layout, const QString& name, const Object& declaration, const QJsonValue& value,
                    Undo undo);

    Commit commit;
    const QWidget* owner;
    // The callbacks hold this flag instead of the form. Qt can report a lost focus after the form is gone.
    std::shared_ptr<bool> live{std::make_shared<bool>(true)};
    QList<Field> fields;
};
} // namespace smartflow
