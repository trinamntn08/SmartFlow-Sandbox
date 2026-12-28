#pragma once
#include "layoutMetrics.h"
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QTextDocument>
#include <QTextOption>
#include <QVBoxLayout>
#include <QtMath>
#include <functional>

namespace smartflow::widget_helpers
{
inline void emphasize(QWidget& widget)
{
    QFont font;
    font.setWeight(QFont::DemiBold);
    widget.setFont(font);
}

/// @brief A plain text that wraps, inside a word too when the word is wider than the label, as a name or a path can be.
/// So it never makes its panel wider.
class WrappingLabel final : public QLabel
{
  public:
    explicit WrappingLabel(const QString& text)
    {
        setTextFormat(Qt::PlainText);
        setWordWrap(true);
        setText(text);
    }

    QSize minimumSizeHint() const override
    {
        return {0, QLabel::minimumSizeHint().height()};
    }

    int heightForWidth(int width) const override
    {
        QPixmap paper{1, 1}; // only to measure on
        QPainter painter{&paper};
        painter.setFont(font());
        return qCeil(painter.boundingRect(QRectF(0, 0, width, QWIDGETSIZE_MAX), text(), layoutOption()).height());
    }

  protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter{this};
        painter.drawText(QRectF{rect()}, text(), layoutOption());
    }

  private:
    static QTextOption layoutOption()
    {
        QTextOption option{Qt::AlignLeft | Qt::AlignVCenter};
        option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        return option;
    }
};

inline QLabel* plainLabel(const QString& text, QWidget* parent = nullptr)
{
    auto label{new QLabel(parent)};
    label->setTextFormat(Qt::PlainText);
    label->setText(text);
    return label;
}

// What a panel says while it has nothing to show.
inline QLabel* emptyState(const QString& text)
{
    QLabel* label{plainLabel(text)};
    label->setWordWrap(true);
    label->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    return label;
}

// Why something was refused or cannot run. It takes no room until there is a reason.
inline QLabel* issueLabel()
{
    QLabel* label{plainLabel({})};
    label->setWordWrap(true);
    emphasize(*label);
    label->hide();
    return label;
}

// Shows a short text with the full one as its tooltip, or hides the label when there is none.
inline void showSummary(QLabel& label, const QString& summary, const QString& full)
{
    label.setText(summary);
    label.setToolTip(full.isEmpty() ? QString{} : Qt::convertFromPlainText(full, Qt::WhiteSpaceNormal));
    label.setVisible(!full.isEmpty());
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
    row->setContentsMargins(metrics::sectionSpacing, metrics::controlSpacing, metrics::sectionSpacing,
                            metrics::controlSpacing);
    row->setSpacing(metrics::controlSpacing);
    parent->addLayout(row);
    return row;
}

// The header of a panel, as a row for its title and tools.
inline QHBoxLayout* panelHeader(QVBoxLayout* panel)
{
    auto header{new QWidget};
    header->setObjectName("panelHeader");
    auto row{new QHBoxLayout(header)};
    row->setContentsMargins(metrics::sectionSpacing, metrics::tightSpacing, metrics::sectionSpacing,
                            metrics::tightSpacing);
    panel->addWidget(header);
    return row;
}

// How wide a column of a table has to be for a text.
inline int columnWidth(const QWidget& table, const QString& text)
{
    return table.fontMetrics().horizontalAdvance(text) + 18;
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
