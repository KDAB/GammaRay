#include "mainwindow.h"
#include "csvimport.h"
#include "newtaskdialog.h"
#include "taskfilterproxy.h"
#include "taskmodel.h"
#include "workdays.h"

#include <QCheckBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QStatusBar>
#include <QToolBar>
#include <QTreeView>
#include <QVBoxLayout>

MainWindow::MainWindow(TaskModel *model, QWidget *parent)
    : QMainWindow(parent)
    , m_model(model)
    , m_proxy(new TaskFilterProxy(this))
    , m_view(new QTreeView(this))
    , m_filter(new QLineEdit(this))
    , m_hideCompleted(new QCheckBox(tr("Hide completed"), this))
    , m_status(new QLabel(this))
{
    setWindowTitle(tr("Tasks"));
    m_proxy->setObjectName(QStringLiteral("taskFilter"));
    m_proxy->setSourceModel(m_model);

    m_view->setObjectName(QStringLiteral("taskView"));
    m_view->setModel(m_proxy);
    m_view->setRootIsDecorated(false);
    m_view->setSortingEnabled(true);
    m_view->sortByColumn(TaskModel::DueColumn, Qt::AscendingOrder);
    m_view->header()->setSectionResizeMode(TaskModel::TitleColumn, QHeaderView::Stretch);

    m_filter->setObjectName(QStringLiteral("filterEdit"));
    m_filter->setPlaceholderText(tr("Filter by title"));
    connect(m_filter, &QLineEdit::textChanged, m_proxy, &QSortFilterProxyModel::setFilterFixedString);

    m_hideCompleted->setObjectName(QStringLiteral("hideCompleted"));
    connect(m_hideCompleted, &QCheckBox::toggled, m_proxy, &TaskFilterProxy::setHideCompleted);

    auto toolBar = addToolBar(tr("Tasks"));
    toolBar->setObjectName(QStringLiteral("mainToolBar"));
    toolBar->addAction(tr("New task"), this, &MainWindow::newTask);
    toolBar->addAction(tr("Mark done"), this, &MainWindow::markDone);
    toolBar->addAction(tr("Import…"), this, &MainWindow::importTasksInteractively);

    auto filterRow = new QHBoxLayout;
    filterRow->addWidget(m_filter);
    filterRow->addWidget(m_hideCompleted);

    auto central = new QWidget(this);
    auto layout = new QVBoxLayout(central);
    layout->addLayout(filterRow);
    layout->addWidget(m_view);
    setCentralWidget(central);

    m_status->setObjectName(QStringLiteral("statusLabel"));
    statusBar()->addPermanentWidget(m_status);
    connect(m_model, &TaskModel::openCountChanged, this, &MainWindow::updateStatus);
    connect(m_proxy, &QAbstractItemModel::rowsInserted, this, &MainWindow::updateStatus);
    connect(m_proxy, &QAbstractItemModel::rowsRemoved, this, &MainWindow::updateStatus);
    updateStatus();
    resize(720, 480);
}

void MainWindow::setHideCompleted(bool hide)
{
    m_hideCompleted->setChecked(hide);
}

void MainWindow::importFile(const QString &fileName)
{
    const int count = importTasks(fileName, m_model, QDate::currentDate());
    if (count < 0)
        QMessageBox::warning(this, tr("Import failed"), tr("Can't read %1").arg(fileName));
    else
        statusBar()->showMessage(tr("Imported %n task(s)", nullptr, count), 5000);
}

void MainWindow::newTask()
{
    NewTaskDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted || dialog.title().isEmpty())
        return;
    m_model->addTask(dialog.title(), dialog.priority(), Workdays::add(QDate::currentDate(), dialog.workdays()));
}

void MainWindow::markDone()
{
    const auto current = m_proxy->mapToSource(m_view->currentIndex());
    if (current.isValid())
        m_model->setDone(current.row(), true);
}

void MainWindow::importTasksInteractively()
{
    const auto fileName = QFileDialog::getOpenFileName(this, tr("Import tasks"), QString(), tr("Task lists (*.csv *.txt)"));
    if (!fileName.isEmpty())
        importFile(fileName);
}

void MainWindow::updateStatus()
{
    m_status->setText(tr("%1 open, %2 shown").arg(m_model->openCount()).arg(m_proxy->rowCount()));
}
