#include "mainwindow.h"
#include "taskmodel.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("Tasks"));

    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption importOption(QStringLiteral("import"), QStringLiteral("Import tasks from a file at startup."), QStringLiteral("file"));
    QCommandLineOption hideOption(QStringLiteral("hide-completed"), QStringLiteral("Start with completed tasks hidden."));
    parser.addOption(importOption);
    parser.addOption(hideOption);
    parser.process(app);

    TaskModel model;
    model.setObjectName(QStringLiteral("taskModel"));
    MainWindow window(&model);
    window.setHideCompleted(parser.isSet(hideOption));
    window.show();

    if (parser.isSet(importOption)) {
        const QString fileName = parser.value(importOption);
        QTimer::singleShot(0, &window, [&window, fileName] { window.importFile(fileName); });
    }
    return app.exec();
}
