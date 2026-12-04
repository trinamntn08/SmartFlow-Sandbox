#pragma once
#include <smartflow/types.h>

// Shared by the Flow sources; not installed.
namespace smartflow::detail
{
bool identifier(const QJsonValue&);
[[noreturn]] void fail(const QString&);
// A component body node's parameters with the instance's control values applied.
Object controlled(const Object& component, const Object& inner, const Object& values);
} // namespace smartflow::detail
