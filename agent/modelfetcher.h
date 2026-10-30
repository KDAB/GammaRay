/*
  modelfetcher.h

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#ifndef GAMMARAY_AGENT_MODELFETCHER_H
#define GAMMARAY_AGENT_MODELFETCHER_H

#include <QModelIndex>

QT_BEGIN_NAMESPACE
class QAbstractItemModel;
QT_END_NAMESPACE

namespace GammaRay {
namespace ModelFetcher {

/*! Runs the event loop until @p model hasn't changed for @p quietMs, or @p timeoutMs passed.
 *  Returns false on timeout.
 */
bool waitUntilQuiet(QAbstractItemModel *model, int quietMs, int timeoutMs);

/*! Runs the event loop until @p model changes in any way, or @p timeoutMs passed. */
bool waitForChange(QAbstractItemModel *model, int timeoutMs);

/*! Loads the rows below @p parent of a RemoteModel, and their data, synchronously.
 *  @p depth is the number of levels to load below @p parent, 1 loads only its rows.
 *  At most @p maxRows rows are loaded per parent, below @p parent starting at @p firstRow.
 *  Returns false on timeout.
 */
bool fetch(QAbstractItemModel *model, const QModelIndex &parent, int depth, int maxRows, int firstRow = 0,
           int timeoutMs = 10000);
}
}

#endif // GAMMARAY_AGENT_MODELFETCHER_H
