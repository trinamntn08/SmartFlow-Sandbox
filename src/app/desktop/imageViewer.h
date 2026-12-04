#pragma once
#include "imagePreview.h"
#include <smartflow/flow.h>
#include <QPointer>
#include <QWidget>

class QComboBox;
class QLabel;
class QPushButton;

namespace smartflow
{
class Editor;
}

namespace demo
{
class ImageViewer final : public QWidget
{
  public:
    explicit ImageViewer(smartflow::Registry registry, QWidget* parent = nullptr);
    void attach(smartflow::Editor& editor);

  private:
    struct Output
    {
        QString node, port, label;
    };

    void refreshGraph();
    void refreshRun();
    void refreshInput();
    void applyInput();
    void openImage();
    void showStatus(const QString& text);

    smartflow::Registry registry;
    QPointer<smartflow::Editor> editor;
    smartflow::Object graph, inputContext;
    QList<Output> outputs;
    QString fileName, finalNode;
    QJsonValue shownImage = QJsonValue::Undefined;
    bool loading = false, usesDemoInput = false;
    QLabel *value, *inputName, *details;
    QWidget *imagePage, *inputBar;
    QComboBox* steps;
    QPushButton *openButton, *sampleButton;
    ImagePreview* preview;
};
} // namespace demo
