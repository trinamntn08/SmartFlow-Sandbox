#pragma once
#include "imagePreviewWidget.h"
#include <smartflow/stepRegistry.h>
#include <QPointer>
#include <QWidget>

class QComboBox;
class QLabel;
class QPushButton;

namespace smartflow
{
class WorkflowWorkspaceWidget;
}

namespace demo
{
class ImageViewerWidget final : public QWidget
{
  public:
    explicit ImageViewerWidget(smartflow::Registry registry, QWidget* parent = nullptr);
    void attach(smartflow::WorkflowWorkspaceWidget& editor);

  private:
    struct Output
    {
        QString node;
        QString port;
        QString label;
    };

    struct OutputChoices
    {
        QList<Output> entries;
        QString finalNode;
        int selected{-1};
        bool usesDemoInput{false};
    };

    static OutputChoices viewerOutputs(const smartflow::Registry&, const smartflow::Array& nodes,
                                       const Output& previous);
    void refreshGraph();
    void refreshRun();
    void refreshInput();
    void applyInput();
    void openImage();
    void showStatus(const QString& text);
    void decode(const QJsonValue& image);
    void discardDecode();

    smartflow::Registry registry;
    QPointer<smartflow::WorkflowWorkspaceWidget> editor;
    smartflow::Object graph;
    smartflow::Object inputContext;
    QList<Output> outputs;
    QString fileName;
    QString finalNode;
    QJsonValue shownImage{QJsonValue::Undefined};
    bool loading{false};
    bool usesDemoInput{false};
    // An image value is decoded on a worker thread. A result arrives on the UI thread and is shown
    // only when no newer image or status replaced it in the meantime.
    QJsonValue decodingImage{QJsonValue::Undefined};
    quint64 decodeGeneration{0};
    QLabel* value{nullptr};
    QLabel* inputName{nullptr};
    QLabel* details{nullptr};
    QWidget* imagePage{nullptr};
    QWidget* inputBar{nullptr};
    QComboBox* steps{nullptr};
    QPushButton* openButton{nullptr};
    QPushButton* sampleButton{nullptr};
    ImagePreviewWidget* preview{nullptr};
};
} // namespace demo
