#pragma once

#include <QDialog>

class QComboBox;
class QLineEdit;
class QSpinBox;

class NewTaskDialog : public QDialog
{
    Q_OBJECT
public:
    explicit NewTaskDialog(QWidget *parent = nullptr);

    QString title() const;
    int priority() const;
    int workdays() const;

private:
    QLineEdit *m_title;
    QComboBox *m_priority;
    QSpinBox *m_workdays;
};
