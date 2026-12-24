#include "support.h"
#include <QApplication>
#include <QFileInfo>
#include <QMetaMethod>
#include <cstdio>
#include <utility>

// workspace-test [area...] [test...] [Qt Test options]
// Runs every area, or only the named areas and tests. -functions lists them.
// For multiple areas, -o report.xml,xunitxml writes report.<area>.xml for each area.
// A single area uses the given filename, and stdout destinations keep their usual behavior.

static QStringList testsOf(const QObject& object)
{
    static const QStringList hooks{"initTestCase", "cleanupTestCase", "init", "cleanup"};
    QStringList names;
    const QMetaObject& meta{*object.metaObject()};
    for (int index{meta.methodOffset()}; index < meta.methodCount(); ++index)
    {
        const QMetaMethod method{meta.method(index)};
        const QString name{QString::fromLatin1(method.name())};
        if (method.methodType() == QMetaMethod::Slot && method.access() == QMetaMethod::Private &&
            !hooks.contains(name) && !name.endsWith("_data"))
            names << name;
    }
    return names;
}

static QStringList outputOptions(QStringList options, const QString& area)
{
    for (qsizetype index{1}; index + 1 < options.size(); ++index)
    {
        if (options[index] != "-o")
            continue;
        QString& destination{options[++index]};
        const qsizetype separator{destination.lastIndexOf(',')};
        QString filename{separator < 0 ? destination : destination.left(separator)};
        if (filename.isEmpty() || filename == "-")
            continue;
        const QString suffix{QFileInfo(filename).suffix()};
        const qsizetype position{suffix.isEmpty() ? filename.size() : filename.size() - suffix.size() - 1};
        filename.insert(position, "." + area);
        if (separator >= 0)
            filename += destination.mid(separator);
        destination = std::move(filename);
    }
    return options;
}

int main(int argc, char* argv[])
{
    QApplication app{argc, argv};
    QApplication::setAttribute(Qt::AA_Use96Dpi);
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);

    const QMap<QString, MakeTests>& areas{testAreas()};
    const QStringList options{app.arguments()};
    if (options.contains("-functions"))
    {
        for (const QString& area : areas.keys())
            for (const QString& test : testsOf(*areas[area]()))
                std::printf("%s %s()\n", qPrintable(area), qPrintable(test));
        return 0;
    }

    // Give each test class only its own selectors, including any Qt Test data row tags.
    QMap<QString, QStringList> chosen;
    QStringList selectors;
    QStringList candidates;
    // A filename can have the same name as a test or area.
    for (qsizetype index{1}; index < options.size(); ++index)
    {
        if (options[index] == "-o")
            ++index;
        else
            candidates << options[index];
    }
    for (const QString& area : areas.keys())
    {
        const bool whole{candidates.contains(area)};
        const QStringList tests{testsOf(*areas[area]())};
        QStringList selected;
        for (const QString& argument : std::as_const(candidates))
        {
            if (!tests.contains(argument.section(':', 0, 0)))
                continue;
            selected << argument;
            selectors << argument;
        }
        if (whole || !selected.isEmpty())
            chosen[area] = whole ? QStringList{} : selected;
    }
    QStringList testOptions{options.first()};
    for (qsizetype index{1}; index < options.size(); ++index)
    {
        const QString& argument{options[index]};
        if (argument == "-o" && index + 1 < options.size())
            testOptions << argument << options[++index];
        else if (!chosen.contains(argument) && !selectors.contains(argument))
            testOptions << argument;
    }

    const QStringList selectedAreas{chosen.isEmpty() ? areas.keys() : chosen.keys()};
    int failures{0};
    for (const QString& area : selectedAreas)
    {
        const QStringList areaOptions{selectedAreas.size() == 1 ? testOptions : outputOptions(testOptions, area)};
        failures += QTest::qExec(areas[area]().get(), areaOptions + chosen.value(area));
    }
    return qMin(failures, 100);
}
