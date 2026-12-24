#include "imageViewerWidget.h"
#include "imageDemo.h"
#include <smartflow/component.h>
#include <smartflow/workflowWorkspaceWidget.h>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTextDocument>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <exception>

namespace demo
{
using namespace smartflow;

namespace
{
const QString runHint{"Run the pipeline to view its output"};

bool usesImageSource(const QJsonValue& nodeValue)
{
    auto isSource{[](const QJsonValue& value)
                  {
                      const auto stepType{value.toObject().value("stepType").toObject()};
                      return stepType.value("id") == "image.source" && stepType.value("version") == 1;
                  }};
    if (isSource(nodeValue))
        return true;
    const auto node{nodeValue.toObject()};
    const auto body{node.value("component").toObject().value("graph").toObject().value("nodes").toArray()};
    return isInstance(node) && std::any_of(body.begin(), body.end(), isSource);
}

QString valueText(const QJsonValue& value)
{
    const QByteArray json{QJsonDocument(Array{value}).toJson(QJsonDocument::Compact)};
    return QString::fromUtf8(json.mid(1, json.size() - 2));
}
} // namespace

struct ImageViewerWidget::LoadedInput
{
    Object value;
    QString error;
};

struct ImageViewerWidget::DecodedImage
{
    QImage image;
    QString error;
};

ImageViewerWidget::ImageViewerWidget(QWidget* parent) : QWidget(parent)
{
    auto layout{new QVBoxLayout(this)};
    layout->setContentsMargins(10, 8, 10, 8);
    layout->setSpacing(6);
    inputBar = new QWidget(this);
    auto input{new QHBoxLayout(inputBar)};
    input->setContentsMargins(0, 0, 0, 0);
    openButton = new QPushButton("Open image…", inputBar);
    openButton->setObjectName("openImage");
    sampleButton = new QPushButton("Use sample", inputBar);
    sampleButton->setObjectName("useImageSample");
    inputName = new QLabel(inputBar);
    inputName->setTextFormat(Qt::PlainText);
    inputName->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    input->addWidget(openButton);
    input->addWidget(sampleButton);
    input->addWidget(inputName, 1);
    layout->addWidget(inputBar);

    viewedPort = new QLabel(this);
    viewedPort->setObjectName("viewedPort");
    viewedPort->setTextFormat(Qt::PlainText);
    viewedPort->setWordWrap(true);
    layout->addWidget(viewedPort);

    value = new QLabel(runHint, this);
    value->setObjectName("resultValue");
    value->setAlignment(Qt::AlignCenter);
    value->setTextFormat(Qt::PlainText);
    value->setWordWrap(true);
    QFont resultFont{value->font()};
    resultFont.setWeight(QFont::DemiBold);
    value->setFont(resultFont);
    layout->addWidget(value, 1);

    imagePage = new QWidget(this);
    imagePage->setObjectName("imageViewer");
    auto page{new QVBoxLayout(imagePage)};
    page->setContentsMargins(0, 0, 0, 0);
    page->setSpacing(6);
    preview = new ImagePreviewWidget(imagePage);
    preview->setObjectName("imagePreview");
    preview->setAccessibleName("Image preview");
    preview->setAlignment(Qt::AlignCenter);
    preview->setTextFormat(Qt::PlainText);
    preview->setWordWrap(true);
    preview->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    page->addWidget(preview, 1);
    details = new QLabel(imagePage);
    details->setObjectName("imageDetails");
    details->setTextFormat(Qt::PlainText);
    details->setAlignment(Qt::AlignCenter);
    page->addWidget(details);
    layout->addWidget(imagePage, 1);
    connectControls();
    inputBar->hide();
    viewedPort->hide();
    imagePage->hide();
    refreshInput();
}

void ImageViewerWidget::connectControls()
{
    connect(openButton, &QPushButton::clicked, this, &ImageViewerWidget::openImage);
    connect(sampleButton, &QPushButton::clicked, this,
            [this]
            {
                inputContext = {};
                fileName.clear();
                applyInput();
            });
}

void ImageViewerWidget::attach(WorkflowWorkspaceWidget& host)
{
    workspaceWidget = &host;
    connectWorkspaceWidget(host);
    refreshGraph();
}

void ImageViewerWidget::connectWorkspaceWidget(WorkflowWorkspaceWidget& host)
{
    connect(&host, &WorkflowWorkspaceWidget::workspaceChanged, this, &ImageViewerWidget::refreshGraph);
    connect(&host, &WorkflowWorkspaceWidget::projectChanged, this, &ImageViewerWidget::refreshGraph);
}

void ImageViewerWidget::refreshGraph()
{
    const Object next{workspaceWidget->activeGraph()};
    if (next == graph)
        return;

    graph = next;
    const auto nodes{graph.value("nodes").toArray()};
    usesDemoInput = std::any_of(nodes.cbegin(), nodes.cend(), usesImageSource);
    inputBar->setVisible(usesDemoInput);
    applyInput();
}

void ImageViewerWidget::displayNodePort(const ViewerDisplay& display)
{
    const bool wasImage{!imagePage->isHidden()};
    viewedPort->setText(display.label);
    viewedPort->setVisible(!display.label.isEmpty());
    imagePage->setVisible(display.image);
    value->setVisible(!display.image);
    if (!display.image)
    {
        if (wasImage)
            showStatus({});
        value->setText(display.value.isUndefined() ? display.status : valueText(display.value));
        return;
    }

    if (display.value.isUndefined())
    {
        showStatus(display.status);
        return;
    }
    if (display.value != shownImage && display.value != decodingImage)
        decode(display.value);
}

// Decodes a PNG value of up to 1024 x 1024 pixels off the UI thread. A progress snapshot can carry a
// new image several times a second; only the result for the latest request is shown.
void ImageViewerWidget::decode(const QJsonValue& image)
{
    showStatus("Decoding image…");
    decodingImage = image;
    const quint64 token{decodeGeneration};
    QFutureWatcher<DecodedImage>* watcher{new QFutureWatcher<DecodedImage>(this)};
    connectImageDecode(watcher, token, image);
    watcher->setFuture(QtConcurrent::run(
        [image]
        {
            try
            {
                return DecodedImage{imageFromValue(image), {}};
            }
            catch (const std::exception& e)
            {
                return DecodedImage{{}, QString::fromUtf8(e.what())};
            }
        }));
}

void ImageViewerWidget::connectImageDecode(QFutureWatcher<DecodedImage>* watcher, quint64 token,
                                           const QJsonValue& image)
{
    connect(watcher, &QFutureWatcher<DecodedImage>::finished, this,
            [this, watcher, token, image]
            {
                const DecodedImage decoded{watcher->result()};
                watcher->deleteLater();
                if (token != decodeGeneration)
                    return;
                decodingImage = QJsonValue::Undefined;
                if (decoded.error.isEmpty())
                {
                    preview->setImage(decoded.image);
                    preview->clear();
                    const QSize size{decoded.image.size()};
                    const QString summary{QString("%1 × %2 pixels").arg(size.width()).arg(size.height())};
                    preview->setAccessibleDescription(summary);
                    details->setText(summary);
                    details->show();
                }
                else
                    showStatus(decoded.error);
                shownImage = image; // a value that failed to decode is not tried again
            });
}

void ImageViewerWidget::discardDecode()
{
    ++decodeGeneration;
    decodingImage = QJsonValue::Undefined;
}

void ImageViewerWidget::showStatus(const QString& text)
{
    discardDecode();
    shownImage = QJsonValue::Undefined;
    preview->setImage({});
    preview->setText(text);
    preview->setAccessibleDescription(text);
    details->hide();
}

void ImageViewerWidget::refreshInput()
{
    openButton->setEnabled(!loading);
    sampleButton->setEnabled(!loading && !inputContext.isEmpty());
    inputName->setText(loading ? QString("Loading image…") : fileName.isEmpty() ? "Sample image" : fileName);
    inputName->setToolTip(fileName.isEmpty() ? QString() : Qt::convertFromPlainText(fileName, Qt::WhiteSpaceNormal));
}

void ImageViewerWidget::applyInput()
{
    const QPointer<ImageViewerWidget> alive{this};
    if (workspaceWidget)
        workspaceWidget->setInputContext(usesDemoInput ? inputContext : Object{});
    if (!alive)
        return;
    refreshInput();
}

void ImageViewerWidget::openImage()
{
    const QString path{
        QFileDialog::getOpenFileName(this, "Open image", {}, "Images (*.png *.jpg *.jpeg *.bmp);;All files (*)")};
    if (path.isEmpty())
        return;
    loading = true;
    refreshInput();
    // Decode the image off the UI thread, then apply its context on the UI thread.
    auto watcher{new QFutureWatcher<LoadedInput>(this)};
    connectInputLoad(watcher, path);
    watcher->setFuture(QtConcurrent::run(
        [path]
        {
            try
            {
                return LoadedInput{imageValue(loadImage(path)), {}};
            }
            catch (const std::exception& e)
            {
                return LoadedInput{{}, QString::fromUtf8(e.what())};
            }
        }));
}

void ImageViewerWidget::connectInputLoad(QFutureWatcher<LoadedInput>* watcher, const QString& path)
{
    connect(watcher, &QFutureWatcher<LoadedInput>::finished, this,
            [this, watcher, path]
            {
                const LoadedInput input{watcher->result()};
                watcher->deleteLater();
                loading = false;
                if (!input.error.isEmpty())
                {
                    refreshInput();
                    QMessageBox error{QMessageBox::Warning, "Open image", {}, QMessageBox::Ok, this};
                    error.setTextFormat(Qt::PlainText);
                    error.setText(input.error);
                    error.exec();
                    return;
                }
                fileName = QFileInfo(path).fileName();
                inputContext = {{"image", input.value}};
                applyInput();
            });
}
} // namespace demo
