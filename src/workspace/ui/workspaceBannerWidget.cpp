#include "workspaceBannerWidget.h"
#include "../workspaceState.h"
#include "displayText.h"
#include <QTextDocument>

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
    connect(&state, &WorkspaceState::issuesChanged, this, &WorkspaceBannerWidget::showIssues, Qt::DirectConnection);
    connect(&state, &WorkspaceState::recoveryIssueChanged, this, &WorkspaceBannerWidget::showRecoveryIssue,
            Qt::DirectConnection);
}

void WorkspaceBannerWidget::showIssues(const QStringList& issues)
{
    currentIssues = issues;
    refresh();
}

void WorkspaceBannerWidget::showRecoveryIssue(const QString& message)
{
    recoveryIssue = message;
    refresh();
}

void WorkspaceBannerWidget::refresh()
{
    QString summary{issueSummary(currentIssues)};
    QString full{currentIssues.join('\n')};
    if (!recoveryIssue.isEmpty())
    {
        if (!summary.isEmpty())
            summary += '\n';
        if (!full.isEmpty())
            full += '\n';
        summary += recoveryIssue;
        full += recoveryIssue;
    }
    setText(summary);
    setToolTip(full.isEmpty() ? QString{} : Qt::convertFromPlainText(full, Qt::WhiteSpaceNormal));
    setAccessibleDescription(full);
    setVisible(!full.isEmpty());
}
} // namespace smartflow
