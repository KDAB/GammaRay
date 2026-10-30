/*
  agentsession.cpp

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "agentsession.h"
#include "agenttools.h"

#include <client/clientconnectionmanager.h>
#include <launcher/core/launcher.h>
#include <launcher/core/launchoptions.h>
#include <launcher/core/probeabi.h>
#include <launcher/core/probeabidetector.h>
#include <launcher/core/probefinder.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QProcessEnvironment>
#include <QScopeGuard>
#include <QTcpServer>
#include <QThread>
#include <QUrl>

using namespace GammaRay;

static const int MaxOutputLines = 500;

static quint16 freeLocalPort()
{
    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost, 0))
        return 0;
    return server.serverPort();
}

template<typename Predicate>
static bool waitFor(Predicate done, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (!done()) {
        if (timer.elapsed() > timeoutMs)
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    return true;
}

AgentSession::AgentSession(QObject *parent)
    : QObject(parent)
{
}

AgentSession::~AgentSession()
{
    if (m_launched && m_launcher && m_state == Connected)
        m_launcher->stop();
}

AgentSession::State AgentSession::state() const
{
    return m_state;
}

bool AgentSession::isConnected() const
{
    return m_state == Connected;
}

QStringList AgentSession::output() const
{
    return m_output;
}

void AgentSession::appendOutput(const QString &channel, const QString &text)
{
    const auto lines = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const auto &line : lines)
        m_output.push_back(channel + QLatin1String(": ") + line);
    if (m_output.size() > MaxOutputLines)
        m_output.erase(m_output.begin(), m_output.begin() + (m_output.size() - MaxOutputLines));
}

void AgentSession::reset()
{
    // the client library has its singletons, the old connection has to go before a new one
    delete m_connection;
    m_connection = nullptr;
    delete m_launcher;
    m_launcher = nullptr;
    m_state = Idle;
    m_pid = -1;
    m_probeAbi.clear();
    m_serverAddress.clear();
    m_disconnectReason.clear();
    m_launched = false;
    m_output.clear();
}

QJsonObject AgentSession::launch(const QJsonObject &args)
{
    if (m_state == Connected)
        return AgentTools::error(QStringLiteral("connected to a target already, detach first or use restart"));
    if (m_state == Disconnected)
        reset();

    const auto program = args.value(QLatin1String("program")).toString();
    if (program.isEmpty())
        return AgentTools::error(QStringLiteral("'program' is required"));

    QStringList launchArgs { program };
    const auto programArgs = args.value(QLatin1String("args")).toArray();
    for (const auto &arg : programArgs)
        launchArgs.push_back(arg.toString());

    auto env = QProcessEnvironment::systemEnvironment();
    // headless by default, nothing pops up on the user's screen and it works in CI
    const auto platform = args.value(QLatin1String("platform")).toString(QStringLiteral("offscreen"));
    if (platform != QLatin1String("native")) {
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), platform);
        if (platform == QLatin1String("offscreen") && !env.contains(QStringLiteral("QT_QUICK_BACKEND")))
            env.insert(QStringLiteral("QT_QUICK_BACKEND"), QStringLiteral("software"));
    }
    if (args.value(QLatin1String("check_models")).toBool())
        env.insert(QStringLiteral("GAMMARAY_CHECK_MODELS"), QStringLiteral("1"));
    const auto extraEnv = args.value(QLatin1String("env")).toObject();
    for (auto it = extraEnv.begin(); it != extraEnv.end(); ++it)
        env.insert(it.key(), it.value().toString());

    LaunchOptions options;
    options.setLaunchArguments(launchArgs);
    options.setProcessEnvironment(env);
    const auto cwd = args.value(QLatin1String("cwd")).toString();
    if (!cwd.isEmpty())
        options.setWorkingDirectory(cwd);
    if (!options.isValid() || options.absoluteExecutablePath().isEmpty())
        return AgentTools::error(QStringLiteral("can't find the executable '%1'").arg(program));

    m_program = QFileInfo(options.absoluteExecutablePath()).fileName();
    m_launched = true;
    return start(options, args.value(QLatin1String("timeout_ms")).toInt(30000));
}

QJsonObject AgentSession::attach(const QJsonObject &args)
{
    if (m_state == Connected)
        return AgentTools::error(QStringLiteral("connected to a target already, detach first"));
    if (m_state == Disconnected)
        reset();

    const auto pid = args.value(QLatin1String("pid")).toInteger(-1);
    if (pid <= 0)
        return AgentTools::error(QStringLiteral("'pid' is required"));

    LaunchOptions options;
    options.setPid(pid);
    m_program = QStringLiteral("pid %1").arg(pid);
    return start(options, args.value(QLatin1String("timeout_ms")).toInt(30000));
}

QJsonObject AgentSession::start(LaunchOptions &options, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();

    QString detectionError;
    ProbeABIDetector detector;
    const auto targetAbi = options.isLaunch()
        ? detector.abiForExecutable(options.absoluteExecutablePath(), &detectionError)
        : detector.abiForProcess(options.pid(), &detectionError);
    if (!targetAbi.isValid())
        return AgentTools::error(QStringLiteral("can't detect the Qt version of the target: %1").arg(detectionError));

    const auto probeAbi = ProbeFinder::findBestMatchingABI(targetAbi);
    if (!probeAbi.isValid()) {
        return AgentTools::error(QStringLiteral("no probe for the target's ABI %1: %2")
                                     .arg(targetAbi.id(), ProbeFinder::mismatchReason(targetAbi)));
    }
    options.setProbeABI(probeAbi);
    options.setUiMode(LaunchOptions::NoUi);
    // a port of our own, several agents and targets can run side by side
    const auto port = freeLocalPort();
    options.setProbeSetting(QStringLiteral("ServerAddress"), QStringLiteral("tcp://127.0.0.1:%1").arg(port));
    m_probeAbi = probeAbi.id();

    m_launcher = new Launcher(options, this);
    connect(m_launcher, &Launcher::stdoutMessage, this, [this](const QString &text) { appendOutput(QStringLiteral("stdout"), text); });
    connect(m_launcher, &Launcher::stderrMessage, this, [this](const QString &text) { appendOutput(QStringLiteral("stderr"), text); });
    connect(m_launcher, &Launcher::finished, this, [this] {
        if (m_state == Connected)
            m_disconnectReason = QStringLiteral("the target exited with code %1").arg(m_launcher->exitCode());
    });
    // these only live while we wait here, they capture local variables
    QList<QMetaObject::Connection> waits;
    const auto cleanup = qScopeGuard([&waits] {
        for (const auto &connection : std::as_const(waits))
            disconnect(connection);
    });
    bool started = false;
    bool finished = false;
    waits.push_back(connect(m_launcher, &Launcher::started, this, [&started] { started = true; }));
    waits.push_back(connect(m_launcher, &Launcher::finished, this, [&finished] { finished = true; }));

    const auto failure = [this](const QString &message) {
        auto result = AgentTools::error(message);
        result.insert(QStringLiteral("last_output"), QJsonArray::fromStringList(m_output.mid(std::max<qsizetype>(0, m_output.size() - 20))));
        m_state = Disconnected;
        return result;
    };

    if (!m_launcher->start())
        return failure(QStringLiteral("launching failed: %1").arg(m_launcher->errorMessage()));
    if (!waitFor([&] { return started || finished; }, timeoutMs))
        return failure(QStringLiteral("the probe didn't report back within %1 ms").arg(timeoutMs));
    if (!started) {
        return failure(QStringLiteral("injecting the probe failed (exit code %1): %2")
                           .arg(m_launcher->exitCode())
                           .arg(m_launcher->errorMessage()));
    }

    m_serverAddress = m_launcher->serverAddress().toString();
    m_connection = new ClientConnectionManager(this, false);
    bool ready = false;
    QString connectionError;
    waits.push_back(connect(m_connection, &ClientConnectionManager::ready, this, [&ready] { ready = true; }));
    waits.push_back(connect(m_connection, &ClientConnectionManager::persistentConnectionError, this,
                            [&connectionError](const QString &message) { connectionError = message; }));
    connect(m_connection, &ClientConnectionManager::disconnected, this, [this] {
        m_state = Disconnected;
        if (m_disconnectReason.isEmpty())
            m_disconnectReason = QStringLiteral("the connection to the probe was closed");
        emit disconnected();
    });
    m_connection->connectToHost(m_launcher->serverAddress());
    if (!waitFor([&] { return ready || !connectionError.isEmpty(); }, std::max<qint64>(5000, timeoutMs - timer.elapsed())))
        return failure(QStringLiteral("connecting to the probe at %1 timed out").arg(m_serverAddress));
    if (!ready)
        return failure(QStringLiteral("connecting to the probe at %1 failed: %2").arg(m_serverAddress, connectionError));

    m_state = Connected;
    m_pid = m_connection->endPointPid();
    QJsonObject result;
    result.insert(QStringLiteral("ok"), true);
    result.insert(QStringLiteral("pid"), m_pid);
    result.insert(QStringLiteral("probe"), m_probeAbi);
    result.insert(QStringLiteral("time_ms"), timer.elapsed());
    return result;
}

QJsonObject AgentSession::detach(const QJsonObject &args)
{
    if (m_state != Connected)
        return AgentTools::error(QStringLiteral("not connected"));

    const bool terminate = args.value(QLatin1String("terminate")).toBool(m_launched);
    m_disconnectReason = terminate ? QStringLiteral("detached, target terminated") : QStringLiteral("detached");
    if (terminate && m_launched) {
        m_launcher->stop();
    } else {
        m_connection->disconnectFromHost();
    }
    waitFor([this] { return m_state != Connected; }, 5000);
    m_state = Disconnected;

    QJsonObject result;
    result.insert(QStringLiteral("ok"), true);
    result.insert(QStringLiteral("terminated"), terminate && m_launched);
    return result;
}

QJsonObject AgentSession::status() const
{
    static const char *const names[] = { "idle", "connected", "disconnected" };
    QJsonObject result;
    result.insert(QStringLiteral("state"), QLatin1String(names[m_state]));
    if (m_state == Idle)
        return result;
    result.insert(QStringLiteral("target"), m_program);
    result.insert(QStringLiteral("pid"), m_pid);
    result.insert(QStringLiteral("probe"), m_probeAbi);
    result.insert(QStringLiteral("launched"), m_launched);
    if (!m_disconnectReason.isEmpty())
        result.insert(QStringLiteral("reason"), m_disconnectReason);
    return result;
}
