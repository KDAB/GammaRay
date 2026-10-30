/*
  modelagenttools.h

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#ifndef GAMMARAY_MODELINSPECTOR_MODELAGENTTOOLS_H
#define GAMMARAY_MODELINSPECTOR_MODELAGENTTOOLS_H

#include <QStringList>

QT_BEGIN_NAMESPACE
class QAbstractItemModel;
QT_END_NAMESPACE

namespace GammaRay {
class Probe;

/*! The model tools of gammaray-agent. */
namespace ModelAgentTools {
void registerTools(Probe *probe);
/*! What QAbstractItemModelTester reported about @p model so far. */
QStringList findings(QAbstractItemModel *model);
}
}

#endif // GAMMARAY_MODELINSPECTOR_MODELAGENTTOOLS_H
