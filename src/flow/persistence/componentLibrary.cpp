#include "componentLibrary.h"
#include "../component.h"
#include "../componentStorageInternal.h"
#include "../internal.h"
#include <utility>

namespace smartflow::detail
{
static Object joinedComponents(Object project, QStringList* notices, const Object* added)
{
    auto graphs = project["graphs"].toArray();
    auto definitions = project.value("components").toArray();
    collectGraphComponents(graphs, definitions, notices, added);
    if (!definitions.isEmpty() || project.contains("components"))
        project["components"] = definitions;
    project["graphs"] = graphs;
    return project;
}

Object joinProjectComponents(Object project, QStringList* notices)
{
    return joinedComponents(std::move(project), notices, nullptr);
}

Object addProjectComponent(Object project, const Object& definition)
{
    const QString issue{componentIssue(definition)};
    if (!issue.isEmpty())
        fail(issue);
    return joinedComponents(std::move(project), nullptr, &definition);
}

} // namespace smartflow::detail
