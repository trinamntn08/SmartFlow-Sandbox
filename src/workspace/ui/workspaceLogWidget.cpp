#include "workspaceLogWidget.h"
#include "../workspaceHelpers.h"
#include "../workspaceState.h"
#include "layoutMetrics.h"
#include "widgetHelpers.h"
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QFileDialog>
#include <QHeaderView>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QSaveFile>
#include <QSet>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSortFilterProxyModel>
#include <QSplitter>
#include <QStyle>
#include <QTableView>
#include <QToolButton>
#include <limits>

namespace smartflow
{
/// @brief Filter by the original entry, including details that are too long for the table.
class LogFilter final : public QSortFilterProxyModel
{
  public:
    explicit LogFilter(WorkspaceLog& source, QObject* parent) : QSortFilterProxyModel(parent), log(source)
    {
        setSourceModel(&log);
    }

    const LogEntry& at(const QModelIndex& index) const
    {
        return log.entry(mapToSource(index).row());
    }

    void refresh()
    {
        invalidateFilter();
    }

    QString level;
    QString category;
    QString query;
    QString runId;
    QString selected;
    bool bySelection{false};
    quint64 through{std::numeric_limits<quint64>::max()};

  private:
    bool filterAcceptsRow(int row, const QModelIndex&) const override
    {
        const LogEntry& item{log.entry(row)};
        if (item.sequence > through || (!level.isEmpty() && item.level != level) ||
            (!category.isEmpty() && item.category != category) || (!runId.isEmpty() && item.runId != runId))
            return false;
        if (bySelection && (selected.isEmpty() || (selected != item.nodeId && selected != item.instanceId)))
            return false;
        return query.isEmpty() || item.message.contains(query, Qt::CaseInsensitive) ||
               item.details.contains(query, Qt::CaseInsensitive) || item.nodeId.contains(query, Qt::CaseInsensitive) ||
               item.instanceId.contains(query, Qt::CaseInsensitive) ||
               item.graphId.contains(query, Qt::CaseInsensitive) || item.runId.contains(query, Qt::CaseInsensitive);
    }

    WorkspaceLog& log;
};

static QString entryText(const LogEntry& item)
{
    QStringList fields{item.timestamp.toLocalTime().toString(Qt::ISODateWithMs), item.level, item.category};
    if (!item.graphId.isEmpty())
        fields << "Graph " + item.graphId;
    if (!item.nodeId.isEmpty())
        fields << "Node " + item.nodeId;
    if (!item.instanceId.isEmpty())
        fields << "Instance " + item.instanceId;
    QString result{fields.join(" · ")};
    if (!item.runId.isEmpty())
        result += "\nRun " + item.runId;
    result += '\n' + item.message;
    if (!item.details.isEmpty() && item.details != item.message)
        result += '\n' + item.details;
    return result;
}

static QToolButton* logAction(QHBoxLayout* bar, const QString& name, const QString& title, const QString& hint,
                              bool checkable = false)
{
    auto button{new QToolButton};
    button->setObjectName("log" + name);
    button->setText(title);
    button->setAccessibleName(title);
    button->setToolTip(hint);
    button->setCheckable(checkable);
    button->setFocusPolicy(Qt::StrongFocus);
    bar->addWidget(button);
    return button;
}

static QComboBox* logChoices(QHBoxLayout* bar, const QString& name, const QString& title, const QStringList& choices)
{
    auto box{new QComboBox};
    box->setObjectName("log" + name);
    box->setAccessibleName("Log " + name.toLower());
    box->addItem(title);
    for (const QString& choice : choices)
        box->addItem(choice, choice);
    bar->addWidget(box);
    return box;
}

WorkspaceLogWidget::WorkspaceLogWidget(WorkspaceState& state, QPushButton& toggle, QSplitter& split) : state(state)
{
    setObjectName("logPanel");
    setAccessibleName("Workspace log");
    setFrameShape(QFrame::StyledPanel);
    QVBoxLayout* layout{widget_helpers::column(this)};
    QHBoxLayout* actions{widget_helpers::panelHeader(layout)};
    actions->setSpacing(metrics::controlSpacing);
    auto title{new QLabel("Log")};
    widget_helpers::emphasize(*title);
    actions->addWidget(title);
    summary = widget_helpers::plainLabel({});
    summary->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    actions->addWidget(summary, 1);
    follow = logAction(actions, "Follow", "Follow", "Scroll to the newest matching entry", true);
    follow->setChecked(true);
    pause = logAction(actions, "Pause", "Pause", "Pause the display while recording continues", true);
    details = logAction(actions, "Details", "Details", "Show the selected entry and its full diagnostic", true);
    actions->addSpacing(metrics::controlSpacing);
    copy = logAction(actions, "Copy", "Copy", "Copy the selected entry with its details");
    save = logAction(actions, "Export", "Export…", "Save the displayed entries with details as UTF-8 text");
    clear = logAction(actions, "Clear", "Clear", "Clear all log entries, including those hidden by filters");
    actions->addSpacing(metrics::controlSpacing);
    QToolButton* close{logAction(actions, "Close", "Close log", "Close log")};
    close->setIcon(style()->standardIcon(QStyle::SP_TitleBarCloseButton, nullptr, close));

    QHBoxLayout* filters{widget_helpers::bar(layout)};
    search = new QLineEdit;
    search->setObjectName("logSearch");
    search->setAccessibleName("Search log");
    search->setPlaceholderText("Search messages, details and IDs");
    search->setClearButtonEnabled(true);
    filters->addWidget(search, 1);
    level = logChoices(filters, "Level", "All levels", {"Info", "Warning", "Error"});
    category = logChoices(filters, "Category", "All categories", {"Run", "Step", "Workspace", "Recovery"});
    run = logChoices(filters, "Run", "All runs", {});
    run->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    run->setMinimumContentsLength(16);
    selection = new QCheckBox("Selected node");
    selection->setObjectName("logSelection");
    selection->setAccessibleName("Selected node");
    selection->setToolTip("Show only entries for the selected node, including steps in a component");
    filters->addWidget(selection);

    auto body{new QSplitter(Qt::Horizontal)};
    body->setChildrenCollapsible(false);
    layout->addWidget(body, 1);
    rows = new LogFilter(state.log, this);
    table = new QTableView;
    table->setObjectName("logRows");
    table->setAccessibleName("Log entries");
    table->setAccessibleDescription("In Build mode, press Enter to select the row's node.");
    table->setModel(rows);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setShowGrid(false);
    table->setAlternatingRowColors(true);
    table->setWordWrap(false);
    table->setTabKeyNavigation(false);
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(table->fontMetrics().height() + 6);
    table->horizontalHeader()->setStretchLastSection(true);
    table->setColumnWidth(0, widget_helpers::columnWidth(*table, "00:00:00.000"));
    table->setColumnWidth(1, widget_helpers::columnWidth(*table, "Warning"));
    table->setColumnWidth(2, widget_helpers::columnWidth(*table, "Workspace"));
    table->setColumnWidth(3, widget_helpers::columnWidth(*table, "component.step"));
    body->addWidget(table);
    text = new QPlainTextEdit;
    text->setObjectName("logText");
    text->setAccessibleName("Log entry details");
    text->setReadOnly(true);
    text->setPlaceholderText("Select a log entry to view its details.");
    body->addWidget(text);
    body->setStretchFactor(0, 3);
    body->setStretchFactor(1, 2);
    text->hide();

    split.addWidget(this);
    hide();
    connectControls(toggle, *close);
    connectModel();
    refreshRows();
    refreshDetails();
}

void WorkspaceLogWidget::showEvent(QShowEvent* event)
{
    QFrame::showEvent(event);
    // The host can hide and restore a workspace without toggling its Log button.
    refreshRuns();
    refreshRows();
}

void WorkspaceLogWidget::connectControls(QPushButton& toggle, QToolButton& close)
{
    connect(&toggle, &QPushButton::toggled, this,
            [this, &toggle](bool visible)
            {
                setVisible(visible);
                if (visible)
                    search->setFocus(Qt::ShortcutFocusReason);
                else
                    toggle.setFocus(Qt::ShortcutFocusReason);
            });
    connect(&close, &QToolButton::clicked, &toggle, &QPushButton::toggle);
    connect(search, &QLineEdit::textChanged, this, &WorkspaceLogWidget::refreshFilter);
    for (QComboBox* choice : {level, category, run})
        connect(choice, &QComboBox::currentIndexChanged, this, &WorkspaceLogWidget::refreshFilter);
    connect(selection, &QCheckBox::toggled, this, &WorkspaceLogWidget::refreshFilter);
    connect(follow, &QToolButton::toggled, this, &WorkspaceLogWidget::refreshRows);
    connect(pause, &QToolButton::toggled, this,
            [this](bool paused)
            {
                // A sequence cutoff lets the store continue receiving and evicting entries.
                const int count{state.log.rowCount()};
                if (paused)
                    rows->through = count ? state.log.entry(count - 1).sequence : 0;
                else
                    rows->through = std::numeric_limits<quint64>::max();
                pause->setText(paused ? "Resume" : "Pause");
                pause->setAccessibleName(pause->text());
                pause->setToolTip(paused ? "Show all retained entries" : "Pause the display while recording continues");
                refreshRuns();
                refreshFilter();
            });
    connect(details, &QToolButton::toggled, this,
            [this](bool visible)
            {
                text->setVisible(visible);
                if (visible && !table->selectionModel()->hasSelection() && rows->rowCount())
                    table->selectRow(rows->rowCount() - 1);
                refreshDetails();
            });
    connect(clear, &QToolButton::clicked, &state.log, &WorkspaceLog::clear);
    connect(copy, &QToolButton::clicked, this, &WorkspaceLogWidget::copyEntry);
    connect(save, &QToolButton::clicked, this, &WorkspaceLogWidget::exportRows);
    auto shortcut{new QShortcut(QKeySequence::Copy, table)};
    shortcut->setContext(Qt::WidgetShortcut);
    connect(shortcut, &QShortcut::activated, this, &WorkspaceLogWidget::copyEntry);
    connect(table, &QTableView::activated, this, &WorkspaceLogWidget::activateNode);
    connect(table->selectionModel(), &QItemSelectionModel::selectionChanged, this, &WorkspaceLogWidget::refreshDetails);
}

void WorkspaceLogWidget::connectModel()
{
    // The start entry receives its run ID on the first worker update. Clearing or
    // evicting entries can also remove the selected row or the selected run.
    const auto refresh{[this]
                       {
                           refreshRuns();
                           refreshRows();
                           refreshDetails();
                       }};
    connect(&state.log, &QAbstractItemModel::modelReset, this, refresh);
    connect(&state.log, &QAbstractItemModel::dataChanged, this, refresh);
    connect(&state.log, &QAbstractItemModel::rowsRemoved, this, refresh);
    connect(&state.log, &QAbstractItemModel::rowsInserted, this,
            [this](const QModelIndex&, int, int last)
            {
                const QString& id{state.log.entry(last).runId};
                if (!pause->isChecked() && !id.isEmpty() && run->itemData(1) != id)
                    refreshRuns();
                refreshRows();
            });
}

void WorkspaceLogWidget::refreshRuns()
{
    if (!isVisible() && state.log.rowCount())
        return;
    const QVariant previous{run->currentData()};
    const QSignalBlocker quiet{run};
    // New runs arrive at the front. Remove only runs that fell out of history.
    int index{1};
    QSet<QString> seen;
    for (int i{state.log.rowCount() - 1}; i >= 0; --i)
    {
        const LogEntry& item{state.log.entry(i)};
        if (item.sequence > rows->through || item.runId.isEmpty() || seen.contains(item.runId))
            continue;
        seen.insert(item.runId);
        if (run->itemData(index) != item.runId)
            run->insertItem(index, item.timestamp.toLocalTime().toString("HH:mm:ss") + " · " + item.runId.left(8),
                            item.runId);
        ++index;
    }
    while (run->count() > index)
        run->removeItem(run->count() - 1);
    if (run->currentData() != previous)
    {
        run->setCurrentIndex(0);
        refreshFilter();
    }
}

void WorkspaceLogWidget::refreshSelection()
{
    if (selection->isChecked())
        refreshFilter();
}

void WorkspaceLogWidget::refreshFilter()
{
    rows->query = search->text();
    rows->level = level->currentData().toString();
    rows->category = category->currentData().toString();
    rows->runId = run->currentData().toString();
    rows->bySelection = selection->isChecked();
    if (rows->bySelection)
        rows->selected = state.selectedNode();
    rows->refresh();
    refreshRows();
    refreshDetails();
}

void WorkspaceLogWidget::refreshRows()
{
    const int visible{rows->rowCount()};
    const int total{state.log.rowCount()};
    if (pause->isChecked())
        summary->setText(QString("Paused · %1 of %2 entries").arg(visible).arg(total));
    else if (!visible)
        summary->setText(total ? "No matching entries" : "No entries yet");
    else if (visible == total)
        summary->setText(total == 1 ? "1 entry" : QString("%1 entries").arg(total));
    else
        summary->setText(QString("%1 of %2 entries").arg(visible).arg(total));
    clear->setEnabled(total > 0);
    save->setEnabled(visible > 0);
    if (isVisible() && follow->isChecked() && !pause->isChecked())
        table->scrollToBottom();
}

void WorkspaceLogWidget::refreshDetails()
{
    const QModelIndex current{table->currentIndex()};
    const bool selected{table->selectionModel()->isSelected(current)};
    copy->setEnabled(selected);
    if (selected && details->isChecked())
        text->setPlainText(entryText(rows->at(current)));
    else
        text->clear();
}

void WorkspaceLogWidget::activateNode(const QModelIndex& index)
{
    if (!index.isValid() || state.useMode())
        return;
    const LogEntry& item{rows->at(index)};
    const QString target{item.instanceId.isEmpty() ? item.nodeId : item.instanceId};
    const Object graph{state.activeGraph()};
    const Object node{findNode(graph, target)};
    if (item.graphId != graph.value("id").toString() || target.isEmpty() || node.isEmpty() ||
        (!item.instanceId.isEmpty() && !isInstance(node)) || !ambiguousNodeIssue(graph, {target}).isEmpty())
        return;
    // A direct selection receiver can close this workspace.
    state.editing.requestSelection(target);
}

void WorkspaceLogWidget::copyEntry()
{
    const QModelIndex current{table->currentIndex()};
    if (table->selectionModel()->isSelected(current))
        QApplication::clipboard()->setText(entryText(rows->at(current)));
}

void WorkspaceLogWidget::exportRows()
{
    // Capture only the rows visible at the time of the request, even if a run continues in the dialog.
    QByteArray contents;
    for (int row{0}; row < rows->rowCount(); ++row)
    {
        contents += entryText(rows->at(rows->index(row, 0))).toUtf8();
        contents += "\n\n";
    }
    const QPointer<WorkspaceLogWidget> owner{this};
    const QString path{QFileDialog::getSaveFileName(this, "Export log", "log.txt", "Text (*.txt)")};
    if (!owner || path.isEmpty())
        return;
    QSaveFile file{path};
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size() || !file.commit())
        state.showIssue("Could not export log. " + file.errorString());
}

void WorkspaceLogWidget::silence()
{
    // The state and source model go away before the Qt child widgets.
    disconnect(&state.log, nullptr, this, nullptr);
    rows->setSourceModel(nullptr);
}
} // namespace smartflow
