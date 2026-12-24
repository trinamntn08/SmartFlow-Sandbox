#include "workspaceRunSettings.h"
#include "../workspaceExecution.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QKeyEvent>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QThread>
#include <QTimer>

namespace smartflow
{
// A form in a native popup keeps ordinary field editing and Tab navigation. Escape and a click
// outside close it; its button tracks that state without capturing the workspace widget's shorter-lived State.
class RunSettingsPopup final : public QFrame
{
    QPointer<QPushButton> owner;

  public:
    RunSettingsPopup(QWidget* parent, QPushButton* button) : QFrame(parent, Qt::Popup), owner(button)
    {
        setObjectName("runSettingsPanel");
        setAccessibleName("Run settings");
        setWindowTitle("Run settings");
        setFrameShape(QFrame::StyledPanel);
        setAutoFillBackground(true);
        setAttribute(Qt::WA_WindowPropagation);
        setAttribute(Qt::WA_NoMouseReplay); // dismissing on its own button must not reopen it
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        if (event->key() == Qt::Key_Escape)
        {
            hide();
            event->accept();
        }
        else
            QFrame::keyPressEvent(event);
    }

    void hideEvent(QHideEvent* event) override
    {
        const QPointer<QPushButton> button{owner};
        QFrame::hideEvent(event);
        if (!button)
            return;
        button->setChecked(false);
        if (!button)
            return;
        // Qt restores focus after hideEvent. Wait for that restoration before focusing the opener.
        QTimer::singleShot(0, button.data(),
                           [button]
                           {
                               if (button && !QApplication::activePopupWidget())
                                   button->setFocus(Qt::PopupFocusReason);
                           });
    }
};

WorkspaceRunSettings::WorkspaceRunSettings(WorkspaceExecution& execution, QWidget& workspaceWidget)
    : execution(execution), workspaceWidget(workspaceWidget)
{
}

void WorkspaceRunSettings::build(QHBoxLayout* header)
{
    owner = new QPushButton("Run &settings");
    owner->setObjectName("runSettingsButton");
    owner->setAccessibleName("Run settings");
    owner->setToolTip("Execution mode, thread budget and live updates");
    owner->setCheckable(true);
    owner->setMinimumHeight(32);
    header->addWidget(owner);
    popup = new RunSettingsPopup(&workspaceWidget, owner);
    auto settings{new QFormLayout(popup)};
    settings->setContentsMargins(16, 16, 16, 16);
    settings->setHorizontalSpacing(12);
    settings->setVerticalSpacing(12);
    settings->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    modeBox = new QComboBox;
    modeBox->setObjectName("executionMode");
    modeBox->setAccessibleName("Execution mode");
    modeBox->setToolTip("Sequential runs one step at a time. Parallel runs every ready step that fits "
                        "the thread budget. Changing this cancels the current run.");
    modeBox->addItems({"Sequential", "Parallel"});
    modeBox->setMinimumHeight(32);
    auto executionLabel{new QLabel("&Execution")};
    executionLabel->setBuddy(modeBox);
    settings->addRow(executionLabel, modeBox);
    threadLabel = new QLabel("&Threads");
    threadLabel->setObjectName("threadLabel");
    threadBox = new QSpinBox;
    threadBox->setObjectName("threadCount");
    threadBox->setAccessibleName("Threads");
    threadBox->setToolTip("Threads shared by the steps running at once in Parallel mode (1–64). "
                          "Changing this cancels the current run.");
    threadBox->setRange(1, 64);
    threadBox->setKeyboardTracking(false); // a typed number applies once, not per digit
    threadBox->setMinimumHeight(32);
    threadLabel->setBuddy(threadBox);
    settings->addRow(threadLabel, threadBox);
    liveBox = new QCheckBox("&Live updates");
    liveBox->setObjectName("liveUpdates");
    liveBox->setToolTip("Run the pipeline again after each change to the graph or its inputs.");
    liveBox->setAccessibleName("Live updates");
    liveBox->setMinimumHeight(32);
    settings->addRow(liveBox);
    QWidget::setTabOrder(modeBox, threadBox);
    QWidget::setTabOrder(threadBox, liveBox);
    connectControls();
    sync();
}

void WorkspaceRunSettings::connectControls()
{
    QObject::connect(owner, &QPushButton::clicked, &workspaceWidget,
                     [this]
                     {
                         if (!owner->isChecked())
                         {
                             popup->hide();
                             return;
                         }
                         popup->adjustSize();
                         QPoint point{owner->mapToGlobal(QPoint(owner->width() - popup->width(), owner->height() + 4))};
                         const QRect available{owner->screen()->availableGeometry()};
                         point.setX(qBound(available.left(), point.x(),
                                           qMax(available.left(), available.right() - popup->width() + 1)));
                         point.setY(qBound(available.top(), point.y(),
                                           qMax(available.top(), available.bottom() - popup->height() + 1)));
                         popup->move(point);
                         const QPointer<QComboBox> focusedControl{modeBox};
                         popup->show();
                         if (focusedControl)
                             focusedControl->setFocus(Qt::PopupFocusReason);
                     });
    QObject::connect(modeBox, &QComboBox::currentIndexChanged, &workspaceWidget,
                     [this](int index)
                     {
                         ExecutionOptions next{execution.options()};
                         next.mode = index == 1 ? ExecutionOptions::Parallel : ExecutionOptions::Sequential;
                         // Choosing Parallel with one thread would change nothing, so it starts with one per core.
                         if (index == 1 && next.maxThreads == 1)
                             next.maxThreads = qBound(1, QThread::idealThreadCount(), 64);
                         execution.setExecution(next);
                     });
    QObject::connect(threadBox, &QSpinBox::valueChanged, &workspaceWidget,
                     [this](int count) {
                         execution.setExecution({execution.options().mode, count});
                     });
    QObject::connect(liveBox, &QCheckBox::toggled, &workspaceWidget, [this](bool on) { execution.setLive(on); });
}

void WorkspaceRunSettings::sync()
{
    QSignalBlocker mode{modeBox};
    QSignalBlocker threads{threadBox};
    QSignalBlocker live{liveBox};
    const ExecutionOptions options{execution.options()};
    const bool parallel{options.mode == ExecutionOptions::Parallel};
    modeBox->setCurrentIndex(parallel ? 1 : 0);
    threadBox->setValue(options.maxThreads);
    threadBox->setEnabled(parallel);
    threadLabel->setEnabled(parallel);
    liveBox->setChecked(execution.liveUpdates());
}

void WorkspaceRunSettings::silence()
{
    for (QObject* control : QList<QObject*>{modeBox, threadBox, liveBox, owner})
        if (control)
            control->blockSignals(true);
}
} // namespace smartflow
