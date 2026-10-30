/*
  agentserver.h

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#ifndef GAMMARAY_AGENT_AGENTSERVER_H
#define GAMMARAY_AGENT_AGENTSERVER_H

#include <QJsonObject>
#include <QObject>
#include <QQueue>

#include <cstdio>
#include <functional>

QT_BEGIN_NAMESPACE
class QLocalServer;
QT_END_NAMESPACE

namespace GammaRay {
class AgentTools;

/*! Takes tool calls from MCP clients on stdin and stdout, or as JSON lines on a local socket for
 *  the command line, and runs them one after the other.
 */
class AgentServer : public QObject
{
    Q_OBJECT
public:
    explicit AgentServer(QObject *parent = nullptr);
    ~AgentServer() override;

    /*! Serves MCP on stdin and @p out. */
    void serveMcp(FILE *out);
    /*! Serves JSON commands on the local socket @p name. */
    bool serveSocket(const QString &name);

    static QString socketName(const QString &session);

private:
    using Reply = std::function<void(const QJsonObject &)>;
    struct Request
    {
        QString tool;
        QJsonObject args;
        Reply reply;
    };

    void handleMcpMessage(const QByteArray &line);
    void writeMcp(const QJsonObject &message);
    void enqueue(const QString &tool, const QJsonObject &args, const Reply &reply);
    void processQueue();

    AgentTools *m_tools;
    QLocalServer *m_server = nullptr;
    FILE *m_mcpOut = nullptr;
    QQueue<Request> m_queue;
    bool m_busy = false;
};
}

#endif // GAMMARAY_AGENT_AGENTSERVER_H
