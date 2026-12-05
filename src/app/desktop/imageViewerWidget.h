#pragma once
#include "imagePreviewWidget.h"
#include <smartflow/registry.h>
#include <QPointer>
#include <QWidget>

class QComboBox;
class QLabel;
class QPushButton;

namespace smartflow
{
class WorkspaceWidget;
}

namespace demo
{
class ImageViewerWidget final : public QWidget
{
  public:
    explicit ImageViewerWidget(smartflow::Registry registry, QWidget* parent = nullptr);
    void attach(smartflow::WorkspaceWidget& editor);

  private:
    struct Output
    {
        QString node;
        QString port;
        QString label;
    };

    void refreshGraph();
    void refreshRun();
    void refreshInput();
    void applyInput();
    void openImage();
    void showStatus(const QString& text);

    smartflow::Registry registry;
    QPointer<smartflow::WorkspaceWidget> editor;
    smartflow::Object graph;
    smartflow::Object inputContext;
    QList<Output> outputs;
    QString fileName;
    QString finalNode;
    QJsonValue shownImage{QJsonValue::Undefined};
    bool loading{false};
    bool usesDemoInput{false};
    QLabel* value;
    QLabel* inputName;
    QLabel* details;
    QWidget* imagePage;
    QWidget* inputBar;
    QComboBox* steps;
    QPushButton* openButton;
    QPushButton* sampleButton;
    ImagePreviewWidget* preview;
};
} // namespace demo
