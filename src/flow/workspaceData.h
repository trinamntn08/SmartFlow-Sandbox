#pragma once
#include <smartflow/types.h>
#include <QtCore/QString>
#include <QtCore/QStringList>

namespace smartflow
{
class Registry;

// Owns a normalized version-1 workspace. Input may be a graph or workspace; rejected replacements
// leave the current value intact. Accessors return copies.
class WorkspaceData
{
  public:
    explicit WorkspaceData(Object input, bool imported = true);

    Object workspace() const;
    Object graph() const;
    QStringList issues(const Registry& registry) const;
    void replace(Object input, bool imported = true);

  private:
    Object workspaceData;
};

Object workspaceFor(Object graph);
Object readWorkspace(Object input, bool imported = true); // throws std::runtime_error on invalid structure

// JSON file I/O uses the same JSON representation as the in-memory helpers.
Object readFile(const QString& path);
void writeFile(const QString& path, const Object& data);
} // namespace smartflow
