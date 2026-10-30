/*
  agenttools.h

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#ifndef GAMMARAY_AGENT_AGENTTOOLS_H
#define GAMMARAY_AGENT_AGENTTOOLS_H

#include <common/objectid.h>

#include <QHash>
#include <QSet>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPersistentModelIndex>

QT_BEGIN_NAMESPACE
class QAbstractItemModel;
class QModelIndex;
QT_END_NAMESPACE

namespace GammaRay {
class AgentSession;

/*! The tools offered to agents. Each takes and returns a JSON object, and only returns once the
 *  answer is complete.
 */
class AgentTools : public QObject
{
    Q_OBJECT
public:
    explicit AgentTools(QObject *parent = nullptr);
    ~AgentTools() override;

    /*! Name, description and input schema of each tool, as MCP's tools/list wants them. */
    static QJsonArray descriptions();
    static QJsonObject error(const QString &message);

    QJsonObject call(const QString &name, const QJsonObject &args);

private:
    struct ObjectNode
    {
        QString id;
        QString type;
        QString name;
        QString path;
        int depth = 0;
        int children = 0;
    };

    QJsonObject findObjects(const QJsonObject &args);
    QJsonObject objectTree(const QJsonObject &args);
    QJsonObject objectInfo(const QJsonObject &args);
    QJsonObject messages(const QJsonObject &args);
    QJsonObject problems(const QJsonObject &args);
    QJsonObject dumpModel(const QJsonObject &args);
    QJsonObject output(const QJsonObject &args) const;

    QAbstractItemModel *model(const QString &name) const;
    QString idFor(const QModelIndex &index);
    ObjectId objectFor(const QString &id) const;
    /*! Loads the whole object tree and returns its nodes in tree order. */
    QVector<ObjectNode> objectNodes(const QModelIndex &root, int maxDepth, bool *complete);
    QModelIndex indexInTree(const QString &id);
    bool selectObject(const QString &id, const QString &toolId, QAbstractItemModel *changedModel);
    /*! The properties of the object @p id, as name and value strings. */
    QJsonObject properties(const QString &id, const QStringList &names, const QString &filter, int limit,
                           int *count, QJsonObject *types = nullptr);

    AgentSession *m_session;
    QHash<quint64, QString> m_ids;
    QHash<QString, ObjectId> m_objects;
    QHash<QString, QPersistentModelIndex> m_treeIndexes;
    // what the probe's tools show, selecting an object again isn't answered
    QString m_selectedObject;
    QString m_selectedModel;
    QSet<QString> m_modelIds;
};
}

#endif // GAMMARAY_AGENT_AGENTTOOLS_H
