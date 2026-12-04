#pragma once
#include "flow.h"

namespace smartflow
{
// Owns a normalized version-1 workspace. Input may be a graph or workspace; rejected replacements
// leave the current value intact. Accessors return copies.
class Document
{
  public:
    explicit Document(Object input, bool imported = true);

    Object workspace() const;
    Object graph() const;
    QStringList issues(const Registry& registry) const;
    void replace(Object input, bool imported = true);

  private:
    Object workspaceData;
};
} // namespace smartflow
