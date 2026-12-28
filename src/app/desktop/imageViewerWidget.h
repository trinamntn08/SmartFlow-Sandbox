#pragma once
#include "imagePreviewWidget.h"
#include "../../workspace/ui/workspaceViewerPanel.h"
#include <QPointer>
#include <QWidget>

QT_BEGIN_NAMESPACE
template <typename T> class QFutureWatcher;
class QLabel;
class QPushButton;
QT_END_NAMESPACE

namespace smartflow
{
class WorkflowWorkspaceWidget;
}

namespace demo
{
class ImageViewerWidget final : public QWidget, public smartflow::NodePortViewer
{
  public:
    explicit ImageViewerWidget(QWidget* parent = nullptr);
    void attach(smartflow::WorkflowWorkspaceWidget& workspaceWidget);
    void displayNodePort(const smartflow::ViewerDisplay& display) override;

  private:
    struct LoadedInput;
    struct DecodedImage;

    void connectControls();
    void connectWorkspaceWidget(smartflow::WorkflowWorkspaceWidget& host);
    void connectImageDecode(QFutureWatcher<DecodedImage>* watcher, quint64 token, const QJsonValue& image);
    void connectInputLoad(QFutureWatcher<LoadedInput>* watcher, const QString& path);
    void refreshGraph();
    void refreshInput();
    void applyInput();
    void openImage();
    void showStatus(const QString& text);
    void decode(const QJsonValue& image);
    void discardDecode();

    QPointer<smartflow::WorkflowWorkspaceWidget> workspaceWidget;
    smartflow::Object graph;
    smartflow::Object inputContext;
    QString fileName;
    QJsonValue shownImage{QJsonValue::Undefined};
    bool loading{false};
    bool usesDemoInput{false};
    // An image value is decoded on a worker thread. A result arrives on the UI thread and is shown
    // only when no newer image or status replaced it in the meantime.
    QJsonValue decodingImage{QJsonValue::Undefined};
    quint64 decodeGeneration{0};
    QLabel* viewedPort{nullptr};
    QLabel* value{nullptr};
    QLabel* inputName{nullptr};
    QLabel* details{nullptr};
    QWidget* imagePage{nullptr};
    QWidget* inputBar{nullptr};
    QPushButton* openButton{nullptr};
    QPushButton* sampleButton{nullptr};
    ImagePreviewWidget* preview{nullptr};
};
} // namespace demo
