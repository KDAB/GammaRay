#include "taskfilterproxy.h"
#include "taskmodel.h"

TaskFilterProxy::TaskFilterProxy(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    setFilterCaseSensitivity(Qt::CaseInsensitive);
    setFilterKeyColumn(TaskModel::TitleColumn);
    setDynamicSortFilter(true);
}

bool TaskFilterProxy::hideCompleted() const
{
    return m_hideCompleted;
}

void TaskFilterProxy::setHideCompleted(bool hide)
{
    if (m_hideCompleted == hide)
        return;
    m_hideCompleted = hide;
    invalidateRowsFilter();
}

bool TaskFilterProxy::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    if (m_hideCompleted) {
        const auto index = sourceModel()->index(sourceRow, TaskModel::StatusColumn, sourceParent);
        if (index.data(TaskModel::DoneRole).toBool())
            return false;
    }
    return QSortFilterProxyModel::filterAcceptsRow(sourceRow, sourceParent);
}

bool TaskFilterProxy::lessThan(const QModelIndex &left, const QModelIndex &right) const
{
    if (left.column() == TaskModel::DueColumn)
        return left.data(TaskModel::DueDateRole).toDate() < right.data(TaskModel::DueDateRole).toDate();
    if (left.column() == TaskModel::PriorityColumn)
        return left.data(TaskModel::PriorityRole).toInt() < right.data(TaskModel::PriorityRole).toInt();
    return QSortFilterProxyModel::lessThan(left, right);
}
