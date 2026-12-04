#pragma once
#include <QHBoxLayout>
#include <QPushButton>
#include <QVBoxLayout>
#include <functional>

namespace smartflow::workspace_widgets
{
inline QVBoxLayout* column(QWidget* widget, int margins = 0)
{
    auto layout = new QVBoxLayout(widget);
    layout->setContentsMargins(margins, margins, margins, margins);
    layout->setSpacing(0);
    return layout;
}

inline QPushButton* button(QHBoxLayout* layout, QString title, std::function<void()> action)
{
    auto button = new QPushButton(title);
    layout->addWidget(button);
    QObject::connect(button, &QPushButton::clicked, button, action);
    return button;
}
} // namespace smartflow::workspace_widgets
