#include "workspaceRunSettings.h"
#include "../workspaceExecution.h"
#include "hostSafe.h"
#include "layoutMetrics.h"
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
    QPointer<QPushButton> settingsButton;

  public:
    RunSettingsPopup(QWidget* parent, QPushButton* button) : QFrame(parent, Qt::Popup), settingsButton(button)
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
        const QPointer<QPushButton> button{settingsButton};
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
    settingsButton = new QPushButton("Run &settings");
    settingsButton->setObjectName("runSettingsButton");
    settingsButton->setAccessibleName("Run settings");
    settingsButton->setToolTip("Execution mode, thread budget and live updates");
    settingsButton->setCheckable(true);
    settingsButton->setMinimumHeight(metrics::controlHeight);
    header->addWidget(settingsButton);
    popup = new RunSettingsPopup(&workspaceWidget, settingsButton);
    auto settings{new QFormLayout(popup)};
    settings->setContentsMargins(metrics::pageMargin, metrics::pageMargin, metrics::pageMargin, metrics::pageMargin);
    settings->setSpacing(metrics::sectionSpacing);
    settings->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    modeBox = new HostSafe<QComboBox>;
    modeBox->setObjectName("executionMode");
    modeBox->setAccessibleName("Execution mode");
    modeBox->setToolTip("Sequential runs one step at a time. Parallel runs every ready step that fits "
                        "the thread budget. Changing this cancels the current run.");
    modeBox->addItems({"Sequential", "Parallel"});
    modeBox->setMinimumHeight(metrics::controlHeight);
    auto executionLabel{new QLabel("&Execution")};
    executionLabel->setBuddy(modeBox);
    settings->addRow(executionLabel, modeBox);
    threadLabel = new QLabel("&Threads");
    threadLabel->setObjectName("threadLabel");
    threadBox = new HostSafe<QSpinBox>;
    threadBox->setObjectName("threadCount");
    threadBox->setAccessibleName("Threads");
    threadBox->setToolTip(QString("Threads shared by the steps running at once in Parallel mode (1–%1). "
                                  "Changing this cancels the current run.")
                              .arg(runThreadLimit));
    threadBox->setRange(1, runThreadLimit);
    threadBox->setKeyboardTracking(false); // a typed number applies once, not per digit
    threadBox->setMinimumHeight(metrics::controlHeight);
    threadLabel->setBuddy(threadBox);
    settings->addRow(threadLabel, threadBox);
    liveBox = new QCheckBox("&Live updates");
    liveBox->setObjectName("liveUpdates");
    liveBox->setToolTip("Run the pipeline again after each change to the graph or its inputs.");
    liveBox->setAccessibleName("Live updates");
    liveBox->setMinimumHeight(metrics::controlHeight);
    settings->addRow(liveBox);
    QWidget::setTabOrder(modeBox, threadBox);
    QWidget::setTabOrder(threadBox, liveBox);
    connectControls();
    sync();
}

void WorkspaceRunSettings::connectControls()
{
    QObject::connect(settingsButton, &QPushButton::clicked, &workspaceWidget,
                     [this]
                     {
                         if (!settingsButton->isChecked())
                         {
                             popup->hide();
                             return;
                         }
                         popup->adjustSize();
                         QPoint point{settingsButton->mapToGlobal(
                             QPoint(settingsButton->width() - popup->width(), settingsButton->height() + 4))};
                         const QRect available{settingsButton->screen()->availableGeometry()};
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
    modeBox->onChange(&QComboBox::currentIndexChanged, workspaceWidget,
                      [this](int index)
                      {
                          ExecutionOptions next{execution.options()};
                          next.mode = index == 1 ? ExecutionOptions::Parallel : ExecutionOptions::Sequential;
                          // Choosing Parallel with one thread would change nothing, so it starts with one per core.
                          if (index == 1 && next.maxThreads == 1)
                              next.maxThreads = qBound(1, QThread::idealThreadCount(), runThreadLimit);
                          execution.setOptions(next);
                      });
    threadBox->onChange(&QSpinBox::valueChanged, workspaceWidget,
                        [this](int count) { execution.setOptions({execution.options().mode, count}); });
    QObject::connect(liveBox, &QCheckBox::toggled, &workspaceWidget, [this](bool on) { execution.setLiveUpdates(on); });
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
    for (QObject* control : QList<QObject*>{liveBox, settingsButton})
        if (control)
            control->blockSignals(true);
}
} // namespace smartflow
