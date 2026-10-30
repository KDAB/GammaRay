/*
  agentsession.h

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#ifndef GAMMARAY_AGENT_AGENTSESSION_H
#define GAMMARAY_AGENT_AGENTSESSION_H

#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QStringList>

namespace GammaRay {
class ClientConnectionManager;
class Launcher;
class LaunchOptions;

/*! The connection to one target: launching or attaching, injecting the probe and connecting to it. */
class AgentSession : public QObject
{
    Q_OBJECT
public:
    enum State
    {
        Idle,
        Connected,
        Disconnected
    };

    explicit AgentSession(QObject *parent = nullptr);
    ~AgentSession() override;

    State state() const;
    bool isConnected() const;

    QJsonObject launch(const QJsonObject &args);
    QJsonObject attach(const QJsonObject &args);
    QJsonObject detach(const QJsonObject &args);
    QJsonObject status() const;
    /*! Forgets a finished session, so that another target can be launched. */
    void reset();

    /*! The last lines the launched target wrote to stdout and stderr. */
    QStringList output() const;

signals:
    void disconnected();

private:
    QJsonObject start(LaunchOptions &options, int timeoutMs);
    void appendOutput(const QString &channel, const QString &text);

    State m_state = Idle;
    Launcher *m_launcher = nullptr;
    ClientConnectionManager *m_connection = nullptr;
    QString m_program;
    qint64 m_pid = -1;
    QString m_probeAbi;
    QString m_serverAddress;
    QString m_disconnectReason;
    bool m_launched = false;
    QStringList m_output;
};
}

#endif // GAMMARAY_AGENT_AGENTSESSION_H
