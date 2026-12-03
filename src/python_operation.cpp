#include <smartflow/Python.h>
#include <QJsonDocument>
#include <QProcess>
#include <stdexcept>
namespace smartflow {
Operation pythonOperation(QString interpreter,QString worker,QString moduleFile,QString function){
    return [=](const Invocation& call)->QJsonValue{
        QProcess child;child.setProgram(interpreter);child.setArguments({"-I","-u",worker,moduleFile,function});
        child.start();if(!child.waitForStarted())throw std::runtime_error(child.errorString().toStdString());
        child.write(QJsonDocument(Object{{"inputs",call.inputs},{"params",call.params},{"context",call.context}}).toJson(QJsonDocument::Compact));
        child.closeWriteChannel();
        while(child.state()!=QProcess::NotRunning&&!child.waitForFinished(15)){
            if(call.cancelled()){child.kill();child.waitForFinished();return {};}
        }
        if(child.exitStatus()!=QProcess::NormalExit||child.exitCode()!=0)throw std::runtime_error(child.readAllStandardError().right(4096).toStdString());
        auto reply=QJsonDocument::fromJson(child.readAllStandardOutput()).object();
        if(!reply.contains("value"))throw std::runtime_error("Python worker returned an invalid response.");
        return reply["value"];
    };
}
}

