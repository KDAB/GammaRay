/*
  main.cpp

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include <config-gammaray.h>

#include "agentserver.h"
#include "agenttools.h"

#include <client/clientconnectionmanager.h>
#include <common/paths.h>

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QProcess>
#include <QThread>

#include <cstdio>
#include <iostream>

#ifdef Q_OS_WIN
#include <io.h>
#else
#include <unistd.h>
#endif

using namespace GammaRay;

static void usage()
{
    std::cout << "Usage: gammaray-agent [mcp]\n"
                 "       gammaray-agent call [--session <name>] <tool> [<json arguments>]\n"
                 "       gammaray-agent guide | tools\n"
                 "\n"
                 "Inspect a running Qt application for AI agents and scripts.\n"
                 "\n"
                 "  mcp     serve the tools over MCP on stdin and stdout (default)\n"
                 "  call    call one tool and print its JSON result; 'launch' and 'attach' start a\n"
                 "          background session that the following calls use, 'detach' ends it\n"
                 "  guide   how to use the tools\n"
                 "  tools   print the tools and their arguments\n"
                 "\n"
                 "The session name defaults to $GAMMARAY_AGENT_SESSION, or 'default'.\n";
}

// stdout carries the protocol, whatever else ends up there (the launcher reports the server
// address, the target's output, Qt warnings) has to go to stderr instead
static FILE *takeStdout()
{
    fflush(stdout);
#ifdef Q_OS_WIN
    const int fd = _dup(_fileno(stdout));
    _dup2(_fileno(stderr), _fileno(stdout));
    return _fdopen(fd, "w");
#else
    const int fd = dup(STDOUT_FILENO);
    dup2(STDERR_FILENO, STDOUT_FILENO);
    return fdopen(fd, "w");
#endif
}

static int call(const QString &session, const QString &tool, const QJsonObject &args)
{
    const auto name = AgentServer::socketName(session);
    QLocalSocket socket;
    socket.connectToServer(name);
    if (!socket.waitForConnected(1000)) {
        if (tool != QLatin1String("launch") && tool != QLatin1String("attach") && tool != QLatin1String("batch")) {
            std::cout << R"({"error":"no session running, call launch or attach first"})" << std::endl;
            return 1;
        }
        QProcess daemon;
        daemon.setProgram(QCoreApplication::applicationFilePath());
        daemon.setArguments({ QStringLiteral("serve"), QStringLiteral("--session"), session });
        const auto log = QDir::temp().filePath(name + QStringLiteral(".log"));
        daemon.setStandardOutputFile(log);
        daemon.setStandardErrorFile(log);
        daemon.setStandardInputFile(QProcess::nullDevice());
        if (!daemon.startDetached()) {
            std::cout << R"({"error":"starting the session failed"})" << std::endl;
            return 1;
        }
        QElapsedTimer timer;
        timer.start();
        do {
            QThread::msleep(50);
            socket.connectToServer(name);
        } while (!socket.waitForConnected(200) && timer.elapsed() < 10000);
        if (socket.state() != QLocalSocket::ConnectedState) {
            std::cout << R"({"error":"the session didn't start, see )" << qPrintable(log) << R"("})" << std::endl;
            return 1;
        }
    }

    const QJsonObject request { { QStringLiteral("tool"), tool }, { QStringLiteral("arguments"), args } };
    socket.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
    socket.flush();
    QByteArray reply;
    while (!reply.endsWith('\n')) {
        if (!socket.waitForReadyRead(-1))
            break;
        reply += socket.readAll();
    }
    if (reply.isEmpty()) {
        std::cout << R"({"error":"the session ended without an answer"})" << std::endl;
        return 1;
    }
    std::cout << reply.constData() << std::flush;
    return QJsonDocument::fromJson(reply).object().contains(QLatin1String("error")) ? 1 : 0;
}

int main(int argc, char **argv)
{
    QCoreApplication::setOrganizationName(QStringLiteral("KDAB"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("kdab.com"));
    QCoreApplication::setApplicationName(QStringLiteral("GammaRay"));

    QStringList args;
    for (int i = 1; i < argc; ++i)
        args.push_back(QString::fromLocal8Bit(argv[i]));
    const auto mode = args.isEmpty() ? QStringLiteral("mcp") : args.takeFirst();
    QString session = qEnvironmentVariable("GAMMARAY_AGENT_SESSION", QStringLiteral("default"));
    if (args.size() >= 2 && args.first() == QLatin1String("--session")) {
        args.takeFirst();
        session = args.takeFirst();
    }

    if (mode == QLatin1String("-h") || mode == QLatin1String("--help")) {
        usage();
        return 0;
    }
    if (mode == QLatin1String("guide")) {
        std::cout << qPrintable(AgentTools::guide()) << std::endl;
        return 0;
    }
    if (mode == QLatin1String("tools")) {
        std::cout << QJsonDocument(AgentTools::descriptions()).toJson(QJsonDocument::Indented).constData();
        return 0;
    }
    if (mode == QLatin1String("call")) {
        if (args.isEmpty()) {
            usage();
            return 1;
        }
        const auto tool = args.takeFirst();
        QJsonObject toolArgs;
        if (!args.isEmpty()) {
            QJsonParseError error;
            toolArgs = QJsonDocument::fromJson(args.join(QLatin1Char(' ')).toUtf8(), &error).object();
            if (error.error != QJsonParseError::NoError) {
                std::cout << R"({"error":"the arguments aren't a JSON object: )" << qPrintable(error.errorString()) << R"("})" << std::endl;
                return 1;
            }
        }
        QCoreApplication app(argc, argv);
        return call(session, tool, toolArgs);
    }
    if (mode != QLatin1String("mcp") && mode != QLatin1String("serve")) {
        usage();
        return 1;
    }

    FILE *protocolOut = mode == QLatin1String("mcp") ? takeStdout() : nullptr;
    // the client library needs a QApplication, but nothing of it is shown
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    Paths::setRelativeRootPath(GAMMARAY_INVERSE_BIN_DIR);
    ClientConnectionManager::init();

    AgentServer server;
    if (protocolOut) {
        server.serveMcp(protocolOut);
    } else if (!server.serveSocket(AgentServer::socketName(session))) {
        std::cerr << "Can't listen on " << qPrintable(AgentServer::socketName(session)) << std::endl;
        return 1;
    }
    return app.exec();
}
