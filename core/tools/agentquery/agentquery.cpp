/*
  agentquery.cpp

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "agentquery.h"
#include "agentquerytools.h"

#include <core/objectdataprovider.h>
#include <core/probe.h>
#include <core/varianthandler.h>

#include <QJsonArray>
#include <QJsonDocument>
#include <QMetaProperty>
#include <QMutexLocker>
#include <QPointer>
#include <QRegularExpression>

using namespace GammaRay;

namespace {
struct AgentQueryState
{
    QHash<QString, AgentQuery::Handler> handlers;
    QVector<std::function<bool(QObject *)>> internalChecks;
    QHash<const QObject *, QString> ids;
    QHash<QString, QPointer<QObject>> objects;
    int lastId = 0;
};
Q_GLOBAL_STATIC(AgentQueryState, s_state)

QString segmentOf(QObject *object)
{
    const auto name = AgentQuery::nameOf(object);
    const auto type = AgentQuery::typeOf(object);
    return name.isEmpty() ? type : type + QLatin1Char('#') + name;
}

QVector<QObject *> siblingsOf(QObject *object)
{
    return object->parent() ? AgentQuery::childrenOf(object->parent()) : AgentQuery::rootObjects();
}

// "Type#name" or "Type#name[2]" when several siblings look the same
QString indexedSegmentOf(QObject *object)
{
    const auto segment = segmentOf(object);
    int index = 0;
    int same = 0;
    const auto siblings = siblingsOf(object);
    for (auto sibling : siblings) {
        if (segmentOf(sibling) != segment)
            continue;
        if (sibling == object)
            index = same;
        ++same;
    }
    return same > 1 ? QStringLiteral("%1[%2]").arg(segment).arg(index) : segment;
}

QVector<QObject *> allObjects()
{
    QVector<QObject *> objects;
    const auto &all = Probe::instance()->allQObjects();
    objects.reserve(all.size());
    for (auto object : all) {
        if (Probe::instance()->isValidObject(object))
            objects.push_back(object);
    }
    return objects;
}

QString candidateList(const QVector<QObject *> &candidates)
{
    QStringList lines;
    for (int i = 0; i < std::min<int>(candidates.size(), 8); ++i)
        lines.push_back(AgentQuery::idOf(candidates.at(i)) + QLatin1Char(' ') + AgentQuery::pathOf(candidates.at(i)));
    if (candidates.size() > 8)
        lines.push_back(QStringLiteral("and %1 more").arg(candidates.size() - 8));
    return lines.join(QLatin1String("; "));
}

// one segment of a path matched against objects, "Type#name", "#name", "Type" or with "[index]"
QVector<QObject *> matchSegment(const QVector<QObject *> &candidates, const QString &segment)
{
    static const QRegularExpression indexed(QStringLiteral("^(.*)\\[(\\d+)\\]$"));
    QString plain = segment;
    int index = -1;
    const auto match = indexed.match(segment);
    if (match.hasMatch()) {
        plain = match.captured(1);
        index = match.captured(2).toInt();
    }
    QVector<QObject *> matches;
    for (auto candidate : candidates) {
        const auto name = AgentQuery::nameOf(candidate);
        const auto type = AgentQuery::typeOf(candidate);
        if (plain == segmentOf(candidate) || (plain.startsWith(QLatin1Char('#')) && plain.mid(1) == name)
            || (!name.isEmpty() && plain == name) || plain == type)
            matches.push_back(candidate);
    }
    if (index >= 0)
        return index < matches.size() ? QVector<QObject *> { matches.at(index) } : QVector<QObject *>();
    return matches;
}
}

AgentQuery::AgentQuery(Probe *probe, QObject *parent)
    : AgentQueryInterface(parent)
{
    // an address can be reused by a new object, it mustn't inherit the old id
    connect(probe, &Probe::objectDestroyed, this, [](QObject *object) {
        const auto id = s_state()->ids.take(object);
        if (!id.isEmpty())
            s_state()->objects.remove(id);
    });
    AgentQueryTools::registerTools();
}

AgentQuery::~AgentQuery() = default;

void AgentQuery::registerHandler(const QString &tool, const Handler &handler)
{
    s_state()->handlers.insert(tool, handler);
}

void AgentQuery::registerSyncHandler(const QString &tool, const std::function<QJsonObject(const QJsonObject &)> &handler)
{
    registerHandler(tool, [handler](const QJsonObject &args, const Reply &reply) {
        QJsonObject result;
        {
            QMutexLocker lock(Probe::objectLock());
            result = handler(args);
        }
        reply(result);
    });
}

void AgentQuery::registerInternalObjectCheck(const std::function<bool(QObject *)> &check)
{
    s_state()->internalChecks.push_back(check);
}

bool AgentQuery::isInternal(QObject *object)
{
    const auto &checks = s_state()->internalChecks;
    return std::any_of(checks.begin(), checks.end(), [object](const auto &check) { return check(object); });
}

QJsonObject AgentQuery::error(const QString &message)
{
    return { { QStringLiteral("error"), message } };
}

void AgentQuery::query(quint64 id, const QString &tool, const QByteArray &arguments)
{
    const auto reply = [this, id](const QJsonObject &result) {
        emit answered(id, QJsonDocument(result).toJson(QJsonDocument::Compact));
    };
    const auto handler = s_state()->handlers.value(tool);
    if (!handler) {
        auto tools = s_state()->handlers.keys();
        tools.sort();
        reply(error(QStringLiteral("the probe doesn't know the tool '%1', it knows %2")
                        .arg(tool, tools.join(QLatin1String(", ")))));
        return;
    }
    handler(QJsonDocument::fromJson(arguments).object(), reply);
}

QString AgentQuery::idOf(QObject *object)
{
    auto &id = s_state()->ids[object];
    if (id.isEmpty()) {
        id = QStringLiteral("o%1").arg(++s_state()->lastId);
        s_state()->objects.insert(id, object);
    }
    return id;
}

QString AgentQuery::typeOf(QObject *object)
{
    // "Button_QMLTYPE_12" is the type Button declared in QML, "QtQuick/Item" an Item of QtQuick
    static const QRegularExpression qmlTypeSuffix(QStringLiteral("_QML(TYPE)?_\\d+$"));
    auto type = ObjectDataProvider::typeName(object);
    type.remove(qmlTypeSuffix);
    return type.replace(QLatin1Char('/'), QLatin1Char('.'));
}

QString AgentQuery::nameOf(QObject *object)
{
    return ObjectDataProvider::name(object);
}

QString AgentQuery::pathOf(QObject *object)
{
    QStringList segments;
    for (; object; object = object->parent())
        segments.push_front(indexedSegmentOf(object));
    return segments.join(QLatin1Char('/'));
}

QString AgentQuery::describe(QObject *object)
{
    return idOf(object) + QLatin1Char(' ') + segmentOf(object);
}

QVector<QObject *> AgentQuery::rootObjects()
{
    QVector<QObject *> roots;
    const auto objects = allObjects();
    for (auto object : objects) {
        if (!object->parent())
            roots.push_back(object);
    }
    return roots;
}

QVector<QObject *> AgentQuery::childrenOf(QObject *object)
{
    QVector<QObject *> children;
    const auto &all = object->children();
    for (auto child : all) {
        if (Probe::instance()->isValidObject(child))
            children.push_back(child);
    }
    return children;
}

QObject *AgentQuery::resolve(const QJsonValue &locator, QString *error)
{
    const auto text = locator.toString().trimmed();
    if (text.isEmpty()) {
        *error = QStringLiteral("no object given: use an id like o12, a path, or an objectName or QML id");
        return nullptr;
    }

    static const QRegularExpression idPattern(QStringLiteral("^o\\d+$"));
    if (idPattern.match(text).hasMatch()) {
        QObject *object = s_state()->objects.value(text);
        if (object && Probe::instance()->isValidObject(object))
            return object;
        *error = QStringLiteral("there is no object %1 (anymore): ids change when the target restarts, use a path or name").arg(text);
        return nullptr;
    }

    QVector<QObject *> matches;
    const auto segments = text.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (segments.size() > 1) {
        // a path, from a root object, or from anywhere if its first segment isn't a root
        matches = matchSegment(rootObjects(), segments.first());
        if (matches.isEmpty())
            matches = matchSegment(allObjects(), segments.first());
        for (int i = 1; i < segments.size() && !matches.isEmpty(); ++i) {
            QVector<QObject *> next;
            for (auto parent : std::as_const(matches))
                next += matchSegment(childrenOf(parent), segments.at(i));
            matches = next;
        }
    } else {
        matches = matchSegment(allObjects(), text);
    }

    // Qt names some of its own objects after their owner, e.g. the content item of a control
    if (matches.size() > 1) {
        QVector<QObject *> application;
        std::copy_if(matches.begin(), matches.end(), std::back_inserter(application), [](QObject *object) { return !isInternal(object); });
        if (application.size() == 1)
            return application.first();
    }
    if (matches.size() == 1)
        return matches.first();
    if (matches.isEmpty()) {
        *error = QStringLiteral("nothing matches '%1'; find_objects searches by type and name").arg(text);
        return nullptr;
    }
    *error = QStringLiteral("'%1' matches %2 objects, use one of their ids or paths: %3").arg(text).arg(matches.size()).arg(candidateList(matches));
    return nullptr;
}

QVariant AgentQuery::readProperty(QObject *object, const QString &name, bool *found)
{
    if (found)
        *found = false;
    if (!object || name.isEmpty())
        return {};

    const auto dot = name.indexOf(QLatin1Char('.'));
    const auto first = dot < 0 ? name : name.left(dot);
    const auto rest = dot < 0 ? QString() : name.mid(dot + 1);
    const auto firstUtf8 = first.toUtf8();

    const bool exists = object->metaObject()->indexOfProperty(firstUtf8.constData()) >= 0
        || object->dynamicPropertyNames().contains(firstUtf8);
    if (exists) {
        const auto value = object->property(firstUtf8.constData());
        if (rest.isEmpty()) {
            if (found)
                *found = true;
            return value;
        }
        // grouped properties like anchors.left
        if (value.metaType().flags() & QMetaType::PointerToQObject)
            return readProperty(value.value<QObject *>(), rest, found);
        if (const auto gadget = value.metaType().metaObject()) {
            const auto index = gadget->indexOfProperty(rest.toUtf8().constData());
            if (index >= 0) {
                if (found)
                    *found = true;
                return gadget->property(index).readOnGadget(value.constData());
            }
        }
        return {};
    }

    // attached properties like Layout.minimumWidth live in a child, e.g. QQuickLayoutAttached
    if (!rest.isEmpty()) {
        const auto attachedSuffix = first + QLatin1String("Attached");
        const auto &children = object->children();
        for (auto child : children) {
            if (QString::fromLatin1(child->metaObject()->className()).endsWith(attachedSuffix))
                return readProperty(child, rest, found);
        }
    }
    return {};
}

QString AgentQuery::valueText(const QVariant &value)
{
    if (!value.isValid())
        return QStringLiteral("<invalid>");
    if (value.metaType().flags() & QMetaType::PointerToQObject) {
        auto object = value.value<QObject *>();
        if (!object)
            return QStringLiteral("null");
        return Probe::instance()->isValidObject(object) ? describe(object) : VariantHandler::displayString(value);
    }
    switch (value.metaType().id()) {
    case QMetaType::Bool:
        return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    case QMetaType::Double:
    case QMetaType::Float:
        return QString::number(value.toDouble(), 'g', 8);
    case QMetaType::QString:
        return value.toString();
    default:
        break;
    }
    return VariantHandler::displayString(value);
}
