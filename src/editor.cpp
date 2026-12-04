#include "editor_state.h"
#include <QtConcurrent/QtConcurrentRun>
#include <QUuid>
namespace smartflow {
Editor::Editor(EditorOptions o, QWidget* p) : QWidget(p), d(std::make_unique<State>(this, std::move(o))) {
    d->build();
}
Editor::~Editor() = default;
Object Editor::workspace() const { return d->doc; }
Object Editor::graph() const { return d->doc["graph"].toObject(); }
Object Editor::project() const { return d->project; }
Object Editor::lastRun() const { return d->run; }
bool Editor::loadDocument(Object doc) { return d->load(doc); }
bool Editor::setActiveGraph(QString id) { return d->activate(id); }
bool Editor::addGraph(Object graph) { return d->addGraph(graph); }
bool Editor::removeGraph(QString id) { return d->removeGraph(id); }
bool Editor::addComponent(Object component) { return d->addComponent(component); }
bool Editor::removeComponent(QString id, int version) { return d->removeComponent(id, version); }
QString Editor::createComponent(QStringList nodes, QString title, Object choice) {
    return d->createComponent(nodes, title, choice);
}
QStringList Editor::insertComponent(Object component, bool asInstance) {
    return d->insertComponent(component, asInstance);
}
bool Editor::expandInstance(QString nodeId) { return d->expandInstance(nodeId); }
bool Editor::useMode() const { return viewValue(d->project, "use").toObject().value("mode") == "use"; }
void Editor::setUseMode(bool on) {
    if (on != useMode())
        d->setUse("mode", on ? "use" : "build");
}
void Editor::setInputContext(Object ctx) {
    if (ctx == d->options.context)
        return; // the displayed run already used this context
    d->invalidate();
    d->options.context = ctx;
    d->refresh();
}
ExecutionOptions Editor::executionOptions() const { return d->options.execution; }
void Editor::setExecutionOptions(ExecutionOptions options) { d->setExecution(options); }
bool Editor::liveUpdates() const { return d->options.liveUpdates; }
void Editor::setLiveUpdates(bool on) { d->setLive(on); }
void Editor::start() { d->begin(); }
void Editor::cancel() {
    d->manualPending = false;
    for (auto job : d->jobs)
        *job.stop = true;
    if (d->running) {
        d->cancelling = true;
        d->refresh();
    }
}
static ExecutionOptions bounded(ExecutionOptions o) {
    o.mode = o.mode == ExecutionOptions::Parallel ? ExecutionOptions::Parallel : ExecutionOptions::Sequential;
    o.maxThreads = qBound(1, o.maxThreads, 64);
    return o;
}
static Object historyEntry(Object w) { return {{"graph", w["graph"]}, {"positions", w["positions"]}}; }
static Object restoreEntry(Object w, Object entry) {
    w["graph"] = entry["graph"];
    w["positions"] = entry["positions"];
    auto g = entry["graph"].toObject();
    if (findNode(g, w["selection"].toString()).isEmpty())
        w["selection"] = g["nodes"].toArray().first().toObject()["id"];
    return w;
}
void Editor::undo() { d->travel(true); }
void Editor::redo() { d->travel(false); }
void Editor::State::travel(bool back) {
    auto &from = back ? past : future, &to = back ? future : past;
    if (from.isEmpty())
        return;
    auto entry = from.takeLast();
    to.append(historyEntry(doc));
    if (!apply(restoreEntry(doc, entry))) {
        to.removeLast();
        from.append(entry);
    }
}
Editor::State::State(Editor* e, EditorOptions o)
    : ui(e), options(std::move(o)), project(readProject(options.initialDocument)),
      doc(workspaceOf(project)) {
    options.execution = bounded(options.execution);
}
bool Editor::State::load(Object input) {
    try {
        if (!input.contains("projectVersion")) {
            auto next = readWorkspace(input);
            withWorkspace(project, next); // throws before anything changes when another graph has this ID
            if (useLive)
                *useLive = false;
            useShown = {};
            invalidate();
            inspectorGraph = {};
            apply(next, true);
            refresh();
            return true;
        }
        input.remove("autosaveRevision");
        auto next = readProject(input);
        auto view = workspaceOf(next);
        invalidate();
        past.clear();
        future.clear();
        parked.clear();
        present(next, view);
        return true;
    } catch (const std::exception& e) {
        showIssue(QString::fromUtf8(e.what()));
        return false;
    }
}
bool Editor::State::activate(QString id) {
    Object next, view;
    try {
        next = withActiveGraph(project, id);
        view = workspaceOf(next);
    } catch (const std::exception& e) {
        showIssue(QString::fromUtf8(e.what()));
        return false;
    }
    auto current = activeGraph(project);
    if (id == current)
        return true;
    invalidate();
    parked[current] = {past, future};
    auto history = parked.take(id);
    past = history.past;
    future = history.future;
    present(next, view);
    return true;
}
// Shows a loaded project or another active graph. This is not an undo step.
void Editor::State::present(Object nextProject, Object view) {
    // A replacement document can use the same graph/tool IDs. Drafts in its predecessor's controls
    // must not survive the transition or commit when those controls lose focus.
    if (useLive)
        *useLive = false;
    useShown = {};
    auto old = doc;
    bool changed = project != nextProject;
    project = nextProject;
    doc = view;
    inspectorGraph = {};
    refresh();
    if (changed) {
        store();
        emit ui->projectChanged(project);
    }
    if (old != doc)
        emit ui->documentChanged(doc);
    if (old["selection"] != doc["selection"] || old["graph"].toObject()["id"] != doc["graph"].toObject()["id"])
        emit ui->selectionChanged(doc["selection"].toString());
    announceUse();
}
Editor::State::~State() {
    // The widgets outlive this state until QWidget's destructor. Hiding the window can still commit a
    // typed thread count or end the edit of an inspector field, so the scheduling controls, the timer
    // the inspector and the Use panel are silenced first. The dialog goes while its callbacks can
    // still run.
    if (inspectorLive)
        *inspectorLive = false;
    if (useLive)
        *useLive = false;
    if (componentDialog) {
        componentDialog->disconnect();
        delete componentDialog.data();
    }
    for (QObject* object :
         QList<QObject*>{modeBox, threadBox, liveBox, liveTimer, modeSelector, useTool, useOutput,
                         runSettingsButton})
        if (object)
            object->blockSignals(true);
    if (liveTimer)
        liveTimer->stop();
    ++generation;
    for (auto j : jobs)
        *j.stop = true;
    for (auto j : jobs)
        j.watcher->waitForFinished();
}
void Editor::State::invalidate() {
    ++generation;
    for (auto j : jobs)
        *j.stop = true;
    running = false;
    cancelling = false;
    run = {};
    if (options.liveUpdates)
        scheduleLive();
}
// Changing how steps are scheduled cancels the current run. Live updates then run it again.
void Editor::State::setExecution(ExecutionOptions next) {
    next = bounded(next);
    bool changed =
        next.mode != options.execution.mode || next.maxThreads != options.execution.maxThreads;
    options.execution = next;
    syncScheduling();
    if (!changed || !running || cancelling)
        return;
    ui->cancel();
    if (options.liveUpdates)
        scheduleLive();
}
void Editor::State::setLive(bool on) {
    bool changed = on != options.liveUpdates;
    options.liveUpdates = on;
    syncScheduling();
    if (!on) {
        livePending = false;
        if (manualPending && jobs.isEmpty())
            liveTimer->start(0); // a queued Run is not a live update and still starts
        else
            liveTimer->stop();
    } else if (changed && !running && run.isEmpty())
        scheduleLive();
}
// One run follows the last of several quick changes.
void Editor::State::scheduleLive() {
    livePending = false;
    liveTimer->start(80);
}
// Starts the run the timer was waiting for: a queued Run, or a live update.
void Editor::State::runLive() {
    if (!jobs.isEmpty()) {
        livePending = options.liveUpdates; // a cancelled run is still ending; its completion starts this one
        return;
    }
    bool manual = manualPending;
    livePending = manualPending = false;
    if (manual || options.liveUpdates)
        begin(!manual);
}
void Editor::State::showIssue(QString s) {
    banner->setText(s);
    banner->setVisible(!s.isEmpty());
    if (!s.isEmpty())
        emit ui->diagnostic(s);
}
bool Editor::State::refuse(QString message) {
    refusal = message;
    showIssue(message);
    return false;
}
bool Editor::State::apply(Object next, bool history, Object base) {
    if (next == doc && base.isEmpty())
        return true;
    Object composed;
    try {
        composed = withWorkspace(base.isEmpty() ? project : base, next);
    } catch (const std::exception& e) {
        return refuse(QString::fromUtf8(e.what()));
    }
    if (history) {
        past.append(historyEntry(doc));
        if (past.size() > 100)
            past.removeFirst();
        future.clear();
    }
    if (doc["graph"] != next["graph"])
        invalidate();
    auto old = doc;
    doc = next;
    project = composed;
    refresh();
    store();
    emit ui->documentChanged(doc);
    emit ui->projectChanged(project);
    if (old["selection"] != doc["selection"])
        emit ui->selectionChanged(doc["selection"].toString());
    announceUse();
    return true;
}
void Editor::State::select(QString id) {
    auto next = doc;
    next["selection"] = id;
    apply(next);
}
void Editor::State::setView(Object view) {
    auto next = doc;
    next["viewport"] = view;
    apply(next);
}
bool Editor::State::editGraph(Object graph, Object positions, QString selection) {
    auto n = doc;
    n["graph"] = graph;
    n["positions"] = positions;
    n["selection"] = selection;
    return apply(n, true);
}
void Editor::State::updateNode(Object node) {
    auto g = ui->graph();
    auto ns = g["nodes"].toArray();
    for (auto i = 0; i < ns.size(); ++i)
        if (ns[i].toObject()["id"] == node["id"])
            ns[i] = node;
    g["nodes"] = ns;
    editGraph(g, doc["positions"].toObject(), node["id"].toString());
}
// A new node of a registered step with its first algorithm and an ID the graph does not use yet.
Object Editor::State::stepNode(const Object& contract, const Object& graph) const {
    auto* s = options.registry.step(contract);
    if (!s || s->algorithms.isEmpty())
        return {};
    const auto a = s->algorithms.first().descriptor;
    auto base = contract.value("id").toString().replace('.', '-'), id = base;
    for (int i = 2; !findNode(graph, id).isEmpty(); ++i)
        id = base + "-" + QString::number(i);
    return {{"id", id},
            {"contract", ref(contract.value("id").toString(), contract.value("version").toInt())},
            {"algorithm", ref(a.value("id").toString(), a.value("version").toInt())},
            {"params", defaults(a)}};
}
void Editor::State::add(Object contract, QPointF pos) {
    auto g = ui->graph();
    auto ns = g["nodes"].toArray();
    if (ns.size() >= 64) {
        showIssue("The graph already has 64 steps.");
        return;
    }
    const auto node = stepNode(contract, g);
    if (node.isEmpty())
        return;
    auto id = node.value("id").toString();
    ns.append(node);
    g["nodes"] = ns;
    auto positions = doc["positions"].toObject();
    positions[id] = Object{{"x", pos.x()}, {"y", pos.y()}};
    editGraph(g, positions, id);
}
void Editor::State::erase(QString id) {
    auto g = ui->graph();
    auto ns = g["nodes"].toArray();
    if (ns.size() <= 1 || findNode(g, id).isEmpty())
        return;
    Array nodes, edges;
    for (auto v : ns)
        if (v.toObject()["id"] != id)
            nodes.append(v);
    for (auto v : g["edges"].toArray()) {
        auto e = v.toObject();
        if (e["from"].toObject()["node"] != id && e["to"].toObject()["node"] != id)
            edges.append(e);
    }
    g["nodes"] = nodes;
    g["edges"] = edges;
    auto positions = doc["positions"].toObject();
    positions.remove(id);
    auto selected = doc["selection"].toString();
    editGraph(g, positions, selected == id ? nodes.first().toObject()["id"].toString() : selected);
}
void Editor::State::connectPorts(Object from, Object to, Object previous) {
    auto g = ui->graph();
    Array edges;
    for (auto v : g["edges"].toArray()) {
        auto dst = v.toObject()["to"].toObject();
        if (dst != to && dst != previous)
            edges.append(v);
    }
    g["edges"] = edges;
    if (!from.isEmpty()) {
        auto issue = wireIssue(g, options.registry, from, to);
        if (!issue.isEmpty()) {
            showIssue(issue);
            return;
        }
        if (edges.size() >= 256) {
            showIssue("Connection limit reached.");
            return;
        }
        edges.append(Object{{"from", from}, {"to", to}});
        g["edges"] = edges;
    }
    editGraph(g, doc["positions"].toObject(), to["node"].toString());
}
void Editor::State::begin(bool automatic) {
    if (running)
        return;
    auto g = ui->graph();
    auto issues = validate(g, options.registry);
    if (!issues.isEmpty()) {
        if (!automatic)
            showIssue(issues.join("\n"));
        return;
    }
    if (!jobs.isEmpty()) {
        // A superseded run is still ending. This one starts when it has, so two jobs never overlap.
        for (auto job : jobs)
            *job.stop = true;
        (automatic ? livePending : manualPending) = true;
        return;
    }
    liveTimer->stop(); // this run covers every change so far
    livePending = manualPending = false;
    auto token = ++generation;
    auto stop = std::make_shared<std::atomic_bool>(false);
    auto watcher = new QFutureWatcher<Object>(ui);
    jobs.append({stop, watcher});
    running = true;
    run = {};
    refresh();
    auto localCache = std::make_shared<Cache>(cache);
    QObject::connect(watcher, &QFutureWatcher<Object>::finished, ui, [=] {
        jobs.removeIf([=](const Job& j) { return j.watcher == watcher; });
        auto result = watcher->result();
        watcher->deleteLater();
        // Keys are content hashes, so what a superseded or cancelled run completed stays valid.
        for (auto i = localCache->cbegin(); i != localCache->cend(); ++i)
            cache.insert(i.key(), i.value());
        while (cache.size() > 256)
            cache.erase(cache.begin());
        // A run that waited for this job starts from the event loop, after finished is delivered.
        auto resume = [this] {
            if ((livePending || manualPending) && jobs.isEmpty() && !liveTimer->isActive())
                liveTimer->start(0);
        };
        if (token != generation) {
            resume();
            return;
        }
        run = result;
        running = false;
        cancelling = false;
        refresh();
        if (!run["diagnostics"].toArray().isEmpty())
            showIssue(run["diagnostics"].toArray().first().toString());
        resume();
        emit ui->finished(run);
    });
    auto registry = options.registry;
    auto context = options.context;
    auto execution = options.execution;
    watcher->setFuture(QtConcurrent::run([=] {
        return execute(
            g, registry, context, *stop,
            [=](const Object& snapshot) {
                QMetaObject::invokeMethod(
                    ui,
                    [=] {
                        if (token == generation && running) {
                            run = snapshot;
                            refreshRun();
                            emit ui->progress(snapshot);
                        }
                    },
                    Qt::QueuedConnection);
            },
            localCache.get(), execution);
    }));
}
QString Editor::State::libraryPath() const {
    return options.autosaveFile.isEmpty() ? QString{} : options.autosaveFile + ".workflows.json";
}
void Editor::State::store() {
    if (constructing || options.autosaveFile.isEmpty())
        return;
    auto path = options.autosaveFile;
    try {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QLockFile lock(path + ".lock");
        if (!lock.tryLock(100))
            throw std::runtime_error("Workspace is busy.");
        Object disk;
        bool unreadable = false;
        if (QFile::exists(path)) {
            try {
                disk = readFile(path);
            } catch (const std::exception&) {
                unreadable = true;
            }
        }
        if (disk["autosaveRevision"].toString() != autosaveRevision) {
            showIssue(unreadable ? "The recovery file can no longer be read. Use Save project to keep this copy."
                                 : "Another window saved a newer project. Use Save project to keep this copy.");
            return;
        }
        auto out = project;
        auto revision = QUuid::createUuid().toString();
        out["autosaveRevision"] = revision;
        writeFile(path, out);
        autosaveRevision = revision;
    } catch (const std::exception& e) {
        showIssue(QString::fromUtf8(e.what()));
    }
}
void Editor::State::remember(QString name, Object graph) {
    if (name.trimmed().isEmpty())
        return;
    library[name] = graph;
    if (libraryPath().isEmpty())
        return;
    QDir().mkpath(QFileInfo(libraryPath()).absolutePath());
    QLockFile lock(libraryPath() + ".lock");
    if (!lock.tryLock(200))
        throw std::runtime_error("Workflow library is busy.");
    Object obj;
    if (QFile::exists(libraryPath()))
        obj = readFile(libraryPath());
    obj[name] = graph;
    writeFile(libraryPath(), obj);
}
// Open accepts a project, workspace or graph. Import accepts a graph and names it in the workflow library.
void Editor::State::open(bool any) {
    auto path = QFileDialog::getOpenFileName(ui, any ? "Open project, workspace or graph" : "Import graph",
                                             {}, "JSON (*.json)");
    if (path.isEmpty())
        return;
    try {
        auto data = readFile(path);
        if (any) {
            load(data);
            return;
        }
        auto next = workspaceFor(data);
        for (auto key : {"panels", "row", "column"})
            next[key] = doc[key];
        withWorkspace(project, next); // throws before anything changes when another graph has this ID
        QString libraryIssue;
        try {
            remember(QFileInfo(path).completeBaseName(), next["graph"].toObject());
        } catch (const std::exception& e) {
            libraryIssue = QString("Workflow opened. Could not update its library entry: ") +
                           QString::fromUtf8(e.what());
        }
        invalidate();
        inspectorGraph = {};
        apply(next, true);
        refresh();
        if (!libraryIssue.isEmpty())
            showIssue(libraryIssue);
    } catch (const std::exception& e) {
        showIssue(QString::fromUtf8(e.what()));
    }
}
void Editor::State::save(bool workspace) {
    auto g = ui->graph();
    QString name = g["id"].toString();
    const auto presetName = options.presets.key(g);
    const auto savedName = library.key(g);
    if (!workspace && !savedName.isEmpty())
        name = savedName;
    if (!workspace && presetName.isEmpty() && savedName.isEmpty()) {
        bool ok = false;
        name = QInputDialog::getText(ui, "Export graph JSON", "Workflow name", QLineEdit::Normal, name, &ok)
                   .trimmed();
        if (!ok || name.isEmpty())
            return;
    }
    auto path =
        QFileDialog::getSaveFileName(ui, workspace ? "Export workspace" : "Export graph",
                                     name + (workspace ? ".workspace.json" : ".json"), "JSON (*.json)");
    if (path.isEmpty())
        return;
    try {
        writeFile(path, workspace ? doc : g);
        if (!workspace && presetName.isEmpty())
            remember(name, g);
        refreshMenus();
    } catch (const std::exception& e) {
        showIssue(QString::fromUtf8(e.what()));
    }
}
void Editor::State::saveProject() {
    auto path = QFileDialog::getSaveFileName(ui, "Save project", project["id"].toString() + ".project.json",
                                             "JSON (*.json)");
    if (path.isEmpty())
        return;
    try {
        writeFile(path, project);
    } catch (const std::exception& e) {
        showIssue(QString::fromUtf8(e.what()));
    }
}
QPointF freeSpot(const Object& positions, QPointF wanted, int count) {
    auto taken = [&](QPointF at) {
        for (auto v : positions) {
            const auto q = v.toObject();
            if (qAbs(q["x"].toDouble() - at.x()) < 198 && qAbs(q["y"].toDouble() - at.y()) < 140)
                return true;
        }
        return false;
    };
    for (;;) {
        bool occupied = false;
        for (int i = 0; i < count && !occupied; ++i)
            occupied = taken(wanted + QPointF(226 * i, 0));
        if (!occupied)
            return wanted;
        wanted.ry() += 156;
    }
}
QString slug(QString text, QString fallback) {
    QString out;
    for (auto c : text.trimmed().toLower()) {
        bool plain = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.';
        if (plain)
            out += c;
        else if (!out.isEmpty() && !out.endsWith('-'))
            out += '-'; // one dash for a run of other characters
    }
    while (!out.isEmpty() && !out[0].isLetterOrNumber())
        out.remove(0, 1);
    out = out.left(60); // leaves room for a suffix within the 80 characters of an ID
    while (out.endsWith('-'))
        out.chop(1);
    return out.isEmpty() ? fallback : out;
}
QString unusedId(QString base, const std::function<bool(const QString&)>& used) {
    auto id = base;
    for (int i = 2; used(id); ++i)
        id = base + "-" + QString::number(i);
    return id;
}
static Object spot(QPointF p) { return {{"x", p.x()}, {"y", p.y()}}; }
static QPointF placed(const Object& positions, const QString& id) {
    const auto p = positions[id].toObject();
    return {p["x"].toDouble(16), p["y"].toDouble(20)};
}
// Whether a node of the graph has this ID or one that a step of an instance with this ID would take.
static std::function<bool(const QString&)> nodeTaken(const Object& graph) {
    return [graph](const QString& id) {
        for (auto v : graph["nodes"].toArray()) {
            auto other = v.toObject()["id"].toString();
            if (other == id || other.startsWith(id + "."))
                return true;
        }
        return false;
    };
}
QList<Object> Editor::State::components() const {
    QList<Object> valid;
    for (auto v : project.value("components").toArray())
        if (componentIssue(v.toObject()).isEmpty())
            valid << v.toObject();
    return valid;
}
// The newest library definition with the ID of an instance's component, unless the instance holds it.
Object Editor::State::libraryUpdate(const Object& node) const {
    if (!isInstance(node))
        return {};
    const auto held = node["component"].toObject();
    const auto id = held.contains("id") ? held.value("id") : node["algorithm"].toObject().value("id");
    Object latest;
    for (const auto& c : components())
        if (c["id"] == id && (latest.isEmpty() || c["version"].toInt() > latest["version"].toInt()))
            latest = c;
    return latest == held ? Object{} : latest;
}
void Editor::State::setProject(Object next) {
    if (next == project)
        return;
    project = next;
    refresh();
    store();
    emit ui->projectChanged(project);
    announceUse();
}
void Editor::State::setUse(QString key, QJsonValue value) {
    // Read through a constant object: what else the view keeps under "use" stays as it is.
    const auto saved = viewValue(project, "use").toObject();
    if (saved.value(key) == value)
        return;
    auto next = saved;
    next[key] = value;
    try {
        setProject(withViewValue(project, "use", next));
    } catch (const std::exception& e) {
        refuse(QString::fromUtf8(e.what()));
    }
}
void Editor::State::announceUse() {
    bool on = ui->useMode();
    if (on == announcedUse)
        return;
    announcedUse = on;
    emit ui->useModeChanged(on);
}
bool Editor::State::addGraph(Object graph) {
    Object next, view;
    try {
        next = withGraph(project, graph);
        view = workspaceOf(next);
        next = withWorkspace(next, view); // the new graph starts with a stored view, like a loaded one
    } catch (const std::exception& e) {
        return refuse(QString::fromUtf8(e.what()));
    }
    invalidate();
    parked[activeGraph(project)] = {past, future};
    past.clear();
    future.clear();
    present(next, view);
    return true;
}
bool Editor::State::removeGraph(QString id) {
    Object next, view;
    try {
        next = withoutGraph(project, id);
        view = workspaceOf(next);
    } catch (const std::exception& e) {
        return refuse(QString::fromUtf8(e.what()));
    }
    invalidate();
    if (id == activeGraph(project)) {
        auto history = parked.take(activeGraph(next));
        past = history.past;
        future = history.future;
    } else
        parked.remove(id);
    present(next, view);
    return true;
}
bool Editor::State::addComponent(Object component) {
    try {
        setProject(withComponent(project, component));
        return true;
    } catch (const std::exception& e) {
        return refuse(QString::fromUtf8(e.what()));
    }
}
bool Editor::State::removeComponent(QString id, int version) {
    bool held = false;
    for (auto v : project.value("components").toArray())
        held |= v.toObject()["id"] == id && v.toObject()["version"] == version;
    if (!held)
        return refuse(QString("The library has no component %1 version %2.").arg(id).arg(version));
    setProject(withoutComponent(project, id, version));
    return true;
}
QString Editor::State::createComponent(QStringList nodes, QString title, Object choice) {
    const auto graph = ui->graph();
    try {
        if (title.trimmed().isEmpty())
            throw std::runtime_error("Enter a title for the component.");
        if (nodes.isEmpty())
            throw std::runtime_error("Choose the steps the component replaces.");
        QStringList stored;
        for (auto v : project.value("components").toArray())
            stored << v.toObject()["id"].toString();
        auto base = slug(title, "component");
        auto id = unusedId(base, [&](const QString& s) { return stored.contains(s); });
        const auto component = makeComponent(graph, options.registry, nodes, id, title, choice);
        auto nodeId = unusedId(base, nodeTaken(graph));
        const auto packed = collapsed(graph, nodes, component, nodeId);
        // The instance stands where the first of the replaced steps stood.
        auto positions = doc.value("positions").toObject();
        QJsonValue first(QJsonValue::Undefined);
        for (auto v : graph["nodes"].toArray()) {
            auto replaced = v.toObject()["id"].toString();
            if (!nodes.contains(replaced))
                continue;
            if (first.isUndefined())
                first = positions.value(replaced);
            positions.remove(replaced);
        }
        positions[nodeId] = first.isObject() ? first : QJsonValue(spot({16, 20}));
        auto next = doc;
        next["graph"] = packed;
        next["positions"] = positions;
        next["selection"] = nodeId;
        return apply(next, true, withComponent(project, component)) ? nodeId : QString();
    } catch (const std::exception& e) {
        refuse(QString::fromUtf8(e.what()));
        return {};
    }
}
QStringList Editor::State::insertComponent(Object definition, bool asInstance) {
    const auto graph = ui->graph();
    const Object& component = definition;
    try {
        auto issue = componentIssue(component);
        if (!issue.isEmpty())
            throw std::runtime_error(issue.toStdString());
        auto nodeId = unusedId(component["id"].toString().left(60), nodeTaken(graph));
        auto nodes = graph["nodes"].toArray();
        nodes.append(instanceNode(component, nodeId));
        Object next = graph;
        next["nodes"] = nodes;
        QStringList added{nodeId};
        if (!asInstance) {
            Object ids;
            next = expanded(next, nodeId, &ids);
            added.clear();
            for (auto v : component["graph"].toObject()["nodes"].toArray())
                added << ids[v.toObject()["id"].toString()].toString();
        }
        // The new cards go below the selected step, side by side.
        auto positions = doc.value("positions").toObject();
        auto at = freeSpot(positions, placed(positions, doc.value("selection").toString()) + QPointF(0, 156),
                           int(added.size()));
        for (int i = 0; i < added.size(); ++i)
            positions[added[i]] = spot(at + QPointF(226 * i, 0));
        return editGraph(next, positions, added.first()) ? added : QStringList();
    } catch (const std::exception& e) {
        refuse(QString::fromUtf8(e.what()));
        return {};
    }
}
bool Editor::State::expandInstance(QString nodeId) {
    const auto graph = ui->graph();
    try {
        Object ids;
        const auto next = expanded(graph, nodeId, &ids);
        // The first step takes the place of the instance and the others follow to its right.
        auto positions = doc.value("positions").toObject();
        auto origin = placed(positions, nodeId);
        positions.remove(nodeId);
        QStringList steps;
        for (auto v : findNode(graph, nodeId)["component"].toObject()["graph"].toObject()["nodes"].toArray())
            steps << ids[v.toObject()["id"].toString()].toString();
        for (int i = 0; i < steps.size(); ++i)
            positions[steps[i]] = spot(freeSpot(positions, origin + QPointF(226 * i, 0)));
        auto selected = doc.value("selection").toString();
        return editGraph(next, positions, selected == nodeId ? steps.value(0) : selected);
    } catch (const std::exception& e) {
        return refuse(QString::fromUtf8(e.what()));
    }
}
// Replaces the definition an instance holds by the library's. What is wired to the instance has to fit
// the new definition as it fitted the old one.
bool Editor::State::updateInstance(QString nodeId) {
    const auto graph = ui->graph();
    const auto node = findNode(graph, nodeId);
    const auto latest = libraryUpdate(node);
    if (latest.isEmpty())
        return refuse("The library holds no other definition of this component.");
    auto next = node;
    auto algorithm = node["algorithm"].toObject();
    algorithm["version"] = latest["version"];
    next["algorithm"] = algorithm;
    next["component"] = latest;
    Object values;
    const auto saved = node["params"].toObject();
    for (auto v : latest["controls"].toArray()) {
        auto control = v.toObject()["id"].toString();
        if (saved.contains(control))
            values[control] = saved[control];
    }
    next["params"] = values;
    const Object before = contractOf(options.registry, node), after = contractOf(options.registry, next);
    for (auto v : graph["edges"].toArray())
        for (bool output : {true, false}) {
            const auto end = v.toObject()[output ? "from" : "to"].toObject();
            if (end["node"] != nodeId)
                continue;
            auto port = end["port"].toString();
            const Object was = output ? outputsOf(before) : before["inputs"].toObject(),
                         now = output ? outputsOf(after) : after["inputs"].toObject();
            if (!now.contains(port) || (was.contains(port) && was[port] != now[port]))
                return refuse(QString("The library's %1 version %2 has no matching %3 %4, which is connected "
                                      "here. Disconnect it first.")
                                  .arg(latest["id"].toString())
                                  .arg(latest["version"].toInt())
                                  .arg(QString(output ? "output" : "input"), port));
        }
    auto nodes = graph["nodes"].toArray();
    for (int i = 0; i < nodes.size(); ++i)
        if (nodes[i].toObject()["id"] == nodeId)
            nodes[i] = next;
    Object changed = graph;
    changed["nodes"] = nodes;
    return editGraph(changed, doc.value("positions").toObject(), doc.value("selection").toString());
}
// The steps of a component as one more graph of the project, to change them and package them again.
bool Editor::State::editCopy(Object definition) {
    const Object& component = definition;
    auto issue = componentIssue(component);
    if (!issue.isEmpty())
        return refuse(issue);
    auto ids = graphIds(project);
    Object body = component["graph"].toObject();
    body["id"] = unusedId(component["id"].toString().left(60), [&](const QString& s) { return ids.contains(s); });
    return addGraph(body);
}
} // namespace smartflow
