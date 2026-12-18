#pragma once
#include <smartflow/types.h>
#include <QFont>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QVBoxLayout>
#include <functional>

namespace smartflow::widget_helpers
{
inline void emphasize(QWidget& widget)
{
    QFont font;
    font.setWeight(QFont::DemiBold);
    widget.setFont(font);
}

inline QLabel* plainLabel(const QString& text, QWidget* parent = nullptr)
{
    auto label{new QLabel(parent)};
    label->setTextFormat(Qt::PlainText);
    label->setText(text);
    return label;
}

inline QString jsonText(QJsonValue value)
{
    if (value.isUndefined())
        return {};
    QByteArray json{QJsonDocument(Array{value}).toJson(QJsonDocument::Compact)};
    return QString::fromUtf8(json.mid(1, json.size() - 2));
}

inline QString displayValue(QJsonValue value)
{
    const auto image{value.toObject()};
    const auto width{image.value("width").toInteger()};
    const auto height{image.value("height").toInteger()};
    if (image.size() == 4 && image.value("format") == "png" && width > 0 && height > 0 &&
        image.value("data").toString().startsWith("iVBORw0KGgo"))
        return QString("PNG image · %1 × %2 pixels").arg(width).arg(height);
    return jsonText(value);
}

inline QVBoxLayout* column(QWidget* widget, int margins = 0)
{
    auto layout{new QVBoxLayout(widget)};
    layout->setContentsMargins(margins, margins, margins, margins);
    layout->setSpacing(0);
    return layout;
}

// A row of tools along the top of a panel.
inline QHBoxLayout* bar(QVBoxLayout* parent)
{
    auto row{new QHBoxLayout};
    row->setContentsMargins(8, 6, 8, 6);
    row->setSpacing(6);
    parent->addLayout(row);
    return row;
}

inline void connectButton(QPushButton* button, const std::function<void()>& action)
{
    QObject::connect(button, &QPushButton::clicked, button, action);
}

inline QPushButton* button(QHBoxLayout* layout, QString title, std::function<void()> action)
{
    auto button{new QPushButton(title)};
    layout->addWidget(button);
    connectButton(button, action);
    return button;
}

inline bool confirmRemoval(QWidget* parent, const QString& title, const QString& message)
{
    const QPointer<QMessageBox> dialog{
        new QMessageBox(QMessageBox::Question, title, {}, QMessageBox::Yes | QMessageBox::Cancel, parent)};
    dialog->setTextFormat(Qt::PlainText);
    dialog->setText(message);
    dialog->setDefaultButton(QMessageBox::Cancel);
    const int answer{dialog->exec()};
    if (!dialog)
        return false;
    delete dialog.data();
    return answer == QMessageBox::Yes;
}
} // namespace smartflow::widget_helpers
