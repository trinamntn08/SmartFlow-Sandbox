#pragma once
#include <smartflow/types.h>
#include <QtCore/QList>
#include <QtCore/QString>

namespace smartflow
{
class Registry;
struct Port;
} // namespace smartflow

// Shared by the Flow sources; not installed.
namespace smartflow::detail
{
bool identifier(const QJsonValue&);
[[noreturn]] void fail(const QString&);
// The id@version text of a step type or method reference, used as its registry key and in messages.
QString referenceKey(const Object& reference);

// Extract only the declared ports provided by a provisional value.
Object outputPorts(const QList<Port>& declared, const QJsonValue& value);
// Require every declared port in a settled value and check its type.
Object settledOutputPorts(const Registry& registry, const QList<Port>& declared, const QJsonValue& value);
} // namespace smartflow::detail
