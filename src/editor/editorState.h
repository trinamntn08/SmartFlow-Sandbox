#pragma once
#include <smartflow/editor.h>
#include <QPointF>
#include <QPointer>

QT_BEGIN_NAMESPACE
class QAction;
class QActionGroup;
class QCheckBox;
class QComboBox;
class QDialog;
template <typename T> class QFutureWatcher;
class QHBoxLayout;
class QLabel;
class QMenu;
class QPushButton;
class QScrollArea;
class QSpinBox;
class QTimer;
class QTreeWidget;
class QVBoxLayout;
QT_END_NAMESPACE

namespace smartflow
{
class Canvas;

// A free place for count cards in a row: the wanted point, moved down until nothing is in the way.
QPointF freeSpot(const Object& positions, QPointF wanted, int count = 1);
// An ID made from a title: lowercase, with a dash for every character an ID cannot hold.
QString slug(QString text, QString fallback);
QString unusedId(QString base, const std::function<bool(const QString&)>& used);

struct Editor::State
{
    Editor* ui;
    EditorOptions options;
    // doc is the active graph's version-1 workspace view of project; apply keeps the two composed.
    Object project;
    Object doc;
    Object run;

    struct History
    {
        QList<Object> past;
        QList<Object> future;
    };

    QList<Object> past; // the active graph
    QList<Object> future;
    QMap<QString, History> parked; // every other graph, by ID
    Cache cache;

    struct Job
    {
        std::shared_ptr<std::atomic_bool> stop;
        QFutureWatcher<Object>* watcher;
    };

    QList<Job> jobs;
    quint64 generation = 0;
    bool running{false};
    bool cancelling{false};
    // liveTimer debounces live updates. A run never starts beside a job that is still ending:
    // livePending (a live run) and manualPending (Run) hold it back until jobs is empty.
    QTimer* liveTimer = nullptr;
    bool livePending{false};
    bool manualPending{false};
    QComboBox* modeBox = nullptr;
    QSpinBox* threadBox = nullptr;
    QLabel* threadLabel = nullptr;
    QCheckBox* liveBox = nullptr;
    Canvas* canvas = nullptr;
    QLabel* banner;
    QLabel* status;
    QLabel* zoomLabel;
    QLabel* defaultViewer = nullptr;
    QLabel* defaultResults = nullptr;
    QLabel* inspectReport = nullptr;
    QPushButton* runButton;
    QPushButton* undoButton;
    QPushButton* redoButton;
    QPushButton* graphButton = nullptr;
    QPushButton* runSettingsButton = nullptr;
    QWidget* runSettings = nullptr;
    QMenu* files;
    QMenu* flows;
    QMenu* graphs;
    QMenu* graphChoices;
    QMenu* componentMenu;
    QActionGroup* graphGroup = nullptr;
    QAction* workflowSeparator = nullptr;
    QMap<QString, Object> workflowsShown;
    QList<QAction*> workflowActions;
    QComboBox* choices;
    // The Components menu. Its submenus list the library and are filled again when componentsShown,
    // the library and the selected step they were built for, no longer matches.
    QMenu* insertMenu = nullptr;
    QMenu* removeMenu = nullptr;
    QMenu* exportMenu = nullptr;
    QAction* expandAction = nullptr;
    QAction* updateAction = nullptr;
    QAction* copyAction = nullptr;
    QAction* newGraphAction = nullptr;
    QAction* removeGraphAction = nullptr;
    Object componentsShown;
    QPointer<QDialog> componentDialog;
    QWidget* dock;
    QWidget* graphPanel;
    QWidget* ganttPanel;
    QScrollArea* inspector = nullptr;
    // True while the inspector body it was made for is shown and this state exists. A field of that
    // body checks it before it touches the state: ending an edit can follow both.
    std::shared_ptr<bool> inspectorLive;
    QTreeWidget* gantt;
    QLabel* ganttEmpty;
    QMap<QString, QWidget*> contents;
    QMap<QString, QWidget*> frames;
    QList<QWidget*> handles;
    QMap<QString, QString> titles;
    Array shown;
    QString inspectorId;
    Object inspectorGraph;
    double timelineZoom = 1;
    bool constructing{true};
    QString autosaveRevision;
    QString refusal; // why the last refused change was refused
    // Use mode: one instance of the active graph as a tool. What the graph's view saves under "use"
    // decides what is shown; the widgets follow it in refreshUse.
    QComboBox* modeSelector = nullptr;
    QComboBox* useTool = nullptr;
    QComboBox* useOutput = nullptr;
    QWidget* usePanel = nullptr;
    QWidget* useBody = nullptr;
    QWidget* useControls = nullptr;
    QLabel* useEmpty = nullptr;
    QLabel* useResult = nullptr;
    QLabel* useProgress = nullptr;
    QLabel* useIssue = nullptr;
    QPushButton* useUndo = nullptr;
    QPushButton* useRedo = nullptr;

    // A value editor made by buildFields; show puts a value into it unless the person is changing it.
    struct Field
    {
        QString name;
        QWidget* editor;
        std::function<void(QJsonValue)> show;
    };

    QList<Field> useFields;
    Object useShown;               // the tool and the controls useFields was built for
    std::shared_ptr<bool> useLive; // like inspectorLive, for the controls of the Use panel
    Array arranged;                // the panels the frames were set up for, and in which mode
    bool arrangedUse{false};
    bool announcedUse{false};
    QMap<QString, Object> library;
    State(Editor*, EditorOptions);
    ~State();
    void build();
    void buildHeader(QVBoxLayout* root);
    void buildRunSettings(QHBoxLayout* header);
    void buildDock(QVBoxLayout* root);
    void buildGraph();
    void buildGantt();
    void refreshGantt();
    void buildComponents();
    void arrange();
    void layoutDock();
    void refresh();
    void refreshInspector();
    void refreshRun();
    void refreshMenus();
    void refreshComponents();
    void buildUse(QHBoxLayout* middle);
    void refreshUse(const QStringList& issues);
    void refreshUseRun();
    // Changes one of mode, tool and output of the active graph. Not an undo step; the run stays.
    void setUse(QString key, QJsonValue value);
    void announceUse(); // emits useModeChanged when the mode is not the announced one
    // Adds one editor per parameter of a node's algorithm to the layout. A committed value goes to
    // commit while live is true. Object names are prefix + parameter name.
    QList<Field> buildFields(QVBoxLayout* layout, const Object& algorithm, const Object& params, QString prefix,
                             std::shared_ptr<bool> live, std::function<void(QString, QJsonValue)> commit);
    // false: rejected, nothing changed. base is the project the edit also changes, such as its library.
    bool apply(Object next, bool history = false, Object base = {});
    bool load(Object document);
    bool activate(QString graphId);
    void present(Object nextProject, Object view);
    void travel(bool back);
    bool editGraph(Object graph, Object positions, QString selection);
    void select(QString);
    void add(Object, QPointF);
    void erase(QString);
    void connectPorts(Object, Object, Object);
    void updateNode(Object);
    void setView(Object);
    void showIssue(QString);
    bool refuse(QString); // reports why a change was not made; returns false
    void invalidate();
    void begin(bool automatic = false); // an automatic run stays silent when the graph is invalid
    void cancelRun();
    void stopRuns();
    static ExecutionOptions boundedExecution(ExecutionOptions);
    void setExecution(ExecutionOptions);
    void setLive(bool);
    void syncScheduling();
    void setupLiveTimer();
    void scheduleLive();
    void runLive();
    QString restoreFiles();
    void store();
    void open(bool any);
    void save(bool workspace);
    void saveProject();
    void remember(QString, Object);
    QString libraryPath() const;
    // Graphs and the component library. Each reports a refused change and leaves everything as it was.
    Object stepNode(const Object& contract, const Object& graph) const; // empty without an algorithm
    QList<Object> components() const;                                   // the valid library entries
    Object libraryUpdate(const Object& node) const;                     // the library's other definition of an instance
    void setProject(Object next);                                       // a change outside the graphs; not an undo step
    bool addGraph(Object graph);
    bool removeGraph(QString graphId);
    bool addComponent(Object component);
    bool removeComponent(QString id, int version);
    QString createComponent(QStringList nodes, QString title, Object choice);
    QStringList insertComponent(Object component, bool asInstance);
    bool expandInstance(QString nodeId);
    bool updateInstance(QString nodeId);
    bool editCopy(Object component);
    void newGraph();
    void openComponentDialog();
    void importComponent();
    void exportComponent(Object component);
};
} // namespace smartflow
