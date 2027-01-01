#include "logPanelWidget.h"
#include "logModel.h"
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QSaveFile>
#include <QShortcut>
#include <QSortFilterProxyModel>
#include <QSplitter>
#include <QStyle>
#include <QTableView>
#include <QToolButton>
#include <functional>
#include <limits>
#include <utility>

namespace smartflow::log
{
static constexpr int tightSpacing{4};
static constexpr int controlSpacing{6};
static constexpr int edgeSpacing{8};

/// @brief Filter by the original event, including details that are too long for the table.
class LogFilter final : public QSortFilterProxyModel
{
  public:
    LogFilter(LogModel& log, std::function<bool(const Event&)> accepts, QObject* parent)
        : QSortFilterProxyModel{parent}, accepts{std::move(accepts)}
    {
        setSourceModel(&log);
    }

    // Null after the panel let go of the model.
    const LogModel* log() const
    {
        return static_cast<const LogModel*>(sourceModel());
    }

    const Event& at(const QModelIndex& index) const
    {
        return log()->eventAt(mapToSource(index).row());
    }

    void refresh()
    {
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
        beginFilterChange();
        endFilterChange(Direction::Rows);
#else
        invalidateFilter();
#endif
    }

    QString level;
    QString category;
    QString query;
    quint64 through{std::numeric_limits<quint64>::max()};

  private:
    bool filterAcceptsRow(int row, const QModelIndex&) const override
    {
        const Event& event{log()->eventAt(row)};
        return event.sequence <= through && (level.isEmpty() || levelTitle(event.level) == level) &&
               (category.isEmpty() || event.category == category) && accepts(event) &&
               (query.isEmpty() || hasQuery(event));
    }

    bool hasQuery(const Event& event) const
    {
        if (event.message.contains(query, Qt::CaseInsensitive) || event.details.contains(query, Qt::CaseInsensitive))
            return true;
        for (const QJsonValue value : event.fields)
            if (value.toVariant().toString().contains(query, Qt::CaseInsensitive))
                return true;
        return false;
    }

    std::function<bool(const Event&)> accepts;
};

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

static void fitColumn(QTableView& table, int column, const QStringList& texts)
{
    int width{0};
    for (const QString& text : texts)
        width = qMax(width, table.fontMetrics().horizontalAdvance(text));
    table.setColumnWidth(column, width + 18);
}

LogPanelWidget::LogPanelWidget(LogModel& model, const QList<Level>& levels, const QStringList& categories,
                               QWidget* parent)
    : QFrame{parent}
{
    setObjectName("logPanel");
    setAccessibleName("Log");
    setFrameShape(QFrame::StyledPanel);
    auto layout{new QVBoxLayout(this)};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto header{new QWidget};
    header->setObjectName("panelHeader");
    layout->addWidget(header);
    auto actions{new QHBoxLayout(header)};
    actions->setContentsMargins(edgeSpacing, tightSpacing, edgeSpacing, tightSpacing);
    actions->setSpacing(controlSpacing);
    auto title{new QLabel("Log")};
    QFont bold;
    bold.setWeight(QFont::DemiBold);
    title->setFont(bold);
    actions->addWidget(title);
    summary = new QLabel;
    summary->setTextFormat(Qt::PlainText);
    summary->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    actions->addWidget(summary, 1);
    follow = logAction(actions, "Follow", "Follow", "Scroll to the newest matching entry", true);
    follow->setChecked(true);
    pause = logAction(actions, "Pause", "Pause", "Pause the display while recording continues", true);
    details = logAction(actions, "Details", "Details", "Show the selected entry and its full diagnostic", true);
    actions->addSpacing(controlSpacing);
    copy = logAction(actions, "Copy", "Copy", "Copy the selected entry with its details");
    save = logAction(actions, "Export", "Export…", "Save the displayed entries with details as UTF-8 text");
    clear = logAction(actions, "Clear", "Clear", "Clear all log entries, including those hidden by filters");
    actions->addSpacing(controlSpacing);
    QToolButton* close{logAction(actions, "Close", "Close log", "Close log")};
    close->setIcon(style()->standardIcon(QStyle::SP_TitleBarCloseButton, nullptr, close));

    filters = new QHBoxLayout;
    filters->setContentsMargins(edgeSpacing, controlSpacing, edgeSpacing, controlSpacing);
    filters->setSpacing(controlSpacing);
    layout->addLayout(filters);
    search = new QLineEdit;
    search->setObjectName("logSearch");
    search->setAccessibleName("Search log");
    search->setPlaceholderText("Search messages, details and IDs");
    search->setClearButtonEnabled(true);
    filters->addWidget(search, 1);
    QStringList levelTitles;
    for (const Level choice : levels)
        levelTitles << levelTitle(choice);
    level = logChoices(filters, "Level", "All levels", levelTitles);
    category = logChoices(filters, "Category", "All categories", categories);

    auto body{new QSplitter(Qt::Horizontal)};
    body->setChildrenCollapsible(false);
    layout->addWidget(body, 1);
    // Qt selects the neighbour of a selected row that leaves the history, and would also scroll to it. The filter
    // removes its row during the same signal, so this has to be connected before the filter.
    connect(&model, &LogModel::rowsAboutToBeRemoved, this, [this] { table->setAutoScroll(false); });
    rows = new LogFilter{model, [this](const Event& event) { return accepts(event); }, this};
    table = new QTableView;
    table->setObjectName("logRows");
    table->setAccessibleName("Log entries");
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
    fitColumn(*table, 0, {"00:00:00.000"});
    fitColumn(*table, 1, {"Warning"});
    fitColumn(*table, 2, QStringList{"Category"} + categories);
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

    connectControls(model, *close);
    connectModel(model);
    refreshRows();
    refreshDetails();
}

void LogPanelWidget::connectControls(LogModel& model, QToolButton& close)
{
    connect(&close, &QToolButton::clicked, this, &LogPanelWidget::closeRequested);
    connect(search, &QLineEdit::textChanged, this, &LogPanelWidget::refreshFilter);
    for (QComboBox* choice : {level, category})
        connect(choice, &QComboBox::currentIndexChanged, this, &LogPanelWidget::refreshFilter);
    connect(follow, &QToolButton::toggled, this, &LogPanelWidget::followRows);
    connect(pause, &QToolButton::toggled, this,
            [this](bool paused)
            {
                // A sequence cutoff lets the model continue receiving and evicting entries.
                const LogModel* log{rows->log()};
                const int count{log ? log->rowCount() : 0};
                if (paused)
                    rows->through = count ? log->eventAt(count - 1).sequence : 0;
                else
                    rows->through = std::numeric_limits<quint64>::max();
                pause->setText(paused ? "Resume" : "Pause");
                pause->setAccessibleName(pause->text());
                pause->setToolTip(paused ? "Show all retained entries" : "Pause the display while recording continues");
                updateChoices();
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
    connect(clear, &QToolButton::clicked, &model, &LogModel::clear);
    connect(copy, &QToolButton::clicked, this, &LogPanelWidget::copyEntry);
    connect(save, &QToolButton::clicked, this, &LogPanelWidget::exportRows);
    auto shortcut{new QShortcut(QKeySequence::Copy, table)};
    shortcut->setContext(Qt::WidgetShortcut);
    connect(shortcut, &QShortcut::activated, this, &LogPanelWidget::copyEntry);
    connect(table, &QTableView::activated, this,
            [this](const QModelIndex& index)
            {
                // After a double click the row can be gone, when a slot on doubleClicked() removed it.
                if (index.isValid())
                    emit entryActivated(rows->mapToSource(index).row());
            });
    connect(table->selectionModel(), &QItemSelectionModel::selectionChanged, this, &LogPanelWidget::refreshDetails);
    connect(rows, &LogFilter::rowsInserted, this, [this] { hasNewRows = true; });
}

void LogPanelWidget::connectModel(LogModel& model)
{
    // A changed entry can match a filter it did not match before. Clearing or evicting entries can also remove the
    // selected row or a choice of a filter.
    const auto refresh{[this]
                       {
                           updateChoices();
                           refreshRows();
                           refreshDetails();
                       }};
    connect(&model, &LogModel::modelReset, this, refresh);
    connect(&model, &LogModel::dataChanged, this, refresh);
    connect(&model, &LogModel::rowsRemoved, this, [this] { table->setAutoScroll(true); });
    connect(&model, &LogModel::rowsRemoved, this, refresh);
    connect(&model, &LogModel::rowsInserted, this,
            [this]
            {
                updateChoices();
                refreshRows();
            });
    connect(&model, &LogModel::destroyed, this,
            [this]
            {
                rows->setSourceModel(nullptr);
                refreshRows();
                refreshDetails();
            });
}

void LogPanelWidget::silence()
{
    if (rows->log())
        disconnect(rows->log(), nullptr, this, nullptr);
    rows->setSourceModel(nullptr);
}

void LogPanelWidget::showEvent(QShowEvent* event)
{
    QFrame::showEvent(event);
    // The owner can hide and show the panel while entries arrive.
    updateChoices();
    refreshRows();
    followRows();
}

void LogPanelWidget::addFilter(QWidget& control)
{
    QWidget* previous{filters->itemAt(filters->count() - 1)->widget()};
    filters->addWidget(&control);
    // Tab and a screen reader follow the order on the screen, not the order of creation.
    setTabOrder(previous, &control);
    control.stackUnder(table->parentWidget());
}

bool LogPanelWidget::accepts(const Event&) const
{
    return true;
}

void LogPanelWidget::refreshChoices(const LogModel&) {}

void LogPanelWidget::updateChoices()
{
    if (rows->log())
        refreshChoices(*rows->log());
}

bool LogPanelWidget::isAfterPause(const Event& event) const
{
    return event.sequence > rows->through;
}

void LogPanelWidget::refreshFilter()
{
    rows->query = search->text();
    rows->level = level->currentData().toString();
    rows->category = category->currentData().toString();
    rows->refresh();
    refreshRows();
    followRows();
    refreshDetails();
}

void LogPanelWidget::refreshRows()
{
    const int visible{rows->rowCount()};
    const int total{rows->log() ? rows->log()->rowCount() : 0};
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
    if (std::exchange(hasNewRows, false))
        followRows();
}

void LogPanelWidget::followRows()
{
    if (isVisible() && follow->isChecked() && !pause->isChecked())
        table->scrollToBottom();
}

void LogPanelWidget::refreshDetails()
{
    const QModelIndex current{table->currentIndex()};
    const bool selected{table->selectionModel()->isSelected(current)};
    copy->setEnabled(selected);
    const QString next{selected && details->isChecked() ? entryText(rows->at(current)) : QString{}};
    if (shownDetails == next)
        return; // setting the same text again would lose the reader's place and selection
    shownDetails = next;
    text->setPlainText(next);
}

QString LogPanelWidget::entryText(const Event& event) const
{
    const QStringList heading{event.time.toLocalTime().toString(Qt::ISODateWithMs), levelTitle(event.level),
                              event.category};
    QString result{heading.join(" · ") + fieldsText(event) + '\n' + event.message};
    if (!event.details.isEmpty() && event.details != event.message)
        result += '\n' + event.details;
    return result;
}

QString LogPanelWidget::fieldsText(const Event& event) const
{
    QString result;
    for (auto field{event.fields.constBegin()}; field != event.fields.constEnd(); ++field)
        result += " · " + field.key() + ' ' + field.value().toVariant().toString();
    return result;
}

void LogPanelWidget::copyEntry()
{
    const QModelIndex current{table->currentIndex()};
    if (table->selectionModel()->isSelected(current))
        QApplication::clipboard()->setText(entryText(rows->at(current)));
}

void LogPanelWidget::exportRows()
{
    // Capture only the rows visible at the time of the request, even if entries arrive while the dialog is open.
    QByteArray contents;
    for (int row{0}; row < rows->rowCount(); ++row)
    {
        contents += entryText(rows->at(rows->index(row, 0))).toUtf8();
        contents += "\n\n";
    }
    const QPointer<LogPanelWidget> owner{this};
    const QString path{QFileDialog::getSaveFileName(this, "Export log", "log.txt", "Text (*.txt)")};
    if (!owner || path.isEmpty())
        return;
    QSaveFile file{path};
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size() || !file.commit())
        showExportError("Could not export log. " + file.errorString());
}

void LogPanelWidget::showExportError(const QString& message)
{
    QMessageBox::warning(this, "Export log", message);
}
} // namespace smartflow::log

// Keep the generated code with this object for the same Visual Studio workaround as logModel.cpp.
#include "moc_logPanelWidget.cpp"
