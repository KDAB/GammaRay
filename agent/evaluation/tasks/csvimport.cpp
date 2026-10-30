#include "csvimport.h"
#include "taskmodel.h"
#include "workdays.h"

#include <QFile>
#include <QTextStream>

int importTasks(const QString &fileName, TaskModel *model, const QDate &today)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return -1;

    QTextStream stream(&file);
    QVector<Task> tasks;
    while (!stream.atEnd()) {
        const QString line = stream.readLine().trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        const QStringList fields = line.split(QLatin1Char(';'));
        if (fields.size() < 3)
            continue;
        Task task;
        task.title = fields.at(0).trimmed();
        task.priority = qBound(1, fields.at(1).trimmed().toInt(), 3);
        task.due = Workdays::add(today, fields.at(2).trimmed().toInt());
        task.done = fields.size() > 3 && fields.at(3).trimmed().compare(QLatin1String("yes"), Qt::CaseInsensitive) == 0;
        tasks.push_back(task);
    }
    return model->addTasks(tasks);
}
