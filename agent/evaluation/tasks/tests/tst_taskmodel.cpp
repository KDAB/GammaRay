#include "taskfilterproxy.h"
#include "taskmodel.h"

#include <QAbstractItemModelTester>
#include <QTest>

class TestTaskModel : public QObject
{
    Q_OBJECT
private slots:
    void addTask()
    {
        TaskModel model;
        QAbstractItemModelTester tester(&model);
        model.addTask(QStringLiteral("Write report"), 1, QDate(2026, 3, 2));
        QCOMPARE(model.rowCount(), 1);
        QCOMPARE(model.index(0, TaskModel::TitleColumn).data().toString(), QStringLiteral("Write report"));
        QCOMPARE(model.openCount(), 1);
    }

    void hideCompletedFiltersDoneTasks()
    {
        TaskModel model;
        model.addTask(QStringLiteral("A"), 2, QDate(2026, 3, 2));
        const int row = model.addTask(QStringLiteral("B"), 2, QDate(2026, 3, 3));
        model.setDone(row, true);

        TaskFilterProxy proxy;
        proxy.setSourceModel(&model);
        QCOMPARE(proxy.rowCount(), 2);
        proxy.setHideCompleted(true);
        QCOMPARE(proxy.rowCount(), 1);
    }

    void overdue()
    {
        TaskModel model;
        model.setToday(QDate(2026, 3, 10));
        model.addTask(QStringLiteral("Late"), 2, QDate(2026, 3, 9));
        QCOMPARE(model.index(0, TaskModel::StatusColumn).data().toString(), QStringLiteral("Overdue"));
    }
};

QTEST_GUILESS_MAIN(TestTaskModel)
#include "tst_taskmodel.moc"
