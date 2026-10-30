#pragma once

#include <QAbstractListModel>
#include <QDate>
#include <QVector>
#include <QtQml/qqmlregistration.h>

struct Expense
{
    QString description;
    QString category;
    qint64 cents = 0;
    QDate date;
};

class ExpenseModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(qint64 totalCents READ totalCents NOTIFY totalChanged)
    Q_PROPERTY(QString totalText READ totalText NOTIFY totalChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
public:
    enum Roles
    {
        DescriptionRole = Qt::UserRole + 1,
        CategoryRole,
        AmountRole,
        AmountTextRole,
        DateRole,
    };
    Q_ENUM(Roles)

    explicit ExpenseModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role) override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QHash<int, QByteArray> roleNames() const override;

    qint64 totalCents() const;
    QString totalText() const;
    qint64 totalForCategory(const QString &category) const;

    Q_INVOKABLE void addExpense(const QString &description, const QString &category, const QString &amount,
                                const QDate &date = QDate::currentDate());
    Q_INVOKABLE void removeExpense(int row);
    Q_INVOKABLE QStringList categories() const;

    void loadSampleData();

signals:
    void totalChanged();
    void countChanged();

private:
    void recalculateTotal();

    QVector<Expense> m_expenses;
    qint64 m_totalCents = 0;
};
