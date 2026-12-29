#pragma once
#include "widgetHelpers.h"
#include <QColor>
#include <QLabel>
#include <QPainter>
#include <QPolygonF>
#include <QPushButton>
#include <QStyleOptionButton>
#include <QStylePainter>

// The controls of the toolbar that paint themselves.
namespace smartflow
{
/// @brief Paint just the label and menu arrow at rest, even on styles that fill flat buttons.
class ToolbarButton final : public QPushButton
{
    int textPadding() const
    {
        return menu() ? 40 : 24;
    }

  public:
    using QPushButton::QPushButton;

    QSize sizeHint() const override
    {
        QSize hint{QPushButton::sizeHint()};
        const int textWidth{fontMetrics().size(Qt::TextShowMnemonic, text()).width()};
        hint.setWidth(textWidth + textPadding());
        return hint;
    }

    void paintEvent(QPaintEvent*) override
    {
        QStyleOptionButton option;
        initStyleOption(&option);
        const int availableWidth{qMax(0, width() - textPadding())};
        option.text = fontMetrics().elidedText(text(), Qt::ElideMiddle, availableWidth, Qt::TextShowMnemonic);
        QStylePainter painter{this};
        if (option.state & (QStyle::State_MouseOver | QStyle::State_HasFocus | QStyle::State_Sunken | QStyle::State_On))
        {
            painter.drawControl(QStyle::CE_PushButton, option);
            return;
        }
        option.palette.setBrush(QPalette::ButtonText, option.palette.windowText());
        if (menu())
        {
            QStyleOption arrow;
            arrow.initFrom(this);
            arrow.rect =
                QStyle::visualRect(layoutDirection(), rect(), QRect(width() - 18, (height() - 12) / 2, 12, 12));
            painter.drawPrimitive(QStyle::PE_IndicatorArrowDown, arrow);
            option.features &= ~QStyleOptionButton::HasMenu;
            option.rect = QStyle::visualRect(layoutDirection(), rect(), rect().adjusted(0, 0, -16, 0));
        }
        painter.drawControl(QStyle::CE_PushButtonLabel, option);
    }
};

/// @brief Elide long progress messages without changing the accessible text or the toolbar minimum width.
class PipelineStatus final : public QLabel
{
  public:
    PipelineStatus()
    {
        setObjectName("status");
        setTextFormat(Qt::PlainText);
        setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    }

    QSize minimumSizeHint() const override
    {
        return {qMax(64, fontMetrics().horizontalAdvance("Pipeline…")), QLabel::minimumSizeHint().height()};
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter{this};
        painter.setPen(palette().windowText().color());
        painter.drawText(rect(), alignment(), fontMetrics().elidedText(text(), Qt::ElideMiddle, width()));
    }
};

/// @brief A color of the Run button in a light and in a dark window.
struct RunButtonColor
{
    const char* light;
    const char* dark;
};

inline constexpr RunButtonColor runButtonFill{"#00686e", "#79dadd"};
inline constexpr RunButtonColor runButtonText{"#ffffff", "#102d32"};

/// @brief Keeps the run and stop actions in the same place as the pipeline changes state.
class PipelineButton final : public QPushButton
{
    bool running{false};

  public:
    PipelineButton()
    {
        setObjectName("run");
        setAttribute(Qt::WA_Hover);
        widget_helpers::emphasize(*this);
        refresh(false, false, true);
    }

    void refresh(bool active, bool cancelling, bool ready)
    {
        running = active;
        setEnabled(!cancelling && (active || ready));
        setText(cancelling ? "Cancelling…" : active ? "Cancel pipeline" : "Run pipeline");
        setAccessibleName(text());
    }

    QSize sizeHint() const override
    {
        QSize hint{QPushButton::sizeHint()};
        hint.setWidth(fontMetrics().horizontalAdvance("Cancel pipeline") + 48);
        return hint;
    }

    QSize minimumSizeHint() const override
    {
        return sizeHint();
    }

    void paintEvent(QPaintEvent*) override
    {
        const bool dark{palette().window().color().lightness() < 128};
        QColor background{dark ? runButtonFill.dark : runButtonFill.light};
        QColor foreground{dark ? runButtonText.dark : runButtonText.light};
        if (!isEnabled() || running)
        {
            background = palette().button().color();
            foreground = palette().buttonText().color();
        }
        if (isEnabled() && isDown())
            background = dark ? background.darker(115) : background.darker(125);
        else if (isEnabled() && underMouse())
            background = background.lighter(115);

        QPainter painter{this};
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setBrush(background);
        painter.setPen(Qt::NoPen);
        painter.drawRoundedRect(rect(), 5, 5);
        if (hasFocus())
        {
            painter.setBrush(Qt::NoBrush);
            painter.setPen(foreground);
            painter.drawRoundedRect(rect().adjusted(3, 3, -3, -3), 3, 3);
        }
        const int left{(width() - fontMetrics().horizontalAdvance(text()) - 18) / 2};
        painter.setPen(foreground);
        painter.drawText(rect().adjusted(left + 18, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, text());
        painter.translate(left, height() / 2);
        painter.setPen(Qt::NoPen);
        painter.setBrush(foreground);
        if (running)
            painter.drawRoundedRect(QRectF(0, -5, 10, 10), 1, 1);
        else
            painter.drawPolygon(QPolygonF{{0, -6}, {10, 0}, {0, 6}});
    }
};
} // namespace smartflow
