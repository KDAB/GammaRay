/*
  agentserver.cpp

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "agentserver.h"
#include "agenttools.h"

#include <config-gammaray-version.h>

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalServer>
#include <QLocalSocket>
#include <QPointer>
#include <QTimer>

#include <iostream>
#include <string>
#include <thread>

using namespace GammaRay;

static QByteArray toLine(const QJsonObject &object)
{
    return QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n';
}

AgentServer::AgentServer(QObject *parent)
    : QObject(parent)
    , m_tools(new AgentTools(this))
{
}

AgentServer::~AgentServer() = default;

QString AgentServer::socketName(const QString &session)
{
    return QStringLiteral("gammaray-agent-%1-%2").arg(qEnvironmentVariable("USER", QStringLiteral("user")), session);
}

void AgentServer::serveMcp(FILE *out)
{
    m_mcpOut = out;
    // reading stdin blocks, so it gets a thread of its own that hands each line to the event loop
    std::thread reader([this] {
        std::string line;
        while (std::getline(std::cin, line)) {
            const auto message = QByteArray::fromStdString(line);
            QMetaObject::invokeMethod(this, [this, message] { handleMcpMessage(message); }, Qt::QueuedConnection);
        }
        QMetaObject::invokeMethod(this, [this] {
            // finish what was asked before stdin got closed
            enqueue(QString(), {}, [](const QJsonObject &) { QCoreApplication::quit(); }); }, Qt::QueuedConnection);
    });
    reader.detach();
}

void AgentServer::handleMcpMessage(const QByteArray &line)
{
    if (line.trimmed().isEmpty())
        return;
    QJsonParseError parseError;
    const auto message = QJsonDocument::fromJson(line, &parseError).object();
    const auto id = message.value(QLatin1String("id"));
    const auto method = message.value(QLatin1String("method")).toString();
    const auto params = message.value(QLatin1String("params")).toObject();

    const auto respond = [this, id](const QJsonObject &result) {
        writeMcp({ { QStringLiteral("jsonrpc"), QStringLiteral("2.0") }, { QStringLiteral("id"), id }, { QStringLiteral("result"), result } });
    };
    const auto respondError = [this, id](int code, const QString &text) {
        writeMcp({ { QStringLiteral("jsonrpc"), QStringLiteral("2.0") },
                   { QStringLiteral("id"), id },
                   { QStringLiteral("error"), QJsonObject { { QStringLiteral("code"), code }, { QStringLiteral("message"), text } } } });
    };

    if (parseError.error != QJsonParseError::NoError) {
        writeMcp({ { QStringLiteral("jsonrpc"), QStringLiteral("2.0") },
                   { QStringLiteral("id"), QJsonValue() },
                   { QStringLiteral("error"), QJsonObject { { QStringLiteral("code"), -32700 }, { QStringLiteral("message"), parseError.errorString() } } } });
        return;
    }
    if (id.isUndefined()) // a notification, like notifications/initialized
        return;

    if (method == QLatin1String("initialize")) {
        respond({
            { QStringLiteral("protocolVersion"), params.value(QLatin1String("protocolVersion")).toString(QStringLiteral("2025-06-18")) },
            { QStringLiteral("capabilities"), QJsonObject { { QStringLiteral("tools"), QJsonObject() } } },
            { QStringLiteral("serverInfo"), QJsonObject { { QStringLiteral("name"), QStringLiteral("gammaray-agent") }, { QStringLiteral("version"), QStringLiteral(GAMMARAY_VERSION_STRING) } } },
            { QStringLiteral("instructions"), QStringLiteral("Inspect a running Qt application: launch or attach first, then use the ids that find_objects and object_tree return.") },
        });
    } else if (method == QLatin1String("ping")) {
        respond({ });
    } else if (method == QLatin1String("tools/list")) {
        respond({ { QStringLiteral("tools"), AgentTools::descriptions() } });
    } else if (method == QLatin1String("tools/call")) {
        enqueue(params.value(QLatin1String("name")).toString(), params.value(QLatin1String("arguments")).toObject(),
                [respond](const QJsonObject &result) {
                    const bool isError = result.contains(QLatin1String("error"));
                    const auto text = QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact));
                    respond({ { QStringLiteral("content"), QJsonArray { QJsonObject { { QStringLiteral("type"), QStringLiteral("text") }, { QStringLiteral("text"), text } } } },
                              { QStringLiteral("isError"), isError } });
                });
    } else {
        respondError(-32601, QStringLiteral("unknown method '%1'").arg(method));
    }
}

void AgentServer::writeMcp(const QJsonObject &message)
{
    const auto line = toLine(message);
    fwrite(line.constData(), 1, line.size(), m_mcpOut);
    fflush(m_mcpOut);
}

bool AgentServer::serveSocket(const QString &name)
{
    m_server = new QLocalServer(this);
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    if (!m_server->listen(name)) {
        QLocalSocket probe;
        probe.connectToServer(name);
        if (probe.waitForConnected(500))
            return false; // the session is served already
        // a stale socket file from a daemon that crashed
        QLocalServer::removeServer(name);
        if (!m_server->listen(name))
            return false;
    }
    connect(m_server, &QLocalServer::newConnection, this, [this] {
        auto socket = m_server->nextPendingConnection();
        connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QLocalSocket::readyRead, this, [this, socket] {
            if (!socket->canReadLine())
                return;
            const auto request = QJsonDocument::fromJson(socket->readLine()).object();
            const auto tool = request.value(QLatin1String("tool")).toString();
            QPointer<QLocalSocket> guard(socket);
            enqueue(tool, request.value(QLatin1String("arguments")).toObject(), [this, guard, tool](const QJsonObject &result) {
                // the daemon belongs to one target, stop taking calls before answering, so that
                // a launch right after this starts a new daemon instead of reaching this one
                const bool last = tool == QLatin1String("detach") || tool == QLatin1String("shutdown");
                if (last)
                    m_server->close();
                if (guard) {
                    guard->write(toLine(result));
                    guard->flush();
                    guard->disconnectFromServer();
                }
                if (last)
                    QTimer::singleShot(100, qApp, &QCoreApplication::quit);
            });
        });
    });
    return true;
}

void AgentServer::enqueue(const QString &tool, const QJsonObject &args, const Reply &reply)
{
    m_queue.enqueue({ tool, args, reply });
    QTimer::singleShot(0, this, &AgentServer::processQueue);
}

void AgentServer::processQueue()
{
    // tools run nested event loops while they wait for the probe, don't start the next one there
    if (m_busy || m_queue.isEmpty())
        return;
    m_busy = true;
    const auto request = m_queue.dequeue();
    QJsonObject result;
    if (request.tool == QLatin1String("shutdown"))
        result.insert(QStringLiteral("ok"), true);
    else if (!request.tool.isEmpty())
        result = m_tools->call(request.tool, request.args);
    request.reply(result);
    m_busy = false;
    if (!m_queue.isEmpty())
        QTimer::singleShot(0, this, &AgentServer::processQueue);
}
