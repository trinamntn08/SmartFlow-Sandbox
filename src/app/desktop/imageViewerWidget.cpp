#include "imageViewerWidget.h"
#include "imageDemo.h"
#include <smartflow/component.h>
#include <smartflow/workflowWorkspaceWidget.h>
#include <smartflow/graphData.h>
#include <smartflow/validation.h>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTextDocument>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <exception>
#include <utility>

namespace demo
{
using namespace smartflow;

namespace
{
const QString runHint{"Run the pipeline to view its output"};

bool usesImageSource(const Object& node)
{
    auto isSource{[](const QJsonValue& value)
                  {
                      const auto contract{value.toObject().value("contract").toObject()};
                      return contract.value("id") == "image.source" && contract.value("version") == 1;
                  }};
    if (isSource(node))
        return true;
    const auto body{node.value("component").toObject().value("graph").toObject().value("nodes").toArray()};
    return isInstance(node) && std::any_of(body.begin(), body.end(), isSource);
}

QString valueText(const QJsonValue& value)
{
    if (value.isUndefined())
        return runHint;
    const QByteArray json{QJsonDocument(Array{value}).toJson(QJsonDocument::Compact)};
    return QString::fromUtf8(json.mid(1, json.size() - 2));
}

struct LoadedInput
{
    Object value;
    QString error;
};

struct DecodedImage
{
    QImage image;
    QString error;
};
} // namespace

ImageViewerWidget::ImageViewerWidget(Registry registry, QWidget* parent) : QWidget(parent), registry(std::move(registry))
{
    auto layout{new QVBoxLayout(this)};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    value = new QLabel(runHint, this);
    value->setObjectName("resultValue");
    value->setAlignment(Qt::AlignCenter);
    value->setTextFormat(Qt::PlainText);
    value->setWordWrap(true);
    QFont resultFont;
    resultFont.setWeight(QFont::DemiBold);
    value->setFont(resultFont);
    layout->addWidget(value, 1);

    imagePage = new QWidget(this);
    imagePage->setObjectName("imageViewer");
    auto page{new QVBoxLayout(imagePage)};
    page->setContentsMargins(10, 8, 10, 8);
    page->setSpacing(6);
    inputBar = new QWidget(imagePage);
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
    page->addWidget(inputBar);
    connect(openButton, &QPushButton::clicked, this, &ImageViewerWidget::openImage);
    connect(sampleButton, &QPushButton::clicked, this,
            [this]
            {
                inputContext = {};
                fileName.clear();
                applyInput();
            });

    auto choices{new QHBoxLayout};
    auto label{new QLabel("&Output", imagePage)};
    steps = new QComboBox(imagePage);
    steps->setObjectName("imageStep");
    steps->setAccessibleName("Image output step");
    steps->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    steps->setMinimumContentsLength(10);
    label->setBuddy(steps);
    choices->addWidget(label);
    choices->addWidget(steps, 1);
    page->addLayout(choices);
    connect(steps, &QComboBox::currentIndexChanged, this, &ImageViewerWidget::refreshRun);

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
    imagePage->hide();
    refreshInput();
}

void ImageViewerWidget::attach(WorkflowWorkspaceWidget& host)
{
    editor = &host;
    connect(&host, &WorkflowWorkspaceWidget::workspaceChanged, this, &ImageViewerWidget::refreshGraph);
    connect(&host, &WorkflowWorkspaceWidget::projectChanged, this, &ImageViewerWidget::refreshGraph);
    connect(&host, &WorkflowWorkspaceWidget::progress, this, &ImageViewerWidget::refreshRun);
    connect(&host, &WorkflowWorkspaceWidget::finished, this, &ImageViewerWidget::refreshRun);
    connect(&host, &WorkflowWorkspaceWidget::lastRunInvalidated, this, &ImageViewerWidget::refreshRun);
    refreshGraph();
}

ImageViewerWidget::OutputChoices ImageViewerWidget::viewerOutputs(const Registry& registry, const Array& nodes,
                                                                  const Output& previous)
{
    OutputChoices choices;
    if (nodes.isEmpty())
        return choices;
    choices.finalNode = nodes.last().toObject().value("id").toString();
    int contours{-1};
    bool primaryIsImage{false};
    for (const QJsonValue& nodeValue : nodes)
    {
        const auto node{nodeValue.toObject()};
        const Object contract{contractOf(registry, node)};
        const Object ports{outputsOf(contract)};
        const auto id{node.value("id").toString()};
        choices.usesDemoInput |= usesImageSource(node);
        if (id == choices.finalNode && !ports.isEmpty())
        {
            if (isInstance(node))
            {
                // Component reports use the first declared alias as the primary output.
                const auto exposed{node.value("component").toObject().value("outputs").toArray()};
                const auto primary{exposed.first().toObject().value("id").toString()};
                primaryIsImage = ports.value(primary) == "image@1";
            }
            else
                primaryIsImage = ports.constBegin().value() == "image@1";
        }
        for (auto port{ports.constBegin()}; port != ports.constEnd(); ++port)
        {
            if (port.value() != "image@1")
                continue;
            if (contract.value("id") == "image.contours" && port.key() == "image")
                contours = static_cast<int>(choices.entries.size());
            const auto title{contract.value("title").toString(id)};
            choices.entries.append({id, port.key(), title});
        }
    }

    choices.selected = contours >= 0 ? contours : static_cast<int>(choices.entries.size()) - 1;
    if (!choices.entries.isEmpty() && !primaryIsImage)
    {
        choices.selected = static_cast<int>(choices.entries.size());
        choices.entries.append({choices.finalNode, {}, "Pipeline output"});
    }
    for (int i{0}; i < choices.entries.size(); ++i)
        if (choices.entries.at(i).node == previous.node && choices.entries.at(i).port == previous.port)
            choices.selected = i;
    return choices;
}

void ImageViewerWidget::refreshGraph()
{
    const Object next{editor->graph()};
    if (next != graph)
    {
        // Rebuild selectable image outputs when the graph changes, preserving a valid prior choice.
        const bool sameGraph{next.value("id") == graph.value("id")};
        const Output previous{sameGraph ? outputs.value(steps->currentIndex()) : Output{}};
        graph = next;
        OutputChoices choices{viewerOutputs(registry, graph.value("nodes").toArray(), previous)};
        outputs = std::move(choices.entries);
        finalNode = std::move(choices.finalNode);
        usesDemoInput = choices.usesDemoInput;
        const bool imageGraph{!outputs.isEmpty()};
        QMap<QString, int> labels;
        for (const Output& output : outputs)
            ++labels[output.label];
        {
            QSignalBlocker quiet{steps};
            steps->clear();
            for (const Output& output : outputs)
            {
                const QString title{labels[output.label] > 1
                                        ? output.label + " (" + output.node + "." + output.port + ")"
                                        : output.label};
                steps->addItem(title);
            }
            steps->setCurrentIndex(choices.selected);
        }
        imagePage->setVisible(imageGraph);
        value->setVisible(!imageGraph);
        inputBar->setVisible(usesDemoInput);
        applyInput();
        return;
    }
    refreshRun();
}

void ImageViewerWidget::refreshRun()
{
    if (!editor)
        return;
    const Object run{editor->lastRun()};
    const auto primary{run.value("outputs").toObject()};
    if (outputs.isEmpty())
    {
        discardDecode();
        value->setText(valueText(primary.value(finalNode)));
        return;
    }
    const Output output{outputs.value(steps->currentIndex())};
    if (output.port.isEmpty())
    {
        showStatus(valueText(primary.value(output.node)));
        return;
    }
    const auto values{run.value("values").toObject().value(output.node).toObject()};
    const QJsonValue image{values.value(output.port)};
    // A selected image may not be ready yet, or the producing step may have failed.
    if (image.isUndefined())
    {
        const auto report{run.value("nodes").toObject().value(output.node).toObject()};
        const auto reason{report.value("reason").toString()};
        const auto phase{run.value("phase").toString()};
        showStatus(!reason.isEmpty()    ? reason
                   : phase == "running" ? QString("Waiting for this step…")
                   : phase.isEmpty()    ? runHint
                                        : QString("This run produced no image for this output."));
        return;
    }
    if (image != shownImage)
    {
        // The summary follows once the image is decoded.
        if (image != decodingImage)
            decode(image);
        return;
    }
    // The selected image is already shown: a decode started for another selection is no longer wanted.
    discardDecode();
    const QSize size{preview->imageSize()};
    if (size.isEmpty())
        return;
    QString summary{QString("%1 × %2 pixels").arg(size.width()).arg(size.height())};
    const QJsonValue count{values.value("objects")};
    if (count.isDouble())
        summary += QString(" · %1 %2").arg(count.toInteger()).arg(count == 1 ? "object" : "objects");
    preview->setAccessibleDescription(summary);
    details->setText(summary);
    details->show();
}

// Decodes a PNG value of up to 1024 x 1024 pixels off the UI thread. A progress snapshot can carry a
// new image several times a second; only the result for the latest request is shown.
void ImageViewerWidget::decode(const QJsonValue& image)
{
    showStatus("Decoding image…");
    decodingImage = image;
    const quint64 token{decodeGeneration};
    QFutureWatcher<DecodedImage>* watcher{new QFutureWatcher<DecodedImage>(this)};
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
                }
                else
                    showStatus(decoded.error);
                shownImage = image; // a value that failed to decode is not tried again
                refreshRun();
            });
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
    if (editor)
        editor->setInputContext(usesDemoInput ? inputContext : Object{});
    if (!alive)
        return;
    refreshInput();
    refreshRun();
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
} // namespace demo
