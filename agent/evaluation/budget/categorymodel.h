#pragma once

#include <QAbstractListModel>
#include <QPointer>
#include <QtQml/qqmlregistration.h>

#include "expensemodel.h"

// Totals per category, for the summary page.
class CategoryModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(ExpenseModel *source READ source WRITE setSource NOTIFY sourceChanged)
public:
    enum Roles
    {
        NameRole = Qt::UserRole + 1,
        TotalRole,
        TotalTextRole,
        ShareRole,
    };

    explicit CategoryModel(QObject *parent = nullptr);

    ExpenseModel *source() const;
    void setSource(ExpenseModel *source);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

signals:
    void sourceChanged();

private:
    void refresh();

    QPointer<ExpenseModel> m_source;
    QStringList m_categories;
};
