#pragma once
#include "graphView.h"
#include <optional>

namespace smartflow::detail
{
// Both are known at compile time, so a host can also use components while its own static objects are created.
inline constexpr QLatin1StringView componentStepTypeId{"smartflow.component"};

/// @brief One list of a component's interface and the field that names what its entries expose.
struct InterfaceSection
{
    QLatin1StringView name;
    QLatin1StringView member;
};

inline constexpr InterfaceSection interfaceSections[]{
    {QLatin1StringView{"inputs"}, QLatin1StringView{"port"}},
    {QLatin1StringView{"outputs"}, QLatin1StringView{"port"}},
    {QLatin1StringView{"controls"}, QLatin1StringView{"param"}},
};

// The text node/member of what an interface entry or an endpoint points at.
QString target(const Object& entry, const QString& member);
QString target(const PortEndpoint& endpoint);

bool isSupportedInstance(const Object& node);
QString missingComponentIssue(const Object& node);
QString oldComponentGraphIssue(const Object& definition);
std::optional<GraphView> checkedComponentBody(const Object& definition, QString& issue);
Object componentInterfaceEntry(const QJsonValue& list, const QString& id);
Object componentParameters(const Object& definition, const Object& inner, const Object& overrides);
} // namespace smartflow::detail
