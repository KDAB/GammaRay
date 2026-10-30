/*
  agentquerytools.cpp

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "agentquerytools.h"
#include "agentquery.h"

#include <core/aggregatedpropertymodel.h>
#include <core/bindingaggregator.h>
#include <core/bindingnode.h>
#include <core/objectdataprovider.h>
#include <core/objectinstance.h>
#include <core/probe.h>
#include <core/problemcollector.h>

#include <common/sourcelocation.h>

#include <QAbstractProxyModel>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMetaMethod>
#include <QMutexLocker>
#include <QPointer>
#include <QThread>
#include <QTimer>

using namespace GammaRay;

namespace {
int intArg(const QJsonObject &args, const char *name, int defaultValue)
{
    return args.value(QLatin1String(name)).toInt(defaultValue);
}

QString stringArg(const QJsonObject &args, const char *name)
{
    return args.value(QLatin1String(name)).toString();
}

QStringList stringListArg(const QJsonObject &args, const char *name)
{
    QStringList list;
    const auto value = args.value(QLatin1String(name));
    if (value.isString())
        return { value.toString() };
    const auto array = value.toArray();
    for (const auto &item : array)
        list.push_back(item.toString());
    return list;
}

QString locationText(const SourceLocation &location)
{
    return location.isValid() ? location.displayString() : QString();
}

QJsonObject propertiesOf(QObject *object, const QStringList &names)
{
    QJsonObject properties;
    for (const auto &name : names) {
        bool found = false;
        const auto value = AgentQuery::readProperty(object, name, &found);
        // attached properties only exist once something in QML set one of them
        const auto missing = name.contains(QLatin1Char('.')) && name.at(0).isUpper() ? QStringLiteral("<not set>") : QStringLiteral("<no such property>");
        properties.insert(name, found ? AgentQuery::valueText(value) : missing);
    }
    return properties;
}

QVector<QObject *> validObjects()
{
    QVector<QObject *> objects;
    const auto &all = Probe::instance()->allQObjects();
    for (auto object : all) {
        if (Probe::instance()->isValidObject(object))
            objects.push_back(object);
    }
    return objects;
}

// converts a JSON argument to @p type, objects can be given as locators
bool convertArgument(const QJsonValue &json, QMetaType type, QVariant *result, QString *error)
{
    if (type.flags() & QMetaType::PointerToQObject) {
        if (json.isNull()) {
            *result = QVariant(type, nullptr);
            return true;
        }
        auto object = AgentQuery::resolve(json, error);
        if (!object)
            return false;
        *result = QVariant(type, &object);
        return true;
    }
    QVariant value = json.toVariant();
    if (type.flags() & QMetaType::IsEnumeration && json.isString()) {
        // enums by name
        if (auto metaObject = type.metaObject()) {
            const auto name = QString::fromLatin1(type.name()).section(QLatin1String("::"), -1).toUtf8();
            const auto index = metaObject->indexOfEnumerator(name.constData());
            if (index >= 0) {
                bool ok = false;
                const int number = metaObject->enumerator(index).keysToValue(json.toString().section(QLatin1String("::"), -1).toUtf8().constData(), &ok);
                if (ok)
                    value = number;
            }
        }
    }
    if (type.id() == QMetaType::QVariant) {
        *result = value;
        return true;
    }
    if (!value.convert(type)) {
        *error = QStringLiteral("can't convert %1 to %2").arg(QString::fromUtf8(QJsonDocument(QJsonArray { json }).toJson(QJsonDocument::Compact)), QString::fromLatin1(type.name()));
        return false;
    }
    *result = value;
    return true;
}

// object tree as indented lines, with runs of identical leaves collapsed
void appendTree(QObject *object, int depth, int maxDepth, int limit, QString *text, int *shown, int *total)
{
    const auto children = AgentQuery::childrenOf(object);
    ++*total;
    if (*shown >= limit)
        return;
    ++*shown;
    *text += QString(depth * 2, QLatin1Char(' ')) + AgentQuery::describe(object);
    if (!children.isEmpty() && depth + 1 >= maxDepth)
        *text += QStringLiteral(" [%1 children]").arg(children.size());
    *text += QLatin1Char('\n');
    if (depth + 1 >= maxDepth)
        return;
    for (int i = 0; i < children.size(); ++i) {
        auto child = children.at(i);
        // e.g. dozens of QQuickScreenInfo or QQuickLayoutAttached in a row
        int same = 0;
        if (AgentQuery::nameOf(child).isEmpty() && AgentQuery::childrenOf(child).isEmpty()) {
            while (i + same + 1 < children.size()) {
                auto next = children.at(i + same + 1);
                if (AgentQuery::typeOf(next) != AgentQuery::typeOf(child) || !AgentQuery::nameOf(next).isEmpty() || !AgentQuery::childrenOf(next).isEmpty())
                    break;
                ++same;
            }
        }
        if (same > 0) {
            *total += same + 1;
            if (*shown < limit) {
                ++*shown;
                *text += QString((depth + 1) * 2, QLatin1Char(' ')) + AgentQuery::describe(child)
                    + QStringLiteral(" (and %1 more of them, up to %2)").arg(same).arg(AgentQuery::idOf(children.at(i + same))) + QLatin1Char('\n');
            }
            i += same;
            continue;
        }
        appendTree(child, depth + 1, maxDepth, limit, text, shown, total);
    }
}

QJsonObject findObjects(const QJsonObject &args)
{
    const auto type = stringArg(args, "type");
    const auto name = stringArg(args, "name");
    const auto text = stringArg(args, "text_contains");
    auto properties = stringListArg(args, "properties");
    const int limit = intArg(args, "limit", 20);
    if (!text.isEmpty() && !properties.contains(QLatin1String("text")))
        properties.push_front(QStringLiteral("text"));

    QJsonArray objects;
    int count = 0;
    const auto all = validObjects();
    for (auto object : all) {
        if (!type.isEmpty() && !AgentQuery::typeOf(object).contains(type, Qt::CaseInsensitive)
            && !object->inherits(type.toUtf8().constData()))
            continue;
        if (!name.isEmpty() && !AgentQuery::nameOf(object).contains(name, Qt::CaseInsensitive))
            continue;
        if (!text.isEmpty() && !AgentQuery::readProperty(object, QStringLiteral("text")).toString().contains(text, Qt::CaseInsensitive))
            continue;
        ++count;
        if (objects.size() >= limit)
            continue;
        QJsonObject entry { { QStringLiteral("id"), AgentQuery::idOf(object) }, { QStringLiteral("path"), AgentQuery::pathOf(object) } };
        if (!properties.isEmpty())
            entry.insert(QStringLiteral("properties"), propertiesOf(object, properties));
        objects.push_back(entry);
    }
    return { { QStringLiteral("count"), count }, { QStringLiteral("more"), count > objects.size() }, { QStringLiteral("objects"), objects } };
}

QJsonObject objectTree(const QJsonObject &args)
{
    const int maxDepth = std::max(1, intArg(args, "depth", 3));
    const int limit = intArg(args, "limit", 150);
    QVector<QObject *> roots;
    QJsonObject result;
    if (args.contains(QLatin1String("root"))) {
        QString error;
        auto root = AgentQuery::resolve(args.value(QLatin1String("root")), &error);
        if (!root)
            return AgentQuery::error(error);
        roots.push_back(root);
        result.insert(QStringLiteral("root_path"), AgentQuery::pathOf(root));
    } else {
        roots = AgentQuery::rootObjects();
    }
    QString text;
    int shown = 0;
    int total = 0;
    for (auto root : std::as_const(roots))
        appendTree(root, 0, maxDepth, limit, &text, &shown, &total);
    result.insert(QStringLiteral("more"), total > shown);
    result.insert(QStringLiteral("tree"), text);
    return result;
}

QJsonObject objectInfo(const QJsonObject &args)
{
    QString error;
    auto object = AgentQuery::resolve(args.value(QLatin1String("id")), &error);
    if (!object)
        return AgentQuery::error(error);

    QJsonObject result {
        { QStringLiteral("id"), AgentQuery::idOf(object) },
        { QStringLiteral("path"), AgentQuery::pathOf(object) },
        { QStringLiteral("class"), QString::fromLatin1(object->metaObject()->className()) },
    };
    const auto created = locationText(ObjectDataProvider::creationLocation(object));
    if (!created.isEmpty())
        result.insert(QStringLiteral("created_at"), created);
    const auto declared = locationText(ObjectDataProvider::declarationLocation(object));
    if (!declared.isEmpty())
        result.insert(QStringLiteral("declared_at"), declared);
    if (object->thread() != QThread::currentThread())
        result.insert(QStringLiteral("note"), QStringLiteral("the object lives in another thread, values may be inconsistent"));

    const auto names = stringListArg(args, "properties");
    if (!names.isEmpty()) {
        result.insert(QStringLiteral("properties"), propertiesOf(object, names));
        return result;
    }

    const auto filter = stringArg(args, "filter");
    const bool withTypes = args.value(QLatin1String("types")).toBool();
    const int limit = intArg(args, "limit", 80);
    AggregatedPropertyModel model;
    model.setReadOnly(true);
    model.setObject(ObjectInstance(object));
    QJsonObject properties;
    QJsonObject types;
    int count = 0;
    for (int row = 0; row < model.rowCount(); ++row) {
        const auto name = model.index(row, 0).data().toString();
        if (!filter.isEmpty() && !name.contains(filter, Qt::CaseInsensitive))
            continue;
        ++count;
        if (properties.size() >= limit)
            continue;
        const auto valueIndex = model.index(row, 1);
        const auto raw = valueIndex.data(Qt::EditRole);
        auto text = valueIndex.data().toString();
        if (text.isEmpty() || (raw.metaType().flags() & QMetaType::PointerToQObject))
            text = AgentQuery::valueText(raw);
        properties.insert(name, text);
        if (withTypes)
            types.insert(name, model.index(row, 2).data().toString());
    }
    result.insert(QStringLiteral("count"), count);
    result.insert(QStringLiteral("more"), count > properties.size());
    result.insert(QStringLiteral("properties"), properties);
    if (withTypes)
        result.insert(QStringLiteral("types"), types);
    return result;
}

QJsonObject listModels()
{
    QVector<QAbstractItemModel *> models;
    const auto all = validObjects();
    for (auto object : all) {
        if (auto model = qobject_cast<QAbstractItemModel *>(object))
            models.push_back(model);
    }
    QString text;
    std::function<void(QAbstractItemModel *, int)> visit = [&](QAbstractItemModel *model, int depth) {
        text += QString(depth * 2, QLatin1Char(' ')) + AgentQuery::describe(model)
            + QStringLiteral(" rows=%1 columns=%2").arg(model->rowCount()).arg(model->columnCount()) + QLatin1Char('\n');
        for (auto other : std::as_const(models)) {
            auto proxy = qobject_cast<QAbstractProxyModel *>(other);
            if (proxy && proxy->sourceModel() == model)
                visit(proxy, depth + 1);
        }
    };
    for (auto model : std::as_const(models)) {
        auto proxy = qobject_cast<QAbstractProxyModel *>(model);
        if (!proxy || !proxy->sourceModel() || !models.contains(proxy->sourceModel()))
            visit(model, 0);
    }
    return { { QStringLiteral("count"), models.size() }, { QStringLiteral("note"), QStringLiteral("proxy models are indented below their source model") }, { QStringLiteral("models"), text } };
}

QJsonObject dumpModel(const QJsonObject &args)
{
    if (!args.contains(QLatin1String("model")))
        return listModels();
    QString error;
    auto model = qobject_cast<QAbstractItemModel *>(AgentQuery::resolve(args.value(QLatin1String("model")), &error));
    if (!model)
        return AgentQuery::error(error.isEmpty() ? QStringLiteral("that object isn't an item model") : error);

    QModelIndex parent;
    const auto parentRows = args.value(QLatin1String("parent")).toArray();
    for (const auto &row : parentRows) {
        parent = model->index(row.toInt(), 0, parent);
        if (!parent.isValid())
            return AgentQuery::error(QStringLiteral("there is no row %1 at that level").arg(row.toInt()));
    }
    const int firstRow = std::max(0, intArg(args, "first_row", 0));
    const int rows = std::max(0, intArg(args, "rows", 30));
    const int columns = std::max(1, intArg(args, "columns", 8));
    const bool withRoles = args.value(QLatin1String("roles")).toBool();
    const int rowCount = model->rowCount(parent);
    const int columnCount = model->columnCount(parent);

    QJsonArray headers;
    for (int column = 0; column < std::min(columns, columnCount); ++column)
        headers.push_back(model->headerData(column, Qt::Horizontal).toString());

    const auto roleNames = model->roleNames();
    QJsonArray rowData;
    for (int row = firstRow; row < std::min(rowCount, firstRow + rows); ++row) {
        if (withRoles) {
            // what QML delegates see: every named role of the first column
            QJsonObject roles;
            const auto index = model->index(row, 0, parent);
            for (auto it = roleNames.constBegin(); it != roleNames.constEnd(); ++it) {
                const auto value = index.data(it.key());
                if (value.isValid())
                    roles.insert(QString::fromUtf8(it.value()), AgentQuery::valueText(value));
            }
            if (model->hasChildren(index))
                roles.insert(QStringLiteral("_children"), model->rowCount(index));
            rowData.push_back(roles);
            continue;
        }
        QJsonArray cells;
        for (int column = 0; column < std::min(columns, columnCount); ++column)
            cells.push_back(model->index(row, column, parent).data().toString());
        const auto first = model->index(row, 0, parent);
        if (model->hasChildren(first))
            cells.push_back(QStringLiteral("[%1 children]").arg(model->rowCount(first)));
        rowData.push_back(cells);
    }

    QJsonObject result {
        { QStringLiteral("model"), AgentQuery::describe(model) },
        { QStringLiteral("row_count"), rowCount },
        { QStringLiteral("column_count"), columnCount },
        { QStringLiteral("first_row"), firstRow },
        { QStringLiteral("rows"), rowData },
        { QStringLiteral("more"), firstRow + rows < rowCount || (!withRoles && columns < columnCount) },
    };
    if (!withRoles)
        result.insert(QStringLiteral("headers"), headers);
    if (auto proxy = qobject_cast<QAbstractProxyModel *>(model))
        result.insert(QStringLiteral("source_model"), proxy->sourceModel() ? AgentQuery::describe(proxy->sourceModel()) : QStringLiteral("null"));
    return result;
}

QJsonObject collectProblems(const QJsonObject &args)
{
    const auto check = stringArg(args, "check");
    const auto contains = stringArg(args, "contains");
    const bool includeQt = args.value(QLatin1String("include_qt")).toBool();
    const int limit = intArg(args, "limit", 30);

    QJsonArray problems;
    int count = 0;
    int hidden = 0;
    const auto &all = ProblemCollector::instance()->problems();
    for (const auto &problem : all) {
        // the id ends with the address of the object
        const auto checkId = problem.problemId.section(QLatin1Char(':'), 0, 0);
        const auto location = problem.locations.isEmpty() ? QString() : locationText(problem.locations.first());
        if (!check.isEmpty() && !checkId.contains(check, Qt::CaseInsensitive))
            continue;
        if (!contains.isEmpty() && !problem.description.contains(contains, Qt::CaseInsensitive) && !location.contains(contains, Qt::CaseInsensitive))
            continue;
        // problems inside Qt itself are rarely what the agent is after
        const bool inQt = location.isEmpty() || location.startsWith(QLatin1String("qrc:/qt-project.org/"))
            || location.contains(QLatin1String("/qtbase/")) || location.contains(QLatin1String("/qtdeclarative/"));
        if (!includeQt && inQt) {
            ++hidden;
            continue;
        }
        ++count;
        if (problems.size() >= limit)
            continue;
        QJsonObject entry {
            { QStringLiteral("check"), checkId.section(QLatin1Char('.'), -2) },
            { QStringLiteral("description"), problem.description },
        };
        if (!location.isEmpty())
            entry.insert(QStringLiteral("location"), location);
        if (problem.object.type() == ObjectId::QObjectType && Probe::instance()->isValidObject(problem.object.asQObject())) {
            auto object = problem.object.asQObject();
            entry.insert(QStringLiteral("object"), AgentQuery::idOf(object));
            entry.insert(QStringLiteral("path"), AgentQuery::pathOf(object));
        }
        problems.push_back(entry);
    }
    QJsonObject result { { QStringLiteral("count"), count }, { QStringLiteral("more"), count > problems.size() }, { QStringLiteral("problems"), problems } };
    if (hidden > 0)
        result.insert(QStringLiteral("hidden"), QStringLiteral("%1 problems in Qt's own code or without location, see include_qt").arg(hidden));
    return result;
}

void appendBinding(const BindingNode *node, int depth, int maxDepth, QStringList *lines)
{
    if (lines->size() >= 200)
        return;
    QString line = QString(depth * 2, QLatin1Char(' '));
    if (node->object() && Probe::instance()->isValidObject(node->object()))
        line += AgentQuery::describe(node->object()) + QLatin1Char('.');
    line += node->canonicalName().section(QLatin1Char('.'), -1) + QLatin1String(" = ") + AgentQuery::valueText(node->cachedValue());
    const auto location = locationText(node->sourceLocation());
    if (!location.isEmpty())
        line += QLatin1String("  at ") + location;
    if (node->hasFoundBindingLoop())
        line += QLatin1String("  [LOOP: depends on itself here]");
    else if (node->isPartOfBindingLoop())
        line += QLatin1String("  [part of a loop]");
    lines->push_back(line);
    if (depth + 1 >= maxDepth) {
        if (!node->dependencies().empty())
            lines->last() += QStringLiteral("  [%1 dependencies not shown]").arg(node->dependencies().size());
        return;
    }
    for (const auto &dependency : node->dependencies())
        appendBinding(dependency.get(), depth + 1, maxDepth, lines);
}

QJsonObject bindings(const QJsonObject &args)
{
    QString error;
    auto object = AgentQuery::resolve(args.value(QLatin1String("id")), &error);
    if (!object)
        return AgentQuery::error(error);
    const auto property = stringArg(args, "property");
    const int maxDepth = std::max(1, intArg(args, "depth", 6));

    QStringList lines;
    int count = 0;
    bool loop = false;
    const auto nodes = BindingAggregator::bindingTreeForObject(object);
    for (const auto &node : nodes) {
        if (!property.isEmpty() && node->canonicalName().section(QLatin1Char('.'), -1) != property && node->property().name() != property)
            continue;
        ++count;
        loop |= node->isPartOfBindingLoop();
        appendBinding(node.get(), 0, maxDepth, &lines);
    }
    QJsonObject result {
        { QStringLiteral("object"), AgentQuery::describe(object) },
        { QStringLiteral("bindings"), count },
        { QStringLiteral("loop"), loop },
        { QStringLiteral("tree"), lines.join(QLatin1Char('\n')) },
    };
    if (count == 0)
        result.insert(QStringLiteral("note"), property.isEmpty() ? QStringLiteral("no bindings on this object") : QStringLiteral("no binding on '%1', it may be a plain value").arg(property));
    else
        result.insert(QStringLiteral("legend"), QStringLiteral("each binding is followed, indented, by the properties it reads"));
    return result;
}

void invokeMethod(const QJsonObject &args, const AgentQuery::Reply &reply)
{
    QString error;
    QPointer<QObject> object;
    QMetaMethod method;
    QVector<QVariant> values;
    {
        QMutexLocker lock(Probe::objectLock());
        object = AgentQuery::resolve(args.value(QLatin1String("id")), &error);
        if (!object) {
            reply(AgentQuery::error(error));
            return;
        }
        const auto name = stringArg(args, "method").toUtf8();
        const auto arguments = args.value(QLatin1String("args")).toArray();
        const auto metaObject = object->metaObject();
        QStringList candidates;
        for (int i = 0; i < metaObject->methodCount(); ++i) {
            const auto candidate = metaObject->method(i);
            if (candidate.name() != name)
                continue;
            candidates.push_back(QString::fromLatin1(candidate.methodSignature()));
            if (candidate.parameterCount() == arguments.size())
                method = candidate;
        }
        if (!method.isValid()) {
            reply(AgentQuery::error(candidates.isEmpty()
                                        ? QStringLiteral("%1 has no method '%2' (only slots, signals and Q_INVOKABLE methods can be called)").arg(AgentQuery::describe(object), QString::fromUtf8(name))
                                        : QStringLiteral("no '%1' with %2 arguments, there are: %3").arg(QString::fromUtf8(name)).arg(arguments.size()).arg(candidates.join(QLatin1String(", ")))));
            return;
        }
        if (object->thread() != QThread::currentThread()) {
            reply(AgentQuery::error(QStringLiteral("%1 lives in another thread, calling it isn't supported").arg(AgentQuery::describe(object))));
            return;
        }
        for (int i = 0; i < arguments.size(); ++i) {
            QVariant value;
            if (!convertArgument(arguments.at(i), method.parameterMetaType(i), &value, &error)) {
                reply(AgentQuery::error(QStringLiteral("argument %1: %2").arg(i + 1).arg(error)));
                return;
            }
            values.push_back(value);
        }
    }

    // the call may run a nested event loop, e.g. QDialog::exec(), so it can be queued
    const bool queued = args.value(QLatin1String("queued")).toBool();
    QGenericArgument generic[10];
    for (int i = 0; i < values.size(); ++i)
        generic[i] = QGenericArgument(values[i].metaType().name(), values[i].constData());
    QVariant returned;
    if (!queued && method.returnMetaType().id() != QMetaType::Void)
        returned = QVariant(method.returnMetaType());
    const bool ok = method.invoke(object.data(), queued ? Qt::QueuedConnection : Qt::DirectConnection,
                                  returned.isValid() ? QGenericReturnArgument(method.returnMetaType().name(), returned.data()) : QGenericReturnArgument(),
                                  generic[0], generic[1], generic[2], generic[3], generic[4], generic[5], generic[6], generic[7], generic[8], generic[9]);

    QMutexLocker lock(Probe::objectLock());
    QJsonObject result { { QStringLiteral("ok"), ok }, { QStringLiteral("called"), QString::fromLatin1(method.methodSignature()) } };
    if (queued)
        result.insert(QStringLiteral("note"), QStringLiteral("queued, it runs when the target's event loop gets to it"));
    else if (returned.isValid())
        result.insert(QStringLiteral("returned"), AgentQuery::valueText(returned));
    if (!object)
        result.insert(QStringLiteral("note"), QStringLiteral("the object was destroyed by the call"));
    reply(result);
}

QJsonObject setProperty(const QJsonObject &args)
{
    QString error;
    auto object = AgentQuery::resolve(args.value(QLatin1String("id")), &error);
    if (!object)
        return AgentQuery::error(error);
    auto name = stringArg(args, "property");
    // grouped and attached properties: write to the object holding the last part
    if (name.contains(QLatin1Char('.'))) {
        bool found = false;
        auto holder = AgentQuery::readProperty(object, name.section(QLatin1Char('.'), 0, -2), &found);
        if (found && (holder.metaType().flags() & QMetaType::PointerToQObject)) {
            object = holder.value<QObject *>();
        } else {
            const auto attachedSuffix = name.section(QLatin1Char('.'), 0, 0) + QLatin1String("Attached");
            QObject *attached = nullptr;
            for (auto child : object->children()) {
                if (QString::fromLatin1(child->metaObject()->className()).endsWith(attachedSuffix))
                    attached = child;
            }
            if (!attached)
                return AgentQuery::error(QStringLiteral("can't write '%1', only object and attached groups are supported").arg(name));
            object = attached;
        }
        name = name.section(QLatin1Char('.'), -1);
    }
    if (!object)
        return AgentQuery::error(QStringLiteral("the group is null"));

    const auto index = object->metaObject()->indexOfProperty(name.toUtf8().constData());
    QVariant value;
    if (index < 0) {
        if (!object->dynamicPropertyNames().contains(name.toUtf8()))
            return AgentQuery::error(QStringLiteral("%1 has no property '%2'").arg(AgentQuery::describe(object), name));
        value = args.value(QLatin1String("value")).toVariant();
        object->setProperty(name.toUtf8().constData(), value);
    } else {
        const auto property = object->metaObject()->property(index);
        if (!property.isWritable())
            return AgentQuery::error(QStringLiteral("'%1' is read-only").arg(name));
        auto type = property.metaType();
        if (property.isEnumType() && args.value(QLatin1String("value")).isString()) {
            bool ok = false;
            const auto enumerator = property.enumerator();
            const auto key = args.value(QLatin1String("value")).toString().section(QLatin1String("::"), -1).toUtf8();
            const int number = property.isFlagType() ? enumerator.keysToValue(key.constData(), &ok) : enumerator.keyToValue(key.constData(), &ok);
            if (!ok)
                return AgentQuery::error(QStringLiteral("'%1' isn't a value of %2").arg(QString::fromUtf8(key), QString::fromLatin1(enumerator.name())));
            value = number;
        } else if (!convertArgument(args.value(QLatin1String("value")), type, &value, &error)) {
            return AgentQuery::error(error);
        }
        if (!property.write(object, value))
            return AgentQuery::error(QStringLiteral("writing '%1' failed").arg(name));
    }
    bool found = false;
    return { { QStringLiteral("ok"), true }, { QStringLiteral("value"), AgentQuery::valueText(AgentQuery::readProperty(object, name, &found)) } };
}

void problems(const QJsonObject &args, const AgentQuery::Reply &reply)
{
    if (!args.value(QLatin1String("scan")).toBool(true)) {
        QMutexLocker lock(Probe::objectLock());
        reply(collectProblems(args));
        return;
    }
    // the scans may finish later, in the event loop
    auto collector = ProblemCollector::instance();
    auto done = std::make_shared<bool>(false);
    auto finish = [args, reply, done](bool timedOut) {
        if (*done)
            return;
        *done = true;
        QMutexLocker lock(Probe::objectLock());
        auto result = collectProblems(args);
        if (timedOut)
            result.insert(QStringLiteral("note"), QStringLiteral("the scan didn't finish within 15 s, results may be incomplete"));
        reply(result);
    };
    auto connection = std::make_shared<QMetaObject::Connection>();
    *connection = QObject::connect(collector, &ProblemCollector::problemScansFinished, collector, [finish, connection] {
        QObject::disconnect(*connection);
        finish(false);
    });
    QTimer::singleShot(15000, collector, [finish, connection] {
        QObject::disconnect(*connection);
        finish(true);
    });
    collector->requestScan();
}
}

void AgentQueryTools::registerTools()
{
    AgentQuery::registerSyncHandler(QStringLiteral("find_objects"), findObjects);
    AgentQuery::registerSyncHandler(QStringLiteral("object_tree"), objectTree);
    AgentQuery::registerSyncHandler(QStringLiteral("object_info"), objectInfo);
    AgentQuery::registerSyncHandler(QStringLiteral("dump_model"), dumpModel);
    AgentQuery::registerSyncHandler(QStringLiteral("bindings"), bindings);
    AgentQuery::registerSyncHandler(QStringLiteral("set_property"), setProperty);
    AgentQuery::registerHandler(QStringLiteral("invoke_method"), invokeMethod);
    AgentQuery::registerHandler(QStringLiteral("problems"), problems);
}
