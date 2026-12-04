#include "imageViewer.h"
#include "imageDemo.h"
#include <smartflow/editor.h>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <exception>
#include <utility>

namespace demo
{
using namespace smartflow;

class ImagePreview final : public QLabel
{
  public:
    using QLabel::QLabel;

    void setImage(QImage next)
    {
        image = std::move(next);
        update();
    }

    QSize imageSize() const
    {
        return image.size();
    }

  protected:
    void paintEvent(QPaintEvent* event) override
    {
        if (image.isNull())
        {
            QLabel::paintEvent(event);
            return;
        }
        const auto bounds = contentsRect();
        const auto size = image.size().scaled(bounds.size(), Qt::KeepAspectRatio);
        QRect target(QPoint(), size);
        target.moveCenter(bounds.center());
        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(target, image);
    }

  private:
    QImage image;
};

namespace
{
const QString runHint = "Run the pipeline to view its output";

bool usesImageSource(const Object& node)
{
    auto isSource = [](const QJsonValue& value)
    {
        const auto contract = value.toObject().value("contract").toObject();
        return contract.value("id") == "image.source" && contract.value("version") == 1;
    };
    if (isSource(node))
        return true;
    const auto body = node.value("component").toObject().value("graph").toObject().value("nodes").toArray();
    return isInstance(node) && std::any_of(body.begin(), body.end(), isSource);
}

QString valueText(const QJsonValue& value)
{
    if (value.isUndefined())
        return runHint;
    const auto json = QJsonDocument(Array{value}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(json.mid(1, json.size() - 2));
}

struct LoadedInput
{
    Object value;
    QString error;
};
} // namespace

ImageViewer::ImageViewer(Registry registry, QWidget* parent) : QWidget(parent), registry(std::move(registry))
{
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    value = new QLabel(runHint, this);
    value->setObjectName("resultValue");
    value->setAlignment(Qt::AlignCenter);
    value->setTextFormat(Qt::PlainText);
    value->setWordWrap(true);
    layout->addWidget(value, 1);

    imagePage = new QWidget(this);
    imagePage->setObjectName("imageViewer");
    auto page = new QVBoxLayout(imagePage);
    page->setContentsMargins(10, 8, 10, 8);
    page->setSpacing(6);
    inputBar = new QWidget(imagePage);
    auto input = new QHBoxLayout(inputBar);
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
    connect(openButton, &QPushButton::clicked, this, &ImageViewer::openImage);
    connect(sampleButton, &QPushButton::clicked, this,
            [this]
            {
                inputContext = {};
                fileName.clear();
                applyInput();
            });

    auto choices = new QHBoxLayout;
    auto label = new QLabel("&Output", imagePage);
    steps = new QComboBox(imagePage);
    steps->setObjectName("imageStep");
    steps->setAccessibleName("Image output step");
    steps->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    steps->setMinimumContentsLength(10);
    label->setBuddy(steps);
    choices->addWidget(label);
    choices->addWidget(steps, 1);
    page->addLayout(choices);
    connect(steps, &QComboBox::currentIndexChanged, this, &ImageViewer::refreshRun);

    preview = new ImagePreview(imagePage);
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

void ImageViewer::attach(Editor& host)
{
    editor = &host;
    connect(&host, &Editor::documentChanged, this, &ImageViewer::refreshGraph);
    connect(&host, &Editor::projectChanged, this, &ImageViewer::refreshGraph);
    connect(&host, &Editor::progress, this, &ImageViewer::refreshRun);
    connect(&host, &Editor::finished, this, &ImageViewer::refreshRun);
    refreshGraph();
}

void ImageViewer::refreshGraph()
{
    const auto next = editor->graph();
    if (next != graph)
    {
        // Rebuild selectable image outputs when the graph changes, preserving a valid prior choice.
        const auto previous = outputs.value(steps->currentIndex());
        const bool sameGraph = next.value("id") == graph.value("id");
        graph = next;
        const auto nodes = graph.value("nodes").toArray();
        finalNode = nodes.last().toObject().value("id").toString();
        outputs.clear();
        usesDemoInput = false;
        int contours = -1;
        bool primaryIsImage = false;
        for (auto nodeValue : nodes)
        {
            const auto node = nodeValue.toObject();
            const auto contract = contractOf(registry, node);
            const auto ports = outputsOf(contract);
            const auto id = node.value("id").toString();
            usesDemoInput |= usesImageSource(node);
            if (id == finalNode && !ports.isEmpty())
                primaryIsImage = ports.constBegin().value() == "image@1";
            for (auto port = ports.constBegin(); port != ports.constEnd(); ++port)
            {
                if (port.value() != "image@1")
                    continue;
                if (contract.value("id") == "image.contours" && port.key() == "image")
                    contours = outputs.size();
                const auto title = contract.value("title").toString(id);
                outputs.append({id, port.key(), title});
            }
        }
        const bool imageGraph = !outputs.isEmpty();
        int selected = contours >= 0 ? contours : outputs.size() - 1;
        if (imageGraph && !primaryIsImage)
        {
            selected = outputs.size();
            outputs.append({finalNode, {}, "Pipeline output"});
        }
        QMap<QString, int> labels;
        for (const auto& output : outputs)
            ++labels[output.label];
        {
            QSignalBlocker quiet(steps);
            steps->clear();
            for (const auto& output : outputs)
            {
                const auto title = labels[output.label] > 1
                                       ? output.label + " (" + output.node + "." + output.port + ")"
                                       : output.label;
                if (sameGraph && output.node == previous.node && output.port == previous.port)
                    selected = steps->count();
                steps->addItem(title);
            }
            steps->setCurrentIndex(selected);
        }
        imagePage->setVisible(imageGraph);
        value->setVisible(!imageGraph);
        inputBar->setVisible(usesDemoInput);
        applyInput();
        return;
    }
    refreshRun();
}

void ImageViewer::refreshRun()
{
    if (!editor)
        return;
    const auto run = editor->lastRun();
    const auto primary = run.value("outputs").toObject();
    if (outputs.isEmpty())
    {
        value->setText(valueText(primary.value(finalNode)));
        return;
    }
    const auto output = outputs.value(steps->currentIndex());
    if (output.port.isEmpty())
    {
        showStatus(valueText(primary.value(output.node)));
        return;
    }
    const auto values = run.value("values").toObject().value(output.node).toObject();
    const auto image = values.value(output.port);
    // A selected image may not be ready yet, or the producing step may have failed.
    if (image.isUndefined())
    {
        const auto report = run.value("nodes").toObject().value(output.node).toObject();
        const auto reason = report.value("reason").toString();
        const auto phase = run.value("phase").toString();
        showStatus(!reason.isEmpty()    ? reason
                   : phase == "running" ? QString("Waiting for this step…")
                   : phase.isEmpty()    ? runHint
                                        : QString("This run produced no image for this output."));
        return;
    }
    if (image != shownImage)
    {
        try
        {
            preview->setImage(imageFromValue(image));
            preview->clear();
        }
        catch (const std::exception& e)
        {
            showStatus(QString::fromUtf8(e.what()));
        }
        shownImage = image;
    }
    const QSize size = preview->imageSize();
    if (size.isEmpty())
        return;
    auto summary = QString("%1 × %2 pixels").arg(size.width()).arg(size.height());
    const auto count = values.value("objects");
    if (count.isDouble())
        summary += QString(" · %1 %2").arg(count.toInteger()).arg(count == 1 ? "object" : "objects");
    preview->setAccessibleDescription(summary);
    details->setText(summary);
    details->show();
}

void ImageViewer::showStatus(const QString& text)
{
    shownImage = QJsonValue::Undefined;
    preview->setImage({});
    preview->setText(text);
    preview->setAccessibleDescription(text);
    details->hide();
}

void ImageViewer::refreshInput()
{
    openButton->setEnabled(!loading);
    sampleButton->setEnabled(!loading && !inputContext.isEmpty());
    inputName->setText(loading ? QString("Loading image…") : fileName.isEmpty() ? "Sample image" : fileName);
    inputName->setToolTip(fileName);
}

void ImageViewer::applyInput()
{
    if (editor)
        editor->setInputContext(usesDemoInput ? inputContext : Object{});
    refreshInput();
    refreshRun();
}

void ImageViewer::openImage()
{
    const auto path =
        QFileDialog::getOpenFileName(this, "Open image", {}, "Images (*.png *.jpg *.jpeg *.bmp);;All files (*)");
    if (path.isEmpty())
        return;
    loading = true;
    refreshInput();
    // Decode the image off the UI thread, then apply its context on the UI thread.
    auto watcher = new QFutureWatcher<LoadedInput>(this);
    connect(watcher, &QFutureWatcher<LoadedInput>::finished, this,
            [this, watcher, path]
            {
                const auto input = watcher->result();
                watcher->deleteLater();
                loading = false;
                if (!input.error.isEmpty())
                {
                    refreshInput();
                    QMessageBox error(QMessageBox::Warning, "Open image", input.error, QMessageBox::Ok, this);
                    error.setTextFormat(Qt::PlainText);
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
