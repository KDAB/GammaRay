/*
  modelfetcher.cpp

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "modelfetcher.h"

#include <common/remotemodelroles.h>

#include <QAbstractItemModel>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QThread>

using namespace GammaRay;

namespace {
// counts the change notifications of a model, which is how we notice that answers from the
// probe arrived: RemoteModel has no API telling whether a request is still pending
class ChangeCounter
{
public:
    explicit ChangeCounter(QAbstractItemModel *model)
    {
        const auto count = [this] { ++m_changes; };
        m_connections = {
            QObject::connect(model, &QAbstractItemModel::rowsInserted, count),
            QObject::connect(model, &QAbstractItemModel::rowsRemoved, count),
            QObject::connect(model, &QAbstractItemModel::rowsMoved, count),
            QObject::connect(model, &QAbstractItemModel::columnsInserted, count),
            QObject::connect(model, &QAbstractItemModel::columnsRemoved, count),
            QObject::connect(model, &QAbstractItemModel::dataChanged, count),
            QObject::connect(model, &QAbstractItemModel::headerDataChanged, count),
            QObject::connect(model, &QAbstractItemModel::layoutChanged, count),
            QObject::connect(model, &QAbstractItemModel::modelReset, count),
        };
    }
    ~ChangeCounter()
    {
        for (const auto &connection : std::as_const(m_connections))
            QObject::disconnect(connection);
    }

    quint64 changes() const
    {
        return m_changes;
    }

private:
    QList<QMetaObject::Connection> m_connections;
    quint64 m_changes = 0;
};

void processEventsFor(int ms)
{
    QElapsedTimer timer;
    timer.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        if (timer.elapsed() < ms)
            QThread::msleep(1);
    } while (timer.elapsed() < ms);
}

bool isPending(const QModelIndex &index)
{
    const auto state = index.data(RemoteModelRole::LoadingState).value<RemoteModelNodeState::NodeStates>();
    return state & (RemoteModelNodeState::Empty | RemoteModelNodeState::Loading);
}

// requests everything we want, returns whether something is still being loaded
bool touch(QAbstractItemModel *model, const QModelIndex &parent, int depth, int maxRows, int firstRow = 0)
{
    bool pending = false;
    const int rows = std::min(model->rowCount(parent), firstRow + maxRows);
    const int columns = model->columnCount(parent);
    for (int row = firstRow; row < rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            const auto index = model->index(row, column, parent);
            index.data(); // triggers the request
            pending |= isPending(index);
        }
        if (depth > 1)
            pending |= touch(model, model->index(row, 0, parent), depth - 1, maxRows);
    }
    return pending;
}
}

bool ModelFetcher::waitUntilQuiet(QAbstractItemModel *model, int quietMs, int timeoutMs)
{
    ChangeCounter counter(model);
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        const auto before = counter.changes();
        processEventsFor(quietMs);
        if (counter.changes() == before)
            return true;
    }
    return false;
}

bool ModelFetcher::waitForChange(QAbstractItemModel *model, int timeoutMs)
{
    ChangeCounter counter(model);
    QElapsedTimer timer;
    timer.start();
    while (counter.changes() == 0 && timer.elapsed() < timeoutMs)
        processEventsFor(5);
    return counter.changes() > 0;
}

bool ModelFetcher::fetch(QAbstractItemModel *model, const QModelIndex &parent, int depth, int maxRows, int firstRow,
                         int timeoutMs)
{
    // A row count that isn't known yet reads as 0 and its answer arrives as rowsInserted, so only
    // stop after a pass that requested nothing and a quiet period without any change.
    ChangeCounter counter(model);
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        const auto before = counter.changes();
        const bool pending = touch(model, parent, depth, maxRows, firstRow);
        processEventsFor(pending ? 10 : 40);
        if (!pending && counter.changes() == before)
            return true;
    }
    return false;
}
