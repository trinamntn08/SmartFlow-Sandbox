#pragma once
#include "graphView.h"
#include <optional>

namespace smartflow::detail
{
inline const QString componentStepTypeId{"smartflow.component"};

bool isSupportedInstance(const Object& node);
QString missingComponentIssue(const Object& node);
QString oldComponentGraphIssue(const Object& definition);
std::optional<GraphView> checkedComponentBody(const Object& definition, QString& issue);
Object componentInterfaceEntry(const QJsonValue& list, const QString& id);
Object componentParameters(const Object& definition, const Object& inner, const Object& overrides);
} // namespace smartflow::detail
