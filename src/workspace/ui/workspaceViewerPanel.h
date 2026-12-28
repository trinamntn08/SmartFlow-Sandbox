#pragma once
#include <smartflow/stepRegistry.h>
#include <smartflow/types.h>
#include <QPointer>
#include <optional>

QT_BEGIN_NAMESPACE
class QLabel;
class QWidget;
QT_END_NAMESPACE

namespace smartflow
{
struct ViewerPort
{
    QString name;
    bool output{true};
};

struct ViewerDisplay
{
    QString label;
    QString status;
    QJsonValue value{QJsonValue::Undefined};
    bool image{false};
};

/// @brief Lets the desktop Viewer render the selected node port using its own controls.
class NodePortViewer
{
  public:
    virtual ~NodePortViewer() = default;
    virtual void displayNodePort(const ViewerDisplay&) = 0;
};

/// @brief Resolves the selected node port for the default or desktop Viewer.
class WorkspaceViewerPanel final
{
  public:
    explicit WorkspaceViewerPanel(const Registry& registry);

    QWidget& viewerOrDefault(QWidget* viewer);
    bool supportsPorts() const;
    bool isViewingPort(const QString& nodeId, const ViewerPort& port) const;
    void refresh(const Object& graph, const QString& nodeId, const Object& report);
    void choosePort(const ViewerPort& port);
    void resetSelection();

  private:
    void display(const ViewerDisplay& view);

    const Registry& registry;
    QPointer<QWidget> customViewer;
    QLabel* portLabel{nullptr};
    QLabel* defaultViewer{nullptr};
    Object displayGraph;
    Object displayNode;
    std::optional<Step> step;
    QString selectedNode;
    ViewerPort selectedPort;
};
} // namespace smartflow
