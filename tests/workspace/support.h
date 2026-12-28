#pragma once
#include <smartflow/stepRegistry.h>
#include <smartflow/workflowWorkspaceWidget.h>
#include <QMap>
#include <QMessageBox>
#include <QPointF>
#include <QTemporaryDir>
#include <QtTest>
#include <atomic>
#include <functional>
#include <memory>

QT_BEGIN_NAMESPACE
class QAction;
class QComboBox;
class QDialog;
class QLineEdit;
class QListWidget;
class QMenu;
class QPushButton;
class QTableWidget;
QT_END_NAMESPACE

/// @brief The base of the editor test classes: options and graphs to test with, and ways to find and use controls.
class WorkspaceTest : public QObject
{
  protected:
    using Object = smartflow::Object;
    using Array = smartflow::Array;
    using WorkflowWorkspaceWidget = smartflow::WorkflowWorkspaceWidget;
    using WorkflowWorkspaceWidgetOptions = smartflow::WorkflowWorkspaceWidgetOptions;

    QTemporaryDir tmp;
    // A step with one number output.
    static smartflow::Step numberStep(QString id, QString title, QStringList inputs, QList<smartflow::Method> methods);
    static smartflow::Method reentrant(QString id, QString title, QList<smartflow::Parameter> parameters,
                                       smartflow::Operation run);
    QString profile() const;
    WorkflowWorkspaceWidgetOptions opts(QString path = {});
    void show(WorkflowWorkspaceWidget& e);
    static QWidget* canvas(WorkflowWorkspaceWidget& e);
    static QString banner(WorkflowWorkspaceWidget& e);
    static QPushButton* button(WorkflowWorkspaceWidget& e, QString text);
    static Object sourceGraph(QString id, int value);
    // The given graph, then a native one-node graph with the ID "second". Each has its last node selected.
    static Object twoGraphs(Object first);
    static void drag(QWidget* c, QPoint a, QPoint b, bool cancel = false);
    std::atomic_int active{0};
    std::atomic_int peak{0};
    std::atomic_int calls{0};
    std::atomic_int tallies{0};
    std::atomic_bool held{false};
    // opts() plus a step that fails, a step with two outputs, a source that counts its calls, a consumer
    // that waits while `held` is set, and a step that keeps its thread while `held` is set without
    // checking for cancellation, counting its calls and how many of them overlap.
    WorkflowWorkspaceWidgetOptions lab();
    static Object node(QString id, QString stepType, QString method, Object params = {});
    static Object wire(QString from, QString output, QString to);
    static Object graphOf(QString id, Array nodes, Array edges);
    // A workspace that shows these steps at 100%.
    static Object placed(Array nodes, Array edges, QMap<QString, QPointF> cards);
    static Object report(const Object& run, QString id);
    static QJsonValue output(WorkflowWorkspaceWidget& e, QString id);
    // Waits, with the event loop running, until the displayed run reports this status for the step.
    static bool reaches(WorkflowWorkspaceWidget& e, QString id, QString status, int timeout = 5000);
    // Commits a parameter of the selected step through its inspector field.
    static void setParam(WorkflowWorkspaceWidget& e, QString name, QString text);
    static QStringList items(QComboBox* box);
    static QComboBox* combo(WorkflowWorkspaceWidget& e, QString label);
    static bool shows(WorkflowWorkspaceWidget& e, QString text);
    // The visible, enabled controls in the order in which Tab reaches them.
    static QList<QWidget*> tabStops(WorkflowWorkspaceWidget& e);
    // Whether a pixel within two pixels of the point passes the test.
    static bool painted(QWidget* c, QPoint at, std::function<bool(QColor)> test);
    static void setDarkCanvasPalette(QWidget* canvas);
    static bool wirePainted(QWidget* canvas, QPoint at);
    // One notch of a mouse wheel is 120. A trackpad sends many smaller distances, and sideways ones.
    static void wheel(QWidget* c, QPoint pt, QPoint distance = {0, -120});
    // Component and graph helpers.
    static QString example(QString name);
    // source 7 -> a (x3) -> b (x2) -> sink (x1), all native: 42.
    static Object chain();
    static QStringList nodeIds(const Object& graph);
    static QStringList library(WorkflowWorkspaceWidget& e);
    static QLineEdit* useField(WorkflowWorkspaceWidget& e, QString name);
    static QAction* entry(QMenu* menu, QString text);
    static void chooseViewerPort(WorkflowWorkspaceWidget& workspaceWidget, QPoint position, QString group, QString port,
                                 bool checked = false);
    static QAction* componentAction(WorkflowWorkspaceWidget& e, QString text);
    static QStringList listedGraphs(WorkflowWorkspaceWidget& e);
    static QString checkedGraph(WorkflowWorkspaceWidget& e);
    static void chooseGraph(WorkflowWorkspaceWidget& e, QString id);
    static void openSettings(WorkflowWorkspaceWidget& e);
    static QAction* libraryAction(WorkflowWorkspaceWidget& e, QString menu, QString text);
    static QDialog* componentDialog(WorkflowWorkspaceWidget& e);
    static QStringList cells(QTableWidget* table, int row);
    static QStringList checkedSteps(QListWidget* list);
    // Answers the modal dialog the next action opens.
    static void chooseFile(const QString& path);
    static void answer(QMessageBox::StandardButton choice);
    static void enterText(QString text, bool accept = true);
};

// The test classes of this program, by the name that selects them on the command line.
using MakeTests = std::function<std::unique_ptr<QObject>()>;
QMap<QString, MakeTests>& testAreas();

/// @brief Adds a test class to testAreas() when it is defined at file scope.
template <class Tests> struct TestArea
{
    explicit TestArea(const QString& name)
    {
        testAreas().insert(name, [] { return std::make_unique<Tests>(); });
    }
};
