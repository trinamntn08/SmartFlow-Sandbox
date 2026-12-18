#include "workspaceBannerWidget.h"
#include "../workspaceState.h"

namespace smartflow
{
WorkspaceBannerWidget::WorkspaceBannerWidget(WorkspaceState& state, QWidget* parent) : QLabel(parent)
{
    setTextFormat(Qt::PlainText);
    setWordWrap(true);
    setObjectName("banner");
    setFrameShape(QFrame::StyledPanel);
    setBackgroundRole(QPalette::ToolTipBase);
    setForegroundRole(QPalette::ToolTipText);
    setAutoFillBackground(true);
    setMargin(8);
    hide();
    connectIssues(state);
}

void WorkspaceBannerWidget::connectIssues(WorkspaceState& state)
{
    connect(&state, &WorkspaceState::issueChanged, this, &WorkspaceBannerWidget::showIssue, Qt::DirectConnection);
    connect(&state, &WorkspaceState::recoveryIssueChanged, this, &WorkspaceBannerWidget::showRecoveryIssue,
            Qt::DirectConnection);
}

void WorkspaceBannerWidget::showIssue(const QString& message)
{
    currentIssue = message;
    refresh();
}

void WorkspaceBannerWidget::showRecoveryIssue(const QString& message)
{
    recoveryIssue = message;
    refresh();
}

void WorkspaceBannerWidget::refresh()
{
    QString message{currentIssue};
    if (!message.isEmpty() && !recoveryIssue.isEmpty())
        message += '\n';
    message += recoveryIssue;
    setText(message);
    setVisible(!message.isEmpty());
}
} // namespace smartflow
