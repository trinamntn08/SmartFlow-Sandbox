#pragma once
#include "Flow.h"
#include <QWidget>
namespace smartflow {
struct EditorOptions {
    Registry registry;
    QMap<QString, Object> presets;
    Object initialDocument, context;
    QString autosaveFile, viewerTitle = "Viewer";
    QWidget* viewer = nullptr;
    QWidget* results = nullptr;
};
class Editor final : public QWidget {
    Q_OBJECT
  public:
    explicit Editor(EditorOptions options, QWidget* parent = nullptr);
    ~Editor() override;
    Object graph() const;
    Object workspace() const;
    Object lastRun() const;
    bool loadDocument(Object document);
    void setInputContext(Object context);
  public slots:
    void start();
    void cancel();
    void undo();
    void redo();
  signals:
    void documentChanged(QJsonObject workspace);
    void selectionChanged(QString node);
    void progress(QJsonObject snapshot);
    void finished(QJsonObject snapshot);
    void diagnostic(QString message);

  private:
    struct State;
    std::unique_ptr<State> d;
};
} // namespace smartflow
