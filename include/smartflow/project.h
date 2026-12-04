#pragma once
#include "component.h"
#include "document.h"

namespace smartflow
{
// Owns a project or a graph/workspace wrapped as a project. Mutations use the version-1 checks and
// leave the current value intact on failure. Accessors return copies.
class Project
{
  public:
    explicit Project(Object input, bool imported = true);

    Object data() const;
    QStringList graphIds() const;
    QString activeGraph() const;
    Document document(QString graphId = {}) const;
    void replace(Object input, bool imported = true);
    void setActiveGraph(QString graphId);
    void setDocument(const Document& document);
    void addComponent(const Component& component);
    void removeComponent(QString id, int version);
    void addGraph(const Object& graph);
    void removeGraph(QString graphId);

  private:
    Object projectData;
};
} // namespace smartflow
