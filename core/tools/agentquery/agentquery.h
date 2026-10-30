/*
  agentquery.h

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#ifndef GAMMARAY_AGENTQUERY_H
#define GAMMARAY_AGENTQUERY_H

#include "gammaray_core_export.h"

#include <core/toolfactory.h>
#include <common/tools/agentquery/agentqueryinterface.h>

#include <QJsonObject>

#include <functional>

QT_BEGIN_NAMESPACE
class QJsonValue;
QT_END_NAMESPACE

namespace GammaRay {

/*! Answers the questions of gammaray-agent inside the probe.
 *
 *  Each tool is a handler that gets the JSON arguments and replies with a JSON object, so that a
 *  question costs one round trip. Tools in plugins add their handlers with registerHandler().
 *
 *  Objects are addressed by locators: an id like "o12", a path of "Type#name" segments, or an
 *  objectName, QML id or type that is unique.
 */
class GAMMARAY_CORE_EXPORT AgentQuery : public AgentQueryInterface
{
    Q_OBJECT
    Q_INTERFACES(GammaRay::AgentQueryInterface)
public:
    using Reply = std::function<void(const QJsonObject &result)>;
    using Handler = std::function<void(const QJsonObject &args, const Reply &reply)>;

    explicit AgentQuery(Probe *probe, QObject *parent = nullptr);
    ~AgentQuery() override;

    /*! Answers @p tool with @p handler, called in the main thread. */
    static void registerHandler(const QString &tool, const Handler &handler);
    /*! Like registerHandler(), for handlers that answer right away. */
    static void registerSyncHandler(const QString &tool, const std::function<QJsonObject(const QJsonObject &)> &handler);

    static QJsonObject error(const QString &message);

    /*! Lets plugins tell objects Qt creates for itself, e.g. the content item of a control, from the
     *  application's. When a name matches both, resolve() picks the application's object.
     */
    static void registerInternalObjectCheck(const std::function<bool(QObject *)> &check);
    static bool isInternal(QObject *object);

    // the helpers below need the probe's object lock

    /*! The object @p locator refers to, or nullptr with an explanation in @p error. */
    static QObject *resolve(const QJsonValue &locator, QString *error);
    /*! The id of @p object for this session, like "o12". */
    static QString idOf(QObject *object);
    /*! The path of @p object along its QObject parents, stable across runs of the target. */
    static QString pathOf(QObject *object);
    /*! The class or QML type of @p object, without the suffixes QML adds. */
    static QString typeOf(QObject *object);
    /*! The objectName or QML id of @p object, if any. */
    static QString nameOf(QObject *object);
    /*! "o12 Type#name", how answers refer to objects. */
    static QString describe(QObject *object);
    /*! The objects without a parent, in the order the probe saw them. */
    static QVector<QObject *> rootObjects();
    /*! The children of @p object the probe knows about. */
    static QVector<QObject *> childrenOf(QObject *object);

    /*! Reads @p name of @p object, also grouped ("font.pixelSize", "anchors.left") and attached
     *  ("Layout.minimumWidth") properties.
     */
    static QVariant readProperty(QObject *object, const QString &name, bool *found = nullptr);
    /*! A short text for @p value, objects are described with their ids. */
    static QString valueText(const QVariant &value);

public slots:
    void query(quint64 id, const QString &tool, const QByteArray &arguments) override;
};

class AgentQueryFactory : public QObject, public StandardToolFactory<QObject, AgentQuery>
{
    Q_OBJECT
    Q_INTERFACES(GammaRay::ToolFactory)
public:
    explicit AgentQueryFactory(QObject *parent)
        : QObject(parent)
    {
    }
    bool isHidden() const override
    {
        return true;
    }
};
}

#endif // GAMMARAY_AGENTQUERY_H
