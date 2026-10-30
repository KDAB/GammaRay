/*
  agentqueryinterface.cpp

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "agentqueryinterface.h"

#include <common/objectbroker.h>

using namespace GammaRay;

AgentQueryInterface::AgentQueryInterface(QObject *parent)
    : QObject(parent)
{
    ObjectBroker::registerObject<AgentQueryInterface *>(this);
}

AgentQueryInterface::~AgentQueryInterface() = default;
