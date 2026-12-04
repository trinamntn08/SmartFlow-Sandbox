#include <smartflow/document.h>
#include <smartflow/editor.h>
#include <smartflow/registry.h>
#include <QApplication>
#include <QLabel>
#include <QMainWindow>
#include <QTimer>
using namespace smartflow;

int main(int argc, char** argv)
{
    QApplication app{argc, argv};
    // Register a host operation and supply the context it reads when invoked.
    auto step{ref("host.greeting")};
    step["title"] = "Greeting";
    step["output"] = Object{{"port", "text"}, {"schema", "text@1"}};
    auto alg{ref("hello")};
    alg["title"] = "From host";
    EditorOptions opts;
    opts.registry.add({step, {{alg, [](const Invocation& c) { return c.context.value("greeting"); }}}});
    opts.context = {{"greeting", "Hello from the external application"}};
    // Start with a one-node graph and place the host's label in the Viewer panel.
    Object n{{"id", "greet"}, {"contract", ref("host.greeting")}, {"algorithm", ref("hello")}, {"params", Object{}}};
    opts.initialDocument = {{"schemaVersion", 1}, {"id", "external"}, {"nodes", Array{n}}, {"edges", Array{}}};
    Document document{opts.initialDocument};
    opts.initialDocument = document.workspace();
    auto label{new QLabel("Run the greeting")};
    label->setAlignment(Qt::AlignCenter);
    opts.viewer = label;
    QMainWindow host;
    auto editor{new Editor(std::move(opts), &host)};
    host.setCentralWidget(editor);
    // The host updates its widget when the editor delivers the finished report.
    QObject::connect(editor, &Editor::finished, label,
                     [&](Object run)
                     {
                         auto value{run["outputs"].toObject()["greet"].toString()};
                         label->setText(value);
                         if (app.arguments().contains("--verify"))
                             app.exit(value == "Hello from the external application" ? 0 : 1);
                     });
    host.resize(1000, 700);
    host.show();
    if (app.arguments().contains("--verify"))
    {
        QTimer::singleShot(0, editor, &Editor::start);
        QTimer::singleShot(10000, &app, [] { QCoreApplication::exit(2); });
    }
    return app.exec();
}
