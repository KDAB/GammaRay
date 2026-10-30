#include "expensemodel.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("Budget"));
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption widthOption(QStringLiteral("width"), QStringLiteral("Initial window width."), QStringLiteral("pixels"), QStringLiteral("900"));
    QCommandLineOption emptyOption(QStringLiteral("empty"), QStringLiteral("Start without the sample expenses."));
    parser.addOption(widthOption);
    parser.addOption(emptyOption);
    parser.process(app);

    ExpenseModel expenses;
    if (!parser.isSet(emptyOption))
        expenses.loadSampleData();

    QQmlApplicationEngine engine;
    engine.setInitialProperties({
        { QStringLiteral("expenses"), QVariant::fromValue(&expenses) },
        { QStringLiteral("width"), parser.value(widthOption).toInt() },
    });
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Budget", "Main");
    return app.exec();
}
