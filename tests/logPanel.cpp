#include <log/panel/logModel.h>
#include <log/panel/logPanelWidget.h>
#include <QtTest>
#include <QtWidgets>
#include <memory>

using smartflow::log::Event;
using smartflow::log::Level;
using smartflow::log::LogModel;

static Event entry(Level level, const QString& category, const QString& message, const QString& details = {},
                   const QJsonObject& fields = {})
{
    Event event;
    event.time = QDateTime{{2026, 1, 2}, {3, 4, 5, 6}, QTimeZone::UTC};
    event.level = level;
    event.category = category;
    event.message = message;
    event.details = details;
    event.fields = fields;
    return event;
}

static QList<Event> entries(int count)
{
    QList<Event> batch;
    for (int i{0}; i < count; ++i)
        batch.append(entry(Level::Info, "import", QString("Entry %1").arg(i)));
    return batch;
}

// Three entries of an app that imports files.
static QList<Event> importEntries()
{
    return {
        entry(Level::Info, "import", "Started", {}, {{"file", "prices.csv"}, {"row", 1}}),
        entry(Level::Warning, "network", "Slow answer", "The server took 9 s"),
        entry(Level::Error, "import", "Row skipped", "café 東京\n<b>no date</b>", {{"file", "days.csv"}, {"row", 42}})};
}

static QStringList messages(const QAbstractItemModel& rows)
{
    QStringList values;
    for (int row{0}; row < rows.rowCount(); ++row)
        values << rows.index(row, rows.columnCount() - 1).data().toString();
    return values;
}

static QStringList choices(const QComboBox& box)
{
    QStringList values;
    for (int i{0}; i < box.count(); ++i)
        values << box.itemText(i);
    return values;
}

/// @brief A plain panel with the levels and categories of the app above.
class AppPanel : public smartflow::log::LogPanelWidget
{
  public:
    explicit AppPanel(LogModel& model)
        : LogPanelWidget{model, {Level::Info, Level::Warning, Level::Error}, {"import", "network"}}
    {
        resize(900, 260);
    }

    template <class Control> Control& control(const char* name) const
    {
        Control* found{findChild<Control*>(name)};
        if (!found)
            qFatal("The panel has no %s", name);
        return *found;
    }

    QToolButton& button(const char* name) const
    {
        return control<QToolButton>(name);
    }

    QTableView& view() const
    {
        return control<QTableView>("logRows");
    }

    QStringList shown() const
    {
        return messages(*view().model());
    }

    bool says(const QString& words) const
    {
        for (const QLabel* label : findChildren<QLabel*>())
            if (label->text() == words)
                return true;
        return false;
    }
};

/// @brief Adds what this app needs: a filter for one file, its own wording and its own error message.
class ImportPanel final : public AppPanel
{
  public:
    explicit ImportPanel(LogModel& model) : AppPanel{model}
    {
        file->setObjectName("file");
        file->addItem("All files");
        addFilter(*file);
        connect(file, &QComboBox::currentIndexChanged, this, &ImportPanel::refreshFilter);
    }

    QComboBox* file{new QComboBox};
    QString exportError;

  private:
    bool accepts(const Event& event) const override
    {
        return file->currentIndex() == 0 || event.fields.value("file") == file->currentText();
    }

    void refreshChoices(const LogModel& log) override
    {
        for (int row{0}; row < log.rowCount(); ++row)
        {
            const Event& event{log.eventAt(row)};
            const auto name{event.fields.value("file").toString()};
            if (!name.isEmpty() && !isAfterPause(event) && file->findText(name) < 0)
                file->addItem(name);
        }
    }

    QString fieldsText(const Event& event) const override
    {
        return " from " + event.fields.value("file").toString();
    }

    void showExportError(const QString& message) override
    {
        exportError = message;
    }
};

class LogPanelTests : public QObject
{
    Q_OBJECT

    QTemporaryDir folder;

    // Answers the file dialog that the next action opens.
    static void chooseFile(const QString& path)
    {
        QTimer::singleShot(80,
                           [path]
                           {
                               auto dialog{qobject_cast<QFileDialog*>(QApplication::activeModalWidget())};
                               QVERIFY(dialog);
                               QLineEdit* field{dialog->findChild<QLineEdit*>("fileNameEdit")};
                               QVERIFY(field);
                               field->setText(path);
                               QTimer::singleShot(0, dialog, [dialog] { static_cast<QDialog*>(dialog)->accept(); });
                           });
    }

  private slots:

    void initTestCase()
    {
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    }

    void modelShowsEventsAsRows()
    {
        LogModel plain;
        LogModel model{nullptr, "Row", "row"};
        plain.append(importEntries());
        model.append(importEntries());
        const auto headers{[](const LogModel& log)
                           {
                               QStringList titles;
                               for (int i{0}; i < log.columnCount(); ++i)
                                   titles << log.headerData(i, Qt::Horizontal).toString();
                               return titles;
                           }};
        QCOMPARE(headers(plain), QStringList({"Time", "Level", "Category", "Message"}));
        QCOMPARE(headers(model), QStringList({"Time", "Level", "Category", "Row", "Message"}));
        QCOMPARE(messages(plain), QStringList({"Started", "Slow answer", "Row skipped"}));
        QCOMPARE(messages(model), messages(plain));

        const auto cell{[&](int column, int role = Qt::DisplayRole)
                        { return model.index(2, column).data(role).toString(); }};
        QCOMPARE(cell(0), model.eventAt(2).time.toLocalTime().toString("HH:mm:ss.zzz"));
        QCOMPARE(cell(1), "Error");
        QCOMPARE(cell(2), "import");
        QCOMPARE(cell(3), "42");
        QCOMPARE(model.index(1, 3).data().toString(), "");
        QCOMPARE(cell(4, Qt::AccessibleDescriptionRole), model.eventAt(2).details);
        QCOMPARE(cell(3, Qt::AccessibleDescriptionRole), "");
        QCOMPARE(model.rowCount(model.index(0, 0)), 0);
        QCOMPARE(model.columnCount(model.index(0, 0)), 0);
    }

    void everyLevelHasATitle()
    {
        QStringList titles;
        for (const Level level : {Level::Debug, Level::Info, Level::Warning, Level::Error, Level::Fatal})
            titles << smartflow::log::levelTitle(level);
        QCOMPARE(titles, QStringList({"Debug", "Info", "Warning", "Error", "Fatal"}));
    }

    void modelKeepsTheNewestRows()
    {
        LogModel model;
        QStringList signalsSeen;
        connect(&model, &LogModel::rowsRemoved, this, [&](const QModelIndex&, int first, int last)
                { signalsSeen << QString("removed %1-%2 of %3").arg(first).arg(last).arg(model.rowCount()); });
        connect(&model, &LogModel::rowsInserted, this, [&](const QModelIndex&, int first, int last)
                { signalsSeen << QString("inserted %1-%2 of %3").arg(first).arg(last).arg(model.rowCount()); });
        model.append({});
        QVERIFY(signalsSeen.isEmpty());
        model.append(entries(LogModel::rowLimit - 1));
        model.append({entry(Level::Info, "import", "Last but one"), entry(Level::Info, "import", "Last")});
        QCOMPARE(signalsSeen,
                 QStringList({"inserted 0-1998 of 1999", "removed 0-0 of 1998", "inserted 1998-1999 of 2000"}));
        QCOMPARE(model.eventAt(0).message, "Entry 1");
        QCOMPARE(model.eventAt(LogModel::rowLimit - 1).message, "Last");
        const quint64 newest{model.eventAt(LogModel::rowLimit - 1).sequence};
        QCOMPARE(model.eventAt(LogModel::rowLimit - 2).sequence, newest - 1);

        signalsSeen.clear();
        model.append(entries(LogModel::rowLimit + 5));
        QCOMPARE(signalsSeen, QStringList({"removed 0-1999 of 0", "inserted 0-1999 of 2000"}));
        QCOMPARE(model.eventAt(0).message, "Entry 5");
        QVERIFY(model.eventAt(0).sequence > newest);
    }

    void modelClearsOnce()
    {
        LogModel model;
        model.append(importEntries());
        QCOMPARE(model.rowCount(), 3);
        const quint64 newest{model.eventAt(2).sequence};
        QSignalSpy reset{&model, &LogModel::modelReset};
        QVERIFY(QMetaObject::invokeMethod(&model, "clear"));
        QCOMPARE(model.rowCount(), 0);
        model.clear();
        QCOMPARE(reset.size(), 1);
        model.append(importEntries());
        QVERIFY(model.eventAt(0).sequence > newest);
    }

    void receiverCanDeleteTheModel()
    {
        const QPointer<LogModel> model{new LogModel};
        model->append(entries(LogModel::rowLimit));
        connect(model, &LogModel::rowsRemoved, this, [&] { delete model.data(); });
        model->append(entries(1));
        QVERIFY(!model);
    }

    void panelSaysWhatItShows()
    {
        LogModel model;
        AppPanel panel{model};
        panel.show();
        QVERIFY(panel.says("No entries yet"));
        for (const char* name : {"logCopy", "logExport", "logClear"})
            QVERIFY2(!panel.button(name).isEnabled(), name);
        model.append({importEntries().first()});
        QVERIFY(panel.says("1 entry"));
        QVERIFY(panel.button("logExport").isEnabled() && panel.button("logClear").isEnabled());
        model.append({importEntries().last()});
        QVERIFY(panel.says("2 entries"));
        panel.control<QLineEdit>("logSearch").setText("Row skipped");
        QVERIFY(panel.says("1 of 2 entries"));
        panel.control<QLineEdit>("logSearch").setText("absent");
        QVERIFY(panel.says("No matching entries"));
        QVERIFY(!panel.button("logExport").isEnabled() && panel.button("logClear").isEnabled());
        panel.button("logClear").click();
        QCOMPARE(model.rowCount(), 0);
        QVERIFY(panel.says("No entries yet"));
    }

    void searchReadsMessagesDetailsAndFields()
    {
        LogModel model;
        AppPanel panel{model};
        model.append(importEntries());
        const auto found{[&](const QString& query)
                         {
                             panel.control<QLineEdit>("logSearch").setText(query);
                             return panel.shown();
                         }};
        QCOMPARE(found("SLOW"), QStringList{"Slow answer"});
        QCOMPARE(found("CAFÉ 東京"), QStringList{"Row skipped"});
        QCOMPARE(found("PRICES"), QStringList{"Started"});
        QCOMPARE(found("42"), QStringList{"Row skipped"});
        QCOMPARE(found("nothing like this"), QStringList{});
        QCOMPARE(found("").size(), 3);
    }

    void filtersByLevelAndCategory()
    {
        LogModel model;
        AppPanel panel{model};
        model.append(importEntries());
        QComboBox& level{panel.control<QComboBox>("logLevel")};
        QComboBox& category{panel.control<QComboBox>("logCategory")};
        QCOMPARE(choices(level), QStringList({"All levels", "Info", "Warning", "Error"}));
        QCOMPARE(choices(category), QStringList({"All categories", "import", "network"}));
        category.setCurrentText("import");
        QCOMPARE(panel.shown(), QStringList({"Started", "Row skipped"}));
        level.setCurrentText("Error");
        QCOMPARE(panel.shown(), QStringList{"Row skipped"});
        model.append(importEntries());
        QCOMPARE(panel.shown(), QStringList({"Row skipped", "Row skipped"}));
        category.setCurrentIndex(0);
        level.setCurrentText("Warning");
        QCOMPARE(panel.shown(), QStringList({"Slow answer", "Slow answer"}));
        level.setCurrentIndex(0);
        QCOMPARE(panel.shown().size(), 6);
    }

    void subclassAddsAFilter()
    {
        LogModel model{nullptr, "File", "file"};
        ImportPanel panel{model};
        panel.show();
        model.append(importEntries());
        QCOMPARE(choices(*panel.file), QStringList({"All files", "prices.csv", "days.csv"}));
        panel.file->setCurrentText("days.csv");
        QCOMPARE(panel.shown(), QStringList{"Row skipped"});
        panel.control<QComboBox>("logLevel").setCurrentText("Info");
        QCOMPARE(panel.shown(), QStringList{});
        panel.control<QComboBox>("logLevel").setCurrentIndex(0);

        panel.button("logPause").click();
        model.append({entry(Level::Info, "import", "Started", {}, {{"file", "names.csv"}})});
        QCOMPARE(panel.file->count(), 3);
        panel.button("logPause").click();
        QCOMPARE(panel.file->count(), 4);

        // The control takes its place on the screen, for the Tab key and for screen readers.
        const QComboBox& category{panel.control<QComboBox>("logCategory")};
        QVERIFY(panel.file->x() > category.x() &&
                panel.file->geometry().center().y() == category.geometry().center().y());
        QCOMPARE(category.nextInFocusChain(), panel.file);
        QStringList parts;
        for (const QWidget* part : panel.findChildren<QWidget*>(Qt::FindDirectChildrenOnly))
            parts << part->objectName();
        QCOMPARE(parts, QStringList({"panelHeader", "logSearch", "logLevel", "logCategory", "file", ""}));
    }

    void pauseKeepsTheDisplay()
    {
        LogModel model;
        AppPanel panel{model};
        panel.show();
        QToolButton& pause{panel.button("logPause")};
        model.append(entries(3));
        pause.click();
        QCOMPARE(pause.text(), "Resume");
        QCOMPARE(pause.accessibleName(), "Resume");
        QVERIFY(panel.says("Paused · 3 of 3 entries"));
        model.append(entries(2));
        QCOMPARE(panel.shown().size(), 3);
        QVERIFY(panel.says("Paused · 3 of 5 entries"));
        model.append(entries(LogModel::rowLimit));
        QVERIFY(panel.says("Paused · 0 of 2000 entries"));
        pause.click();
        QCOMPARE(pause.text(), "Pause");
        QVERIFY(panel.says("2000 entries"));

        model.clear();
        pause.click();
        model.append(entries(1));
        QVERIFY(panel.says("Paused · 0 of 1 entries"));
        pause.click();
        QVERIFY(panel.says("1 entry"));
    }

    void followScrollsToTheNewestRow()
    {
        LogModel model;
        AppPanel panel{model};
        panel.show();
        QToolButton& follow{panel.button("logFollow")};
        const QScrollBar& bar{*panel.view().verticalScrollBar()};
        QVERIFY(follow.isChecked());
        model.append(entries(50));
        QTRY_VERIFY(bar.maximum() > 0);
        QTRY_COMPARE(bar.value(), bar.maximum());
        follow.click();
        const int before{bar.maximum()};
        model.append(entries(50));
        QTRY_VERIFY(bar.maximum() > before);
        QCOMPARE(bar.value(), before);
        follow.click();
        QTRY_COMPARE(bar.value(), bar.maximum());
        panel.hide();
        model.append(entries(50));
        panel.show();
        QTRY_VERIFY(bar.maximum() > before + 50);
        QTRY_COMPARE(bar.value(), bar.maximum());
    }

    void followMovesOnlyForANewVisibleRow_data()
    {
        QTest::addColumn<int>("count");
        QTest::newRow("history with room") << 100;
        QTest::newRow("full history") << LogModel::rowLimit; // each new entry removes the oldest one
    }

    void followMovesOnlyForANewVisibleRow()
    {
        QFETCH(int, count);

        class ChangingModel final : public LogModel
        {
          public:
            void changeLast(const QString& category)
            {
                const int row{rowCount() - 1};
                changeEvent(row).category = category;
                emit dataChanged(index(row, 0), index(row, columnCount() - 1));
            }
        };

        ChangingModel model;
        AppPanel panel{model};
        panel.show();
        model.append(entries(count));
        QScrollBar& bar{*panel.view().verticalScrollBar()};
        QTRY_VERIFY(bar.maximum() > 50);
        bar.setValue(20);
        panel.control<QComboBox>("logCategory").setCurrentText("import");
        QCOMPARE(bar.value(), bar.maximum());

        bar.setValue(20);
        model.append({entry(Level::Info, "network", "Hidden by the filter")});
        QCOMPARE(bar.value(), 20);
        model.append({entry(Level::Info, "import", "Visible")});
        QCOMPARE(bar.value(), bar.maximum());

        // A change can make a hidden entry visible too.
        model.append({entry(Level::Info, "network", "Hidden by the filter")});
        bar.setValue(20);
        model.changeLast("other");
        QCOMPARE(bar.value(), 20);
        model.changeLast("import");
        QCOMPARE(bar.value(), bar.maximum());
    }

    void rowsThatLeaveDoNotMoveTheView_data()
    {
        QTest::addColumn<QString>("button");
        QTest::newRow("Follow on") << QString{};
        QTest::newRow("Follow off") << "logFollow";
        QTest::newRow("paused") << "logPause";
    }

    void rowsThatLeaveDoNotMoveTheView()
    {
        QFETCH(QString, button);
        LogModel model;
        AppPanel panel{model};
        panel.show();
        model.append(entries(LogModel::rowLimit));
        panel.control<QComboBox>("logCategory").setCurrentText("import");
        if (!button.isEmpty())
            panel.button(qPrintable(button)).click();
        QScrollBar& bar{*panel.view().verticalScrollBar()};
        QTRY_VERIFY(bar.maximum() > 1000);

        // Each new entry removes the selected row, and Qt selects its neighbour.
        const QList<Event> hidden{entry(Level::Info, "network", "Hidden by the filter")};
        panel.view().selectRow(0);
        bar.setValue(bar.maximum());
        model.append(hidden);
        QCoreApplication::processEvents();
        QCOMPARE(bar.value(), bar.maximum());
        bar.setValue(20);
        model.append(hidden);
        QCoreApplication::processEvents();
        QCOMPARE(bar.value(), 20);
        QCOMPARE(panel.view().currentIndex().row(), 0);
        QCOMPARE(panel.shown().first(), "Entry 2");

        // Selecting another row still scrolls to it.
        panel.view().selectRow(1500);
        QVERIFY(bar.value() > 1000);
    }

    void detailsShowTheSelectedEntry()
    {
        LogModel model;
        AppPanel panel{model};
        ImportPanel other{model};
        panel.show();
        QPlainTextEdit& text{panel.control<QPlainTextEdit>("logText")};
        QVERIFY(!text.isVisible() && text.isReadOnly());
        panel.button("logDetails").click();
        QVERIFY(text.isVisible() && text.toPlainText().isEmpty() && !text.placeholderText().isEmpty());
        panel.button("logDetails").click();
        model.append(importEntries());
        panel.button("logDetails").click();
        const auto time{model.eventAt(0).time.toLocalTime().toString(Qt::ISODateWithMs)};
        // Without a selection it takes the newest row.
        QCOMPARE(text.toPlainText(),
                 time + " · Error · import · file days.csv · row 42\nRow skipped\ncafé 東京\n<b>no date</b>");
        panel.view().selectRow(1);
        QCOMPARE(text.toPlainText(), time + " · Warning · network\nSlow answer\nThe server took 9 s");

        other.view().selectRow(0);
        other.button("logDetails").click();
        QCOMPARE(other.control<QPlainTextEdit>("logText").toPlainText(),
                 time + " · Info · import from prices.csv\nStarted");

        model.append(entries(LogModel::rowLimit));
        QVERIFY(text.toPlainText().isEmpty() && !panel.button("logCopy").isEnabled());
    }

    void detailsKeepTheirPlaceWhileTheEntryStays()
    {
        QStringList lines;
        for (int i{0}; i < 200; ++i)
            lines << QString("line %1\u00a0end").arg(i);
        LogModel model;
        AppPanel panel{model};
        panel.show();
        model.append(entries(LogModel::rowLimit - 1));
        model.append({entry(Level::Error, "import", "Failed", lines.join('\n'))});
        panel.view().selectRow(model.rowCount() - 1);
        panel.button("logDetails").click();
        QPlainTextEdit& text{panel.control<QPlainTextEdit>("logText")};
        text.setTextCursor(text.document()->find("line 100"));
        text.verticalScrollBar()->setValue(95);
        for (const bool paused : {false, true})
        {
            panel.button("logPause").setChecked(paused);
            model.append(entries(3)); // the three oldest ones leave
            QCOMPARE(text.textCursor().selectedText(), "line 100");
            QCOMPARE(text.verticalScrollBar()->value(), 95);
        }

        panel.view().selectRow(0);
        QVERIFY(text.toPlainText().endsWith("\nEntry 6"));
        QVERIFY(!text.textCursor().hasSelection());
    }

    void copiesTheSelectedEntry()
    {
        LogModel model;
        AppPanel panel{model};
        panel.show();
        model.append(importEntries());
        panel.view().setFocus();
        QTRY_COMPARE(QApplication::focusWidget(), &panel.view()); // the window is active now
        QApplication::clipboard()->clear();
        QTest::keySequence(&panel.view(), QKeySequence::Copy);
        QVERIFY(QApplication::clipboard()->text().isEmpty());
        panel.view().selectRow(2);
        panel.button("logCopy").click();
        const QString copied{QApplication::clipboard()->text()};
        QVERIFY(copied.endsWith("Row skipped\ncafé 東京\n<b>no date</b>"));
        QApplication::clipboard()->clear();
        QTest::keySequence(&panel.view(), QKeySequence::Copy);
        QCOMPARE(QApplication::clipboard()->text(), copied);
    }

    void exportsTheShownEntries()
    {
        LogModel model;
        ImportPanel panel{model};
        panel.show();
        model.append(importEntries());
        panel.control<QComboBox>("logCategory").setCurrentText("import");
        const QString path{folder.filePath("wörter.txt")};
        chooseFile(path);
        panel.button("logExport").click();
        QFile file{path};
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QString exported{QString::fromUtf8(file.readAll())};
        QVERIFY(exported.contains("Started\n\n"));
        QVERIFY(exported.endsWith("Row skipped\ncafé 東京\n<b>no date</b>\n\n"));
        QVERIFY(!exported.contains("Slow answer"));
        QVERIFY(panel.exportError.isEmpty());

        QTimer::singleShot(80, &panel, [] { qobject_cast<QDialog*>(QApplication::activeModalWidget())->reject(); });
        panel.button("logExport").click();
        QVERIFY(panel.exportError.isEmpty());
    }

    void reportsAFailedExport()
    {
        LogModel model;
        model.append(importEntries());
        const QString path{folder.filePath("missing/log.txt")};
        ImportPanel panel{model};
        panel.show();
        chooseFile(path);
        panel.button("logExport").click();
        QVERIFY2(panel.exportError.startsWith("Could not export log. "), qPrintable(panel.exportError));
        QVERIFY(panel.exportError.size() > QString("Could not export log. ").size());

        // An app that does nothing about it gets a message box.
        AppPanel plain{model};
        plain.show();
        chooseFile(path);
        QString shown;
        QTimer closer;
        connect(&closer, &QTimer::timeout, &plain,
                [&]
                {
                    if (auto box{qobject_cast<QMessageBox*>(QApplication::activeModalWidget())})
                    {
                        shown = box->text();
                        box->reject();
                    }
                });
        closer.start(20);
        plain.button("logExport").click();
        QCOMPARE(shown, panel.exportError);
    }

    void enterActivatesTheRow()
    {
        LogModel model;
        AppPanel panel{model};
        panel.show();
        model.append(importEntries());
        panel.control<QComboBox>("logLevel").setCurrentText("Error");
        QSignalSpy activated{&panel, &AppPanel::entryActivated};
        panel.view().setFocus();
        panel.view().selectRow(0);
        QTest::keyClick(&panel.view(), Qt::Key_Return);
        QCOMPARE(activated.size(), 1);
        QCOMPARE(activated.first().first().toInt(), 2);
    }

    void doubleClickActivatesOnlyARowThatExists()
    {
        LogModel model;
        AppPanel panel{model};
        panel.show();
        model.append(importEntries());
        const QTableView& view{panel.view()};
        const auto doubleClick{[&]
                               {
                                   const QPoint cell{view.visualRect(view.model()->index(1, 0)).center()};
                                   QTest::mouseClick(view.viewport(), Qt::LeftButton, {}, cell);
                                   QTest::mouseDClick(view.viewport(), Qt::LeftButton, {}, cell);
                                   QTest::mouseRelease(view.viewport(), Qt::LeftButton, {}, cell);
                               }};
        QSignalSpy activated{&panel, &AppPanel::entryActivated};
        doubleClick();
        QCOMPARE(activated.size(), 1);
        QCOMPARE(activated.takeFirst().first().toInt(), 1);

        // Qt sends activated() after doubleClicked(), even when a slot on the first one removed the row.
        connect(&view, &QTableView::doubleClicked, &model, &LogModel::clear);
        doubleClick();
        QCOMPARE(model.rowCount(), 0);
        QVERIFY2(activated.isEmpty(), qPrintable(QString("row %1").arg(activated.value(0).value(0).toInt())));
    }

    void keyboardReachesEveryControl()
    {
        LogModel model;
        AppPanel panel{model};
        panel.show();
        model.append(importEntries());
        panel.view().selectRow(0);
        panel.button("logDetails").click();
        const QStringList order{"logFollow", "logPause",  "logDetails", "logCopy",     "logExport", "logClear",
                                "logClose",  "logSearch", "logLevel",   "logCategory", "logRows",   "logText"};
        QStringList reached;
        panel.activateWindow();
        panel.button("logFollow").setFocus();
        QTRY_COMPARE(QApplication::focusWidget(), &panel.button("logFollow"));
        for (qsizetype i{0}; i < order.size(); ++i)
        {
            QWidget* focused{QApplication::focusWidget()};
            reached << focused->objectName();
            QVERIFY2(!focused->accessibleName().isEmpty(), qPrintable(focused->objectName()));
            QTest::keyClick(focused, Qt::Key_Tab);
        }
        QCOMPARE(reached, order);
        QCOMPARE(QApplication::focusWidget(), &panel.button("logFollow"));

        QSignalSpy close{&panel, &AppPanel::closeRequested};
        panel.button("logClose").setFocus();
        QTest::keyClick(&panel.button("logClose"), Qt::Key_Space);
        QCOMPARE(close.size(), 1);
        QVERIFY(panel.isVisible());
    }

    void panelOutlivesItsModel()
    {
        auto model{std::make_unique<LogModel>()};
        AppPanel panel{*model};
        panel.show();
        model->append(importEntries());
        panel.view().selectRow(0);
        panel.button("logDetails").click();
        model.reset();
        QVERIFY(panel.says("No entries yet"));
        QVERIFY(panel.shown().isEmpty() && panel.control<QPlainTextEdit>("logText").toPlainText().isEmpty());
        QVERIFY(!panel.button("logClear").isEnabled() && !panel.button("logExport").isEnabled());
        panel.button("logPause").click();
        panel.control<QLineEdit>("logSearch").setText("Started");
        QVERIFY(panel.says("Paused · 0 of 0 entries"));

        LogModel other;
        AppPanel quiet{other};
        quiet.silence();
        other.append(importEntries());
        QVERIFY(quiet.shown().isEmpty());
    }

    void receiverCanDeleteThePanel()
    {
        LogModel model;
        model.append(importEntries());
        QPointer<AppPanel> panel{new AppPanel{model}};
        panel->show();
        panel->view().selectRow(0);
        connect(panel, &AppPanel::entryActivated, this, [&] { delete panel.data(); });
        QKeyEvent enter{QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier};
        QCoreApplication::sendEvent(&panel->view(), &enter);
        QVERIFY(!panel);

        panel = new AppPanel{model};
        connect(panel, &AppPanel::closeRequested, this, [&] { delete panel.data(); });
        panel->button("logClose").click();
        QVERIFY(!panel);

        // The app can also close the window while the file dialog is open.
        panel = new AppPanel{model};
        panel->show();
        QTimer::singleShot(80, this, [&] { delete panel.data(); });
        panel->button("logExport").click();
        QVERIFY(!panel);
        model.append(importEntries());
        QCOMPARE(model.rowCount(), 6);
    }
};

QTEST_MAIN(LogPanelTests)
#include "logPanel.moc"
