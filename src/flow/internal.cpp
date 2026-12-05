#include "internal.h"
#include <QRegularExpression>
#include <stdexcept>

namespace smartflow
{
void detail::fail(const QString& message)
{
    throw std::runtime_error(message.toStdString());
}

bool detail::identifier(const QJsonValue& value)
{
    static QRegularExpression pattern{"^[a-zA-Z0-9][a-zA-Z0-9_.-]{0,79}$"};
    return value.isString() && pattern.match(value.toString()).hasMatch();
}
} // namespace smartflow
