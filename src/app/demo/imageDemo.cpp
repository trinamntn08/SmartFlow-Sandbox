#include "imageDemo.h"
#include "demo.h"
#include <QBitArray>
#include <QBuffer>
#include <QFileInfo>
#include <QImageReader>
#include <QLinearGradient>
#include <QPainter>
#include <QPolygon>
#include <stdexcept>

namespace demo
{
using namespace smartflow;

namespace
{
constexpr int imageLimit{1024};

bool supportedSize(const QSize& size)
{
    return !size.isEmpty() && size.width() <= imageLimit && size.height() <= imageLimit;
}

QImage opaque(const QImage& image)
{
    if (!image.hasAlphaChannel())
        return image.convertToFormat(QImage::Format_RGB32);
    QImage result{image.size(), QImage::Format_RGB32};
    result.fill(Qt::black);
    QPainter painter{&result};
    painter.drawImage(0, 0, image);
    painter.end();
    return result;
}

QImage sampleImage()
{
    QImage image{768, 480, QImage::Format_RGB32};
    QPainter painter{&image};
    painter.setRenderHint(QPainter::Antialiasing);
    QLinearGradient background{0, 0, static_cast<double>(image.width()), static_cast<double>(image.height())};
    background.setColorAt(0, QColor("#162532"));
    background.setColorAt(1, QColor("#314754"));
    painter.fillRect(image.rect(), background);
    painter.setPen(QColor("#3d515c"));
    for (int x{16}; x < image.width(); x += 32)
        painter.drawLine(x, 0, x, image.height());
    for (int y{16}; y < image.height(); y += 32)
        painter.drawLine(0, y, image.width(), y);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#91d5f1"));
    painter.drawEllipse(QRectF(77, 80, 194, 194));
    painter.setBrush(QColor("#ffd18c"));
    painter.drawRoundedRect(QRectF(393, 61, 278, 156), 24, 24);
    painter.setBrush(QColor("#ddbae8"));
    painter.drawPolygon(QPolygonF(QList<QPointF>{{465, 266}, {592, 335}, {534, 427}, {382, 416}, {337, 319}}));
    painter.end();
    return image;
}

struct ColorSum
{
    int red{0};
    int green{0};
    int blue{0};

    void add(QRgb pixel, int weight)
    {
        red += weight * qRed(pixel);
        green += weight * qGreen(pixel);
        blue += weight * qBlue(pixel);
    }

    QRgb average(int count) const
    {
        return qRgb((red + count / 2) / count, (green + count / 2) / count, (blue + count / 2) / count);
    }
};

// Transpose each pass so both axes use the same sliding window over contiguous input rows.
QImage blurRows(const QImage& image, int radius, const Invocation& call, double start)
{
    const int width{image.width()};
    const int height{image.height()};
    QImage result{height, width, QImage::Format_RGB32};
    for (int y{0}; y < height; ++y)
    {
        if (call.cancelled())
            return {};
        const auto* row{reinterpret_cast<const QRgb*>(image.constScanLine(y))};
        ColorSum sum;
        int first{0};
        int end{qMin(width, radius + 1)};
        for (int i{first}; i < end; ++i)
            sum.add(row[i], 1);
        for (int x{0}; x < width; ++x)
        {
            auto* target{reinterpret_cast<QRgb*>(result.scanLine(x))};
            target[y] = sum.average(end - first);
            if (x >= radius)
                sum.add(row[first++], -1);
            if (end < width)
                sum.add(row[end++], 1);
        }
        if (y % 16 == 0)
            call.progress(start + 0.5 * y / height);
    }
    return result;
}

QJsonValue grayscale(const Invocation& call)
{
    const QImage image{imageFromValue(call.inputs.value("image"))};
    return imageValue(opaque(image).convertToFormat(QImage::Format_Grayscale8));
}

QJsonValue blur(const Invocation& call)
{
    const QImage image{opaque(imageFromValue(call.inputs.value("image")))};
    const int radius{qRound(call.params.value("radius").toDouble())};
    QImage horizontal{blurRows(image, radius, call, 0)};
    if (horizontal.isNull())
        return {};
    QImage result{blurRows(horizontal, radius, call, 0.5)};
    return result.isNull() ? QJsonValue() : QJsonValue(imageValue(result));
}

QJsonValue threshold(const Invocation& call)
{
    QImage image{opaque(imageFromValue(call.inputs.value("image"))).convertToFormat(QImage::Format_Grayscale8)};
    const int level{qRound(call.params.value("level").toDouble())};
    const bool invert{call.params.value("invert").toBool()};
    for (int y{0}; y < image.height(); ++y)
    {
        if (call.cancelled())
            return {};
        uchar* row{image.scanLine(y)};
        for (int x{0}; x < image.width(); ++x)
            row[x] = ((row[x] >= level) != invert) ? 255 : 0;
        if (y % 16 == 0)
            call.progress(double(y) / image.height());
    }
    return imageValue(image);
}

QJsonValue contours(const Invocation& call)
{
    const QImage mask{imageFromValue(call.inputs.value("mask")).convertToFormat(QImage::Format_Grayscale8)};
    const int width{mask.width()};
    const int height{mask.height()};
    QJsonValue background{call.inputs.value("background")};
    QImage overlay{opaque(background.isUndefined() ? mask : imageFromValue(background))};
    if (overlay.size() != mask.size())
        throw std::runtime_error("The mask and original image must have the same size.");

    const int minimumArea{qRound(call.params.value("minimum-area").toDouble())};
    QBitArray visited(width * height);
    QList<int> region;
    QPolygon border;
    int count{0};
    // Visit each connected foreground region once, keeping borders only for large enough regions.
    auto foreground{[&](int x, int y) { return mask.constScanLine(y)[x] >= 128; }};
    for (int y{0}; y < height; ++y)
    {
        if (call.cancelled())
            return {};
        for (int x{0}; x < width; ++x)
        {
            const int start{y * width + x};
            if (visited.testBit(start) || !foreground(x, y))
                continue;
            visited.setBit(start);
            region.clear();
            region.append(start);
            const qsizetype firstBorder{border.size()};
            for (qsizetype i{0}; i < region.size(); ++i)
            {
                if (i % 4096 == 0 && call.cancelled())
                    return {};
                const int px{region[i] % width};
                const int py{region[i] / width};
                if (px == 0 || px == width - 1 || py == 0 || py == height - 1 || !foreground(px - 1, py) ||
                    !foreground(px + 1, py) || !foreground(px, py - 1) || !foreground(px, py + 1))
                    border.append(QPoint(px, py));
                for (int ny{qMax(0, py - 1)}; ny <= qMin(height - 1, py + 1); ++ny)
                    for (int nx{qMax(0, px - 1)}; nx <= qMin(width - 1, px + 1); ++nx)
                    {
                        const int index{ny * width + nx};
                        if (!visited.testBit(index) && foreground(nx, ny))
                        {
                            visited.setBit(index);
                            region.append(index);
                        }
                    }
            }
            if (region.size() >= minimumArea)
                ++count;
            else
                border.resize(firstBorder);
        }
        if (y % 16 == 0)
            call.progress(double(y) / height);
    }
    QPainter painter{&overlay};
    painter.setPen(QPen(QColor("#12261c"), 5, Qt::SolidLine, Qt::RoundCap));
    painter.drawPoints(border);
    painter.setPen(QPen(QColor("#a6fa7e"), 3, Qt::SolidLine, Qt::RoundCap));
    painter.drawPoints(border);
    painter.end();
    return Object{{"image", imageValue(overlay)}, {"objects", count}};
}

Object numeric(QString label, int value, int min, int max)
{
    return {{"label", label}, {"default", value}, {"min", min}, {"max", max}};
}

// A single-output image step returns the image object itself. Contours also reports an object count.
void addStep(Registry& registry, QString id, QString title, Object inputs, QString method, QString methodTitle,
             Object parameters, Operation operation, bool findsContours = false)
{
    Object contract{ref(id)};
    // The headless host can already own this contract ID and version.
    if (registry.step(contract))
        return;
    contract["title"] = title;
    contract["inputs"] = inputs;
    if (findsContours)
    {
        contract["outputs"] = Object{{"image", "image@1"}, {"objects", "number@1"}};
        contract["optional"] = Array{"background"};
    }
    else
        contract["output"] = Object{{"port", "image"}, {"schema", "image@1"}};
    Object algorithm{ref(method)};
    algorithm["title"] = methodTitle;
    algorithm["parameters"] = parameters;
    algorithm["execution"] = Object{{"reentrant", true}};
    registry.add({contract, {{algorithm, std::move(operation)}}});
}
} // namespace

Object imageValue(const QImage& image)
{
    // Encode image values as bounded JSON-compatible PNG payloads for graph transport.
    if (!supportedSize(image.size()))
        throw std::runtime_error("Image dimensions must be from 1 to 1024 pixels per side.");
    QByteArray bytes;
    QBuffer buffer{&bytes};
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG"))
        throw std::runtime_error("Could not encode the image as PNG.");
    return {{"format", "png"},
            {"width", image.width()},
            {"height", image.height()},
            {"data", QString::fromLatin1(bytes.toBase64())}};
}

QImage imageFromValue(const QJsonValue& value)
{
    const auto payload{value.toObject()};
    const QSize size{payload.value("width").toInt(), payload.value("height").toInt()};
    const auto text{payload.value("data").toString()};
    if (payload.value("format") != "png" || !supportedSize(size) || text.isEmpty() || text.size() > 6 * 1024 * 1024)
        throw std::runtime_error("Expected a PNG image payload of at most 1024 pixels per side.");
    QByteArray bytes{QByteArray::fromBase64(text.toLatin1(), QByteArray::AbortOnBase64DecodingErrors)};
    QBuffer buffer{&bytes};
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader{&buffer, "png"};
    reader.setAutoDetectImageFormat(false);
    if (reader.size() == size)
    {
        QImage image{reader.read()};
        if (!image.isNull() && image.size() == size)
            return image;
    }
    throw std::runtime_error("Invalid PNG data or image dimensions.");
}

QImage loadImage(const QString& path)
{
    if (QFileInfo(path).size() > 32 * 1024 * 1024)
        throw std::runtime_error("Choose an image file under 32 MB.");
    QImageReader reader{path};
    reader.setAutoTransform(true);
    const QSize size{reader.size()};
    if (size.isEmpty())
        throw std::runtime_error(("Could not read the image: " + reader.errorString()).toStdString());
    if (qint64(size.width()) * size.height() > 24'000'000)
        throw std::runtime_error("Choose an image under 24 megapixels.");
    if (!supportedSize(size))
        reader.setScaledSize(size.scaled(imageLimit, imageLimit, Qt::KeepAspectRatio).expandedTo({1, 1}));
    const QImage image{reader.read()};
    if (image.isNull())
        throw std::runtime_error(("Could not read the image: " + reader.errorString()).toStdString());
    return opaque(image);
}

void addImageSteps(Registry& registry)
{
    if (!registry.hasOutputValidator("image@1"))
        registry.addOutputValidator("image@1",
                                    [](const QJsonValue& value)
                                    {
                                        imageFromValue(value);
                                        return QString{};
                                    });
    // The sample source feeds the same image contracts used by the remaining operations.
    addStep(registry, "image.source", "Image source", {}, "sample", "Sample or loaded image", {},
            [](const Invocation& call) -> QJsonValue
            {
                const QJsonValue input{call.context.value("image")};
                if (input.isUndefined())
                    return imageValue(sampleImage());
                return input;
            });
    const Object imageInput{{"image", "image@1"}};
    addStep(registry, "image.grayscale", "Grayscale", imageInput, "luminance", "Luminance", {}, grayscale);
    addStep(registry, "image.blur", "Blur", imageInput, "box", "Box blur",
            {{"radius", numeric("Radius (px)", 3, 0, 32)}}, blur);
    addStep(registry, "image.threshold", "Threshold", imageInput, "binary", "Binary mask",
            {{"level", numeric("Threshold", 145, 0, 255)},
             {"invert", Object{{"label", "Dark foreground"}, {"default", false}}}},
            threshold);
    addStep(registry, "image.contours", "Detect contours", {{"mask", "image@1"}, {"background", "image@1"}},
            "connected", "Connected regions",
            {{"minimum-area", numeric("Minimum area (px²)", 120, 1, imageLimit * imageLimit)}}, contours, true);
}
} // namespace demo
