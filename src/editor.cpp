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
Object Editor::lastRun() const { return d->run; }
bool Editor::loadDocument(Object doc) {
    try {
        auto next = readWorkspace(doc);
        d->invalidate();
        d->inspectorGraph = {};
        d->apply(next, true);
        d->refresh();
        return true;
    } catch (const std::exception& e) {
        d->showIssue(QString::fromUtf8(e.what()));
        return false;
    }
}
void Editor::setInputContext(Object ctx) {
    d->invalidate();
    d->options.context = ctx;
    d->refresh();
}
void Editor::start() { d->begin(); }
void Editor::cancel() {
    for (auto job : d->jobs)
        *job.stop = true;
    if (d->running) {
        d->cancelling = true;
        d->refresh();
    }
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
void Editor::undo() {
    if (!d->past.isEmpty()) {
        d->future.append(historyEntry(d->doc));
        d->apply(restoreEntry(d->doc, d->past.takeLast()));
    }
}
void Editor::redo() {
    if (!d->future.isEmpty()) {
        d->past.append(historyEntry(d->doc));
        d->apply(restoreEntry(d->doc, d->future.takeLast()));
    }
}
Editor::State::State(Editor* e, EditorOptions o)
    : ui(e), options(std::move(o)), doc(readWorkspace(options.initialDocument)) {}
Editor::State::~State() {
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
}
void Editor::State::showIssue(QString s) {
    banner->setText(s);
    banner->setVisible(!s.isEmpty());
    if (!s.isEmpty())
        emit ui->diagnostic(s);
}
void Editor::State::apply(Object next, bool history) {
    if (next == doc)
        return;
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
    refresh();
    store();
    emit ui->documentChanged(doc);
    if (old["selection"] != doc["selection"])
        emit ui->selectionChanged(doc["selection"].toString());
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
void Editor::State::editGraph(Object graph, Object positions, QString selection) {
    auto n = doc;
    n["graph"] = graph;
    n["positions"] = positions;
    n["selection"] = selection;
    apply(n, true);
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
void Editor::State::add(Object contract, QPointF pos) {
    auto g = ui->graph();
    auto ns = g["nodes"].toArray();
    if (ns.size() >= 64) {
        showIssue("The graph already has 64 steps.");
        return;
    }
    auto* s = options.registry.step(contract);
    if (!s || s->algorithms.isEmpty())
        return;
    auto a = s->algorithms.first().descriptor;
    auto base = contract["id"].toString().replace('.', '-'), id = base;
    for (int i = 2; !findNode(g, id).isEmpty(); ++i)
        id = base + "-" + QString::number(i);
    ns.append(Object{{"id", id},
                     {"contract", ref(contract["id"].toString(), contract["version"].toInt())},
                     {"algorithm", ref(a["id"].toString(), a["version"].toInt())},
                     {"params", defaults(a)}});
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
void Editor::State::begin() {
    if (running)
        return;
    auto g = ui->graph();
    auto issues = validate(g, options.registry);
    if (!issues.isEmpty()) {
        showIssue(issues.join("\n"));
        return;
    }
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
        if (token != generation)
            return;
        run = result;
        running = false;
        cancelling = false;
        cache = *localCache;
        refresh();
        if (!run["diagnostics"].toArray().isEmpty())
            showIssue(run["diagnostics"].toArray().first().toString());
        emit ui->finished(run);
    });
    auto registry = options.registry;
    auto context = options.context;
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
            localCache.get());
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
        if (QFile::exists(path)) {
            try {
                disk = readFile(path);
            } catch (const std::exception&) {
            }
        }
        if (disk["autosaveRevision"].toString() != autosaveRevision) {
            showIssue("Another window saved a newer workspace. Use Save workspace to keep this copy.");
            return;
        }
        auto out = doc;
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
void Editor::State::open(bool workspace) {
    auto path =
        QFileDialog::getOpenFileName(ui, workspace ? "Open workspace" : "Import graph", {}, "JSON (*.json)");
    if (path.isEmpty())
        return;
    try {
        auto data = readFile(path);
        auto next = workspace ? readWorkspace(data) : workspaceFor(data);
        QString libraryIssue;
        if (!workspace) {
            for (auto key : {"panels", "row", "column"})
                next[key] = doc[key];
            try {
                remember(QFileInfo(path).completeBaseName(), next["graph"].toObject());
            } catch (const std::exception& e) {
                libraryIssue = QString("Workflow opened. Could not update its library entry: ") +
                               QString::fromUtf8(e.what());
            }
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
        QFileDialog::getSaveFileName(ui, workspace ? "Save workspace" : "Export graph",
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
} // namespace smartflow
