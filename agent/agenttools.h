/*
  agenttools.h

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#ifndef GAMMARAY_AGENT_AGENTTOOLS_H
#define GAMMARAY_AGENT_AGENTTOOLS_H

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>

namespace GammaRay {
class AgentSession;

/*! The tools offered to agents. Each takes and returns a JSON object. The session tools run here,
 *  all others are answered by the probe in one round trip (see AgentQuery).
 */
class AgentTools : public QObject
{
    Q_OBJECT
public:
    explicit AgentTools(QObject *parent = nullptr);
    ~AgentTools() override;

    /*! Name, description and input schema of each tool, as MCP's tools/list wants them. */
    static QJsonArray descriptions();
    /*! How to use the tools, for agents. */
    static QString guide();
    static QJsonObject error(const QString &message);

    QJsonObject call(const QString &name, const QJsonObject &args);

private:
    QJsonObject batch(const QJsonObject &args);
    QJsonObject askProbe(const QString &tool, const QJsonObject &args);
    QJsonObject output(const QJsonObject &args) const;
    QJsonObject restart();

    AgentSession *m_session;
    QJsonObject m_launchArgs;
    quint64 m_lastQuery = 0;
};
}

#endif // GAMMARAY_AGENT_AGENTTOOLS_H
