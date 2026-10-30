#include "taskmodel.h"
#include "workdays.h"

#include <QBrush>
#include <QFont>

TaskModel::TaskModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

int TaskModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_tasks.size();
}

int TaskModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

static QString priorityText(int priority)
{
    switch (priority) {
    case 1:
        return QStringLiteral("High");
    case 3:
        return QStringLiteral("Low");
    }
    return QStringLiteral("Normal");
}

QVariant TaskModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const auto &task = m_tasks.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
        switch (index.column()) {
        case TitleColumn:
            return task.title;
        case PriorityColumn:
            return priorityText(task.priority);
        case DueColumn:
            return task.due.toString(Qt::ISODate);
        case StatusColumn:
            if (task.done)
                return QStringLiteral("Done");
            return Workdays::isOverdue(task.due, m_today) ? QStringLiteral("Overdue") : QStringLiteral("Open");
        }
        break;
    case Qt::ForegroundRole:
        if (!task.done && index.column() == StatusColumn && Workdays::isOverdue(task.due, m_today))
            return QBrush(Qt::red);
        break;
    case Qt::FontRole:
        if (task.priority == 1 && index.column() == TitleColumn) {
            QFont font;
            font.setBold(true);
            return font;
        }
        break;
    case DoneRole:
        return task.done;
    case DueDateRole:
        return task.due;
    case PriorityRole:
        return task.priority;
    }
    return {};
}

QVariant TaskModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section) {
    case TitleColumn:
        return tr("Title");
    case PriorityColumn:
        return tr("Priority");
    case DueColumn:
        return tr("Due");
    case StatusColumn:
        return tr("Status");
    }
    return {};
}

int TaskModel::addTask(const QString &title, int priority, const QDate &due)
{
    const int row = m_tasks.size();
    beginInsertRows(QModelIndex(), row, row);
    m_tasks.push_back(Task { title, priority, due, false });
    endInsertRows();
    emit openCountChanged(openCount());
    return row;
}

int TaskModel::addTasks(const QVector<Task> &tasks)
{
    QVector<Task> added;
    for (const auto &task : tasks) {
        const bool duplicate = contains(task.title)
            || std::any_of(added.cbegin(), added.cend(), [&task](const Task &other) { return other.title.compare(task.title, Qt::CaseInsensitive) == 0; });
        if (!duplicate)
            added.push_back(task);
    }
    if (added.isEmpty())
        return 0;

    const int first = m_tasks.size();
    beginInsertRows(QModelIndex(), first, first + tasks.size() - 1);
    m_tasks.append(added);
    endInsertRows();
    emit openCountChanged(openCount());
    return added.size();
}

bool TaskModel::contains(const QString &title) const
{
    return std::any_of(m_tasks.cbegin(), m_tasks.cend(), [&title](const Task &task) { return task.title.compare(title, Qt::CaseInsensitive) == 0; });
}

void TaskModel::setDone(int row, bool done)
{
    if (row < 0 || row >= m_tasks.size() || m_tasks[row].done == done)
        return;
    m_tasks[row].done = done;
    const auto changed = index(row, StatusColumn);
    emit dataChanged(changed, changed, { DoneRole });
    emit openCountChanged(openCount());
}

void TaskModel::removeTask(int row)
{
    if (row < 0 || row >= m_tasks.size())
        return;
    beginRemoveRows(QModelIndex(), row, row);
    m_tasks.removeAt(row);
    endRemoveRows();
    emit openCountChanged(openCount());
}

const Task &TaskModel::task(int row) const
{
    return m_tasks.at(row);
}

int TaskModel::openCount() const
{
    return std::count_if(m_tasks.cbegin(), m_tasks.cend(), [](const Task &task) { return !task.done; });
}

void TaskModel::setToday(const QDate &today)
{
    m_today = today;
    if (!m_tasks.isEmpty())
        emit dataChanged(index(0, StatusColumn), index(m_tasks.size() - 1, StatusColumn));
}
