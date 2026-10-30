#include "newtaskdialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QSpinBox>

NewTaskDialog::NewTaskDialog(QWidget *parent)
    : QDialog(parent)
    , m_title(new QLineEdit(this))
    , m_priority(new QComboBox(this))
    , m_workdays(new QSpinBox(this))
{
    setWindowTitle(tr("New task"));
    m_title->setObjectName(QStringLiteral("titleEdit"));
    m_priority->setObjectName(QStringLiteral("priorityBox"));
    m_priority->addItems({ tr("High"), tr("Normal"), tr("Low") });
    m_priority->setCurrentIndex(1);
    m_workdays->setObjectName(QStringLiteral("workdaysBox"));
    m_workdays->setRange(0, 60);
    m_workdays->setValue(5);
    m_workdays->setSuffix(tr(" workdays"));

    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto layout = new QFormLayout(this);
    layout->addRow(tr("Title"), m_title);
    layout->addRow(tr("Priority"), m_priority);
    layout->addRow(tr("Due in"), m_workdays);
    layout->addRow(buttons);
}

QString NewTaskDialog::title() const
{
    return m_title->text().trimmed();
}

int NewTaskDialog::priority() const
{
    return m_priority->currentIndex() + 1;
}

int NewTaskDialog::workdays() const
{
    return m_workdays->value();
}
