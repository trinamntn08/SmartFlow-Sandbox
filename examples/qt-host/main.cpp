#include <smartflow/workspaceData.h>
#include <smartflow/workflowWorkspaceWidget.h>
#include <smartflow/stepRegistry.h>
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
    WorkflowWorkspaceWidgetOptions opts;
    opts.registry.add({step, {{alg, [](const Invocation& c) { return c.context.value("greeting"); }}}});
    opts.context = {{"greeting", "Hello from the external application"}};
    // Start with a one-node graph and place the host's label in the Viewer panel.
    Object n{{"id", "greet"}, {"contract", ref("host.greeting")}, {"algorithm", ref("hello")}, {"params", Object{}}};
    opts.initialWorkflowData = {{"schemaVersion", 1}, {"id", "external"}, {"nodes", Array{n}}, {"edges", Array{}}};
    WorkspaceData savedWorkspace{opts.initialWorkflowData};
    opts.initialWorkflowData = savedWorkspace.workspace();
    auto label{new QLabel("Run the greeting")};
    label->setAlignment(Qt::AlignCenter);
    label->setTextFormat(Qt::PlainText);
    opts.viewer = label;
    QMainWindow host;
    auto editor{new WorkflowWorkspaceWidget(std::move(opts), &host)};
    host.setCentralWidget(editor);
    // The host updates its widget when the editor delivers the finished report.
    QObject::connect(editor, &WorkflowWorkspaceWidget::finished, label,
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
        QTimer::singleShot(0, editor, &WorkflowWorkspaceWidget::start);
        QTimer::singleShot(10000, &app, [] { QCoreApplication::exit(2); });
    }
    return app.exec();
}
