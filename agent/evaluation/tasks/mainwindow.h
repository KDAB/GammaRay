#pragma once

#include <QDate>
#include <QMainWindow>

class QCheckBox;
class QLabel;
class QLineEdit;
class QTreeView;
class TaskFilterProxy;
class TaskModel;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(TaskModel *model, QWidget *parent = nullptr);

    void setHideCompleted(bool hide);
    void importFile(const QString &fileName);

private:
    void newTask();
    void markDone();
    void importTasksInteractively();
    void updateStatus();

    TaskModel *m_model;
    TaskFilterProxy *m_proxy;
    QTreeView *m_view;
    QLineEdit *m_filter;
    QCheckBox *m_hideCompleted;
    QLabel *m_status;
};
