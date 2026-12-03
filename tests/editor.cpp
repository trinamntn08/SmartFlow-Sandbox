#include <smartflow/Editor.h>
#include <smartflow/Python.h>
#include <QtTest>
#include <QtWidgets>
using namespace smartflow;
class EditorTests:public QObject {
    Q_OBJECT
    QTemporaryDir tmp;
    QString profile() const{return tmp.filePath(QUuid::createUuid().toString()+".json");}
    EditorOptions opts(QString path={}){
        EditorOptions o;o.autosaveFile=path;o.initialDocument=readFile(QString(FIXTURES)+"/../../examples/number.workspace.json");
        auto def=[](QString id,QString title,Object inputs){auto s=ref(id);s["title"]=title;s["inputs"]=inputs;s["output"]=Object{{"port","number"},{"schema","number@1"}};return s;};
        auto src=ref("constant");src["title"]="Constant value";src["parameters"]=Object{{"value",Object{{"default",7}}}};
        o.registry.add({def("number.source","Number source",{}),{{src,[](const Invocation& c){return c.params.value("value");}}}});
        auto py=ref("multiply-python");py["title"]="Python";py["parameters"]=Object{{"factor",Object{{"default",3},{"label","Factor"}}}};
        auto cpp=py;cpp["id"]="multiply-native";cpp["title"]="Native";
        QString root=QString(FIXTURES)+"/../..";
        o.registry.add({def("number.scale","Scale number",{{"number","number@1"}}),{
            {py,pythonOperation(PYTHON,root+"/python/smartflow/worker.py",root+"/tests/slow_step.py","scale")},
            {cpp,[](const Invocation& c){return c.inputs.value("number").toDouble()*c.params.value("factor").toDouble();}}}});
        return o;
    }
    void show(Editor& e){e.resize(1440,940);e.show();QCoreApplication::processEvents();}
    static QWidget* canvas(Editor& e){return e.findChild<QWidget*>("canvas");}
    static void drag(QWidget* c,QPoint a,QPoint b,bool cancel=false){
        QTest::mousePress(c,Qt::LeftButton,{},a);QTest::mouseMove(c,b);if(cancel)QTest::keyClick(c,Qt::Key_Escape);QTest::mouseRelease(c,Qt::LeftButton,{},b);
    }
    static void wheel(QWidget* c,QPoint pt){
        QWheelEvent event(pt,c->mapToGlobal(pt),QPoint(),QPoint(0,-120),Qt::NoButton,{},Qt::NoScrollPhase,false);QApplication::sendEvent(c,&event);
    }
private slots:
    void contextInsertDragDeleteUndo(){
        Editor e(opts());show(e);auto c=canvas(e);QPoint click(280,185);
        QTest::keyClick(c,Qt::Key_Left);wheel(c,click);auto view=e.workspace()["viewport"].toObject();auto z=view["scale"].toDouble();
        QContextMenuEvent menuEvent(QContextMenuEvent::Mouse,click,c->mapToGlobal(click));
        QTimer::singleShot(20,[]{auto m=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(m){QTest::keyClick(m,Qt::Key_Down);QTest::keyClick(m,Qt::Key_Return);}});
        QApplication::sendEvent(c,&menuEvent);QCOMPARE(e.graph()["nodes"].toArray().size(),3);
        auto id=e.workspace()["selection"].toString();auto pos=e.workspace()["positions"].toObject()[id].toObject();
        QVERIFY(qAbs(pos["x"].toDouble()-(click.x()-view["x"].toDouble())/z)<.001);
        QVERIFY(qAbs(pos["y"].toDouble()-(click.y()-view["y"].toDouble())/z)<.001);
        auto point=[&](double x,double y){return QPoint(qRound(x*z+view["x"].toDouble()),qRound(y*z+view["y"].toDouble()));};
        // Drag the original connected source and check both its stable edge and position.
        auto edges=e.graph()["edges"].toArray();drag(c,point(45,34),point(105,74));
        auto before=e.workspace();QCOMPARE(before["selection"].toString(),"source");QCOMPARE(e.graph()["edges"].toArray(),edges);
        QVERIFY(before["positions"].toObject()["source"].toObject()["x"].toDouble()>70);
        QTest::keyClick(c,Qt::Key_Delete);QVERIFY(e.graph()["edges"].toArray().isEmpty());e.undo();
        QCOMPARE(e.graph(),before["graph"].toObject());QCOMPARE(e.workspace()["positions"],before["positions"]);
        e.redo();QCOMPARE(e.graph()["nodes"].toArray().size(),2);QTest::keyClick(c,Qt::Key_Delete);QTest::keyClick(c,Qt::Key_Delete);QCOMPARE(e.graph()["nodes"].toArray().size(),1);
    }
    void wireAndInspector(){
        Editor e(opts());show(e);auto c=canvas(e);auto initial=e.graph();auto wires=initial["edges"];
        // Existing connected input -> its own input from the scale output would form a cycle.
        QTest::mouseClick(c,Qt::LeftButton,{},QPoint(331,71));QTest::mouseClick(c,Qt::LeftButton,{},QPoint(191,71));QCOMPARE(e.graph()["edges"],wires);
        QVERIFY(e.findChild<QLabel*>("banner")->text().contains("cycle"));
        auto combo=[&](QString label){for(auto box:e.findChildren<QComboBox*>())if(box->isVisible()&&box->accessibleName()==label)return box;return static_cast<QComboBox*>(nullptr);};
        auto algorithm=combo("Algorithm");QVERIFY(algorithm);algorithm->setCurrentIndex(1);emit algorithm->activated(1);
        QCOMPARE(findNode(e.graph(),"scale")["algorithm"].toObject()["id"].toString(),"multiply-native");QCOMPARE(e.graph()["edges"],wires);
        auto field=e.findChild<QScrollArea*>()->widget()->findChild<QLineEdit*>("param-factor");QVERIFY(field);
        field->setFocus();field->selectAll();QTest::keyClicks(field,"nope");QTest::keyClick(field,Qt::Key_Return);
        QCOMPARE(findNode(e.graph(),"scale")["params"].toObject()["factor"].toInt(),3);
        bool hasError=false;for(auto l:e.findChildren<QLabel*>())hasError|=l->isVisible()&&l->text()=="Enter a number.";QVERIFY(hasError);
        auto input=combo("number input");QVERIFY(input);input->setCurrentIndex(0);emit input->activated(0);QVERIFY(e.graph()["edges"].toArray().isEmpty());
        drag(c,{161,71},{191,71});QCOMPARE(e.graph()["edges"],wires);
    }
    void restoreAndAutosave(){
        auto file=profile();Object saved;{
            Editor e(opts(file));show(e);auto c=canvas(e);QSignalSpy changes(&e,&Editor::documentChanged);
            drag(c,{60,175},{140,215},true);QCOMPARE(changes.size(),0);
            drag(c,{60,175},{140,215});QCOMPARE(changes.size(),1);
            for(int i=0;i<3;i++)wheel(c,{250,140});
            QCOMPARE(qRound(e.workspace()["viewport"].toObject()["scale"].toDouble()*100),53);
            for(auto w:e.findChildren<QWidget*>()){if(w->accessibleName()=="Resize columns")QTest::keyClick(w,Qt::Key_Right);
                if(w->accessibleName()=="Resize rows")QTest::keyClick(w,Qt::Key_Up);}
            for(auto box:e.findChildren<QComboBox*>())if(box->accessibleName()=="Viewer display"){auto i=box->findData("inspector");box->setCurrentIndex(i);emit box->activated(i);break;}
            saved=e.workspace();QCOMPARE(saved["column"].toInt(),59);QCOMPARE(saved["row"].toInt(),60);QCOMPARE(saved["panels"].toArray()[1].toString(),"inspector");
        }
        Editor first(opts(file));show(first);QCOMPARE(first.workspace(),saved);
        Editor newer(opts(file));show(newer);QTest::keyClick(canvas(newer),Qt::Key_Left);auto latest=newer.workspace();
        QTest::keyClick(canvas(first),Qt::Key_Right);QCOMPARE(readWorkspace(readFile(file),false),latest);
        QFile corrupt(file);QVERIFY(corrupt.open(QIODevice::WriteOnly));corrupt.write("{");corrupt.close();
        Editor recovered(opts(file));show(recovered);QVERIFY(recovered.findChild<QLabel*>("banner")->text().contains("restore"));QTest::keyClick(canvas(recovered),Qt::Key_Left);QCOMPARE(readWorkspace(readFile(file)),recovered.workspace());
    }
    void referenceRoundTrip(){
        Editor e(opts());show(e);auto original=e.workspace();auto w=readFile(QString(FIXTURES)+"/reference-edited.json");QVERIFY(e.loadDocument(w));QCOMPARE(e.workspace(),w);
        QSignalSpy diagnostics(&e,&Editor::diagnostic);e.start();QVERIFY(diagnostics.size()>0);QVERIFY(diagnostics.last()[0].toString().contains("missing contract"));
        QTest::keyClick(canvas(e),Qt::Key_Left);auto expected=w;auto v=w["viewport"].toObject();v["x"]=v["x"].toDouble()+45;expected["viewport"]=v;QCOMPARE(e.workspace(),expected);
        auto output=qEnvironmentVariable("SMARTFLOW_ROUNDTRIP_FILE",tmp.filePath("roundtrip.json"));writeFile(output,e.workspace());QCOMPARE(readWorkspace(readFile(output)),expected);
        e.undo();QCOMPARE(e.graph(),original["graph"].toObject());e.redo();QCOMPARE(e.graph(),w["graph"].toObject());
    }
    void mixedRunCancelError(){
        Editor e(opts());show(e);QSignalSpy done(&e,&Editor::finished);int heartbeats=0;QTimer timer;timer.setInterval(5);connect(&timer,&QTimer::timeout,&e,[&]{++heartbeats;});timer.start();
        e.setInputContext({{"delay",.35}});e.start();QTimer::singleShot(80,&e,&Editor::cancel);QTRY_COMPARE_WITH_TIMEOUT(done.size(),1,5000);
        QCOMPARE(e.lastRun()["phase"].toString(),"cancelled");QVERIFY(heartbeats>1);
        e.start();e.setInputContext({{"delay",.01}});e.start();QTRY_COMPARE_WITH_TIMEOUT(done.size(),2,5000);
        QCOMPARE(e.lastRun()["outputs"].toObject()["scale"].toInt(),21);QTest::qWait(380);QCOMPARE(done.size(),2);
        auto tree=e.findChild<QTreeWidget*>("ganttRows");QVERIFY(tree->topLevelItemCount()==2);
        QTest::mouseClick(tree->viewport(),Qt::LeftButton,{},tree->visualItemRect(tree->topLevelItem(0)).center());QCOMPARE(e.workspace()["selection"].toString(),"source");
        e.setInputContext({{"fail",true}});e.start();QTRY_COMPARE_WITH_TIMEOUT(done.size(),3,5000);
        auto reason=e.lastRun()["nodes"].toObject()["scale"].toObject()["reason"].toString();QVERIFY(reason.contains("deliberate test error"));
        QTest::mouseClick(tree->viewport(),Qt::LeftButton,{},tree->visualItemRect(tree->topLevelItem(1)).center());
        bool visible=false;for(auto l:e.findChildren<QLabel*>())visible|=l->isVisible()&&l->text().contains("deliberate test error");QVERIFY(visible);
    }
};
QTEST_MAIN(EditorTests)
#include "editor.moc"

