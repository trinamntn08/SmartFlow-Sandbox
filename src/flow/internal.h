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
struct ContractPorts;

bool identifier(const QJsonValue&);
[[noreturn]] void fail(const QString&);
// The id@version text of a contract or algorithm reference, used as its registry key and in messages.
QString referenceKey(const Object& reference);

// Extract only the declared ports provided by a provisional value.
Object outputPorts(const ContractPorts& contract, const QJsonValue& value);
// Require every declared port in a settled value and check its schema.
Object settledOutputPorts(const Registry& registry, const ContractPorts& contract, const QJsonValue& value);
} // namespace smartflow::detail
