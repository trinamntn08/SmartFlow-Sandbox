#pragma once
#include <smartflow/types.h>
#include <QtCore/QString>

// Shared by the Flow sources; not installed.
namespace smartflow::detail
{
bool identifier(const QJsonValue&);
[[noreturn]] void fail(const QString&);
// A component body node's parameters with the instance's control values applied.
Object controlled(const Object& component, const Object& inner, const Object& values);
// The node and port of a connection endpoint or a component interface entry.
QString nodeId(const Object& endpoint);
QString port(const Object& endpoint);
// The id@version text of a contract or algorithm reference, used as its registry key and in messages.
QString referenceKey(const Object& reference);

// Whether a step's value is its return value, which provides every declared port, or a preview, which
// may provide only some of them.
enum class OutputValue
{
    Settled,
    Provisional
};

// A step's value as {port:value}: the value itself for a contract's single output, an object keyed by
// port for its outputs. A settled value throws when a declared port is missing; a provisional value
// holds the declared ports it provides.
Object outputPorts(const Object& contract, const QJsonValue& value, OutputValue kind);
} // namespace smartflow::detail
