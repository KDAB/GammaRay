#include "expensemodel.h"
#include "currency.h"

#include <algorithm>

ExpenseModel::ExpenseModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int ExpenseModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_expenses.size();
}

QVariant ExpenseModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const auto &expense = m_expenses.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case DescriptionRole:
        return expense.description;
    case CategoryRole:
        return expense.category;
    case AmountRole:
        return expense.cents;
    case AmountTextRole:
        return Currency::format(expense.cents);
    case DateRole:
        return expense.date;
    }
    return {};
}

bool ExpenseModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return false;
    auto &expense = m_expenses[index.row()];
    switch (role) {
    case DescriptionRole:
        expense.description = value.toString();
        break;
    case CategoryRole:
        expense.category = value.toString();
        break;
    case AmountRole:
        expense.cents = value.toLongLong();
        recalculateTotal();
        break;
    default:
        return false;
    }
    emit dataChanged(index, index, { role });
    return true;
}

Qt::ItemFlags ExpenseModel::flags(const QModelIndex &index) const
{
    if (!index.isValid())
        return QAbstractListModel::flags(index);
    return QAbstractListModel::flags(index) | Qt::ItemIsEditable;
}

QHash<int, QByteArray> ExpenseModel::roleNames() const
{
    return {
        { DescriptionRole, "description" },
        { CategoryRole, "category" },
        { AmountRole, "amount" },
        { AmountTextRole, "amountText" },
        { DateRole, "date" },
    };
}

qint64 ExpenseModel::totalCents() const
{
    return m_totalCents;
}

QString ExpenseModel::totalText() const
{
    return Currency::format(m_totalCents);
}

qint64 ExpenseModel::totalForCategory(const QString &category) const
{
    qint64 sum = 0;
    for (const auto &expense : m_expenses) {
        if (expense.category == category)
            sum += expense.cents;
    }
    return sum;
}

void ExpenseModel::addExpense(const QString &description, const QString &category, const QString &amount,
                              const QDate &date)
{
    bool ok = false;
    const qint64 cents = Currency::parse(amount, &ok);
    if (!ok || description.trimmed().isEmpty())
        return;

    // keep the list sorted by date, newest first
    const auto it = std::find_if(m_expenses.begin(), m_expenses.end(),
                                 [&date](const Expense &e) { return e.date < date; });
    const int row = std::distance(m_expenses.begin(), it);
    beginInsertRows(QModelIndex(), row, row);
    m_expenses.insert(row, Expense { description.trimmed(), category, cents, date });
    endInsertRows();
    recalculateTotal();
    emit countChanged();
}

void ExpenseModel::removeExpense(int row)
{
    if (row < 0 || row >= m_expenses.size())
        return;
    beginRemoveRows(QModelIndex(), row, row);
    m_expenses.removeAt(row);
    endRemoveRows();
    emit countChanged();
    emit totalChanged();
}

QStringList ExpenseModel::categories() const
{
    return { QStringLiteral("Food"), QStringLiteral("Transport"), QStringLiteral("Housing"),
             QStringLiteral("Leisure"), QStringLiteral("Other") };
}

void ExpenseModel::recalculateTotal()
{
    qint64 total = 0;
    for (const auto &expense : std::as_const(m_expenses))
        total += expense.cents;
    if (total == m_totalCents)
        return;
    m_totalCents = total;
    emit totalChanged();
}

void ExpenseModel::loadSampleData()
{
    const QDate today = QDate::currentDate();
    addExpense(QStringLiteral("Groceries"), QStringLiteral("Food"), QStringLiteral("54.20"), today);
    addExpense(QStringLiteral("Bus pass"), QStringLiteral("Transport"), QStringLiteral("49.00"), today.addDays(-1));
    addExpense(QStringLiteral("Rent"), QStringLiteral("Housing"), QStringLiteral("950.00"), today.addDays(-3));
    addExpense(QStringLiteral("Cinema"), QStringLiteral("Leisure"), QStringLiteral("12.50"), today.addDays(-4));
    addExpense(QStringLiteral("Bakery"), QStringLiteral("Food"), QStringLiteral("6.80"), today.addDays(-6));
}
