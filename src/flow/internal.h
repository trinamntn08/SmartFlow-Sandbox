#pragma once
#include <smartflow/types.h>
#include <QtCore/QString>

namespace smartflow
{
class Registry;
}

// Shared by the Flow sources; not installed.
namespace smartflow::detail
{
struct StepTypePorts;

bool identifier(const QJsonValue&);
[[noreturn]] void fail(const QString&);
// The id@version text of a step type or algorithm reference, used as its registry key and in messages.
QString referenceKey(const Object& reference);

// Extract only the declared ports provided by a provisional value.
Object outputPorts(const StepTypePorts& stepType, const QJsonValue& value);
// Require every declared port in a settled value and check its schema.
Object settledOutputPorts(const Registry& registry, const StepTypePorts& stepType, const QJsonValue& value);
} // namespace smartflow::detail
