/*
  agentqueryinterface.h

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#ifndef GAMMARAY_AGENTQUERYINTERFACE_H
#define GAMMARAY_AGENTQUERYINTERFACE_H

#include <QObject>

namespace GammaRay {

/*! Questions of gammaray-agent, answered by the probe in one round trip.
 *  Requests and answers are JSON objects; @p id pairs an answer with its request.
 */
class AgentQueryInterface : public QObject
{
    Q_OBJECT
public:
    explicit AgentQueryInterface(QObject *parent = nullptr);
    ~AgentQueryInterface() override;

public slots:
    virtual void query(quint64 id, const QString &tool, const QByteArray &arguments) = 0;

signals:
    void answered(quint64 id, const QByteArray &result);
};
}

QT_BEGIN_NAMESPACE
Q_DECLARE_INTERFACE(GammaRay::AgentQueryInterface, "com.kdab.GammaRay.AgentQueryInterface")
QT_END_NAMESPACE

#endif // GAMMARAY_AGENTQUERYINTERFACE_H
