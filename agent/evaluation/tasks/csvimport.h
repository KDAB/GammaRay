#pragma once

#include <QDate>
#include <QString>

class TaskModel;

// Imports lines of "title;priority;workdays until due;done" into the model.
// Returns the number of imported tasks, or -1 if the file can't be read.
int importTasks(const QString &fileName, TaskModel *model, const QDate &today);
