#pragma once

#include <QAbstractTableModel>
#include <QDate>
#include <QVector>

struct Task
{
    QString title;
    int priority = 2; // 1 high, 2 normal, 3 low
    QDate due;
    bool done = false;
};

class TaskModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Columns
    {
        TitleColumn,
        PriorityColumn,
        DueColumn,
        StatusColumn,
        ColumnCount
    };
    enum Roles
    {
        DoneRole = Qt::UserRole + 1,
        DueDateRole,
        PriorityRole,
    };

    explicit TaskModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

    int addTask(const QString &title, int priority, const QDate &due);
    // adds the tasks whose titles aren't in the list yet, returns how many were added
    int addTasks(const QVector<Task> &tasks);
    bool contains(const QString &title) const;
    void setDone(int row, bool done);
    void removeTask(int row);
    const Task &task(int row) const;
    int openCount() const;
    void setToday(const QDate &today);

signals:
    void openCountChanged(int count);

private:
    QVector<Task> m_tasks;
    QDate m_today = QDate::currentDate();
};
