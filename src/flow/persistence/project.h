#pragma once
#include "workspaceData.h"
#include <smartflow/component.h>

namespace smartflow
{
inline constexpr int projectFileVersion{2};
inline constexpr int projectGraphLimit{64};

// Owns a project or a graph/workspace wrapped as a project. Mutations leave the current value
// intact on failure. Accessors return copies with resolved component definitions.
class Project
{
  public:
    explicit Project(Object input, bool imported = true);

    Object data() const;
    QStringList graphIds() const;
    QString activeGraph() const;
    WorkspaceData workspaceData(QString graphId = {}) const;
    void replace(Object input, bool imported = true);
    void setActiveGraph(QString graphId);
    void setWorkspaceData(const WorkspaceData& savedWorkspace);
    void addComponent(const Component& component);
    void removeComponent(QString id, int version);
    void removeComponentVersion(QString id, qint64 version);
    void addGraph(const Object& graph);
    void removeGraph(QString graphId);

  private:
    Object projectData;
};

// A project has projectVersion 2, an id, graphs [version-2 graph], optional components [] and a
// workspace {active, graphs {graphId:{positions,selection,viewport,…}}, panels, column, row}.
// Version-1 projects are read as well. Unknown keys are retained.
QString projectIssue(const Object& project);
Object readProject(Object input, bool imported = true); // project, workspace or graph; throws like readWorkspace
// The file form stores component definitions once, in the project library.
Object projectForFile(const Object& project);
QStringList graphIds(const Object& project);
QString activeGraph(const Object& project);
Object withActiveGraph(Object project, QString graphId);         // throws for an unknown graph
Object workspaceOf(const Object& project, QString graphId = {}); // throws for an unknown graph
// Stores a workspace view in the active graph's slot. Throws when its graph ID belongs to another graph.
Object withWorkspace(Object project, const Object& workspace);

Object withComponent(Object project, const Object& component); // throws when it differs from a stored one
QStringList graphsUsingComponent(const Object& project, QString id, qint64 version);
// Removing a definition still used in a graph throws.
Object withoutComponent(Object project, QString id, int version);
Object withoutComponentVersion(Object project, QString id, qint64 version);
Object withGraph(Object project, const Object& graph); // appended and made active; throws on a used ID
Object withoutGraph(Object project, QString graphId);  // throws for the last graph
// One more value of a graph's saved view, next to positions, selection and viewport. Undefined removes it.
QJsonValue viewValue(const Object& project, QString key, QString graphId = {});
Object withViewValue(Object project, QString key, QJsonValue value, QString graphId = {});
} // namespace smartflow
