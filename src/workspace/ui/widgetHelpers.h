#pragma once
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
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

inline QPushButton* button(QHBoxLayout* layout, QString title, std::function<void()> action)
{
    auto button{new QPushButton(title)};
    layout->addWidget(button);
    QObject::connect(button, &QPushButton::clicked, button, action);
    return button;
}
} // namespace smartflow::widget_helpers
