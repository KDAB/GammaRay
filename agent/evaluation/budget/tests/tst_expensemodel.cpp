#include "expensemodel.h"

#include <QAbstractItemModelTester>
#include <QSignalSpy>
#include <QTest>

class TestExpenseModel : public QObject
{
    Q_OBJECT
private slots:
    void addKeepsNewestFirst()
    {
        ExpenseModel model;
        QAbstractItemModelTester tester(&model);
        model.addExpense(QStringLiteral("Old"), QStringLiteral("Food"), QStringLiteral("1.00"), QDate(2026, 1, 1));
        model.addExpense(QStringLiteral("New"), QStringLiteral("Food"), QStringLiteral("2.00"), QDate(2026, 2, 1));
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(model.index(0).data(ExpenseModel::DescriptionRole).toString(), QStringLiteral("New"));
    }

    void addUpdatesTotal()
    {
        ExpenseModel model;
        QSignalSpy spy(&model, &ExpenseModel::totalChanged);
        model.addExpense(QStringLiteral("Lunch"), QStringLiteral("Food"), QStringLiteral("12.30"));
        QCOMPARE(model.totalCents(), 1230);
        QCOMPARE(spy.count(), 1);
    }

    void rejectsInvalidAmounts()
    {
        ExpenseModel model;
        model.addExpense(QStringLiteral("Lunch"), QStringLiteral("Food"), QStringLiteral("abc"));
        model.addExpense(QStringLiteral("Lunch"), QStringLiteral("Food"), QStringLiteral("-3"));
        QCOMPARE(model.rowCount(), 0);
    }
};

QTEST_GUILESS_MAIN(TestExpenseModel)
#include "tst_expensemodel.moc"
