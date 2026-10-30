#include "categorymodel.h"
#include "currency.h"
#include "expensemodel.h"

CategoryModel::CategoryModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

ExpenseModel *CategoryModel::source() const
{
    return m_source;
}

void CategoryModel::setSource(ExpenseModel *source)
{
    if (m_source == source)
        return;
    if (m_source)
        disconnect(m_source, nullptr, this, nullptr);
    m_source = source;
    if (m_source)
        connect(m_source, &ExpenseModel::totalChanged, this, &CategoryModel::refresh);
    refresh();
    emit sourceChanged();
}

int CategoryModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_categories.size();
}

QVariant CategoryModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid) || !m_source)
        return {};
    const auto &name = m_categories.at(index.row());
    const qint64 total = m_source->totalForCategory(name);
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return name;
    case TotalRole:
        return total;
    case TotalTextRole:
        return Currency::format(total);
    case ShareRole:
        return m_source->totalCents() > 0 ? double(total) / m_source->totalCents() : 0.0;
    }
    return {};
}

QHash<int, QByteArray> CategoryModel::roleNames() const
{
    return {
        { NameRole, "name" },
        { TotalRole, "total" },
        { TotalTextRole, "totalText" },
        { ShareRole, "share" },
    };
}

void CategoryModel::refresh()
{
    beginResetModel();
    m_categories = m_source ? m_source->categories() : QStringList();
    endResetModel();
}
