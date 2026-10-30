/*
  agenttools.cpp

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "agenttools.h"
#include "agentsession.h"
#include "modelfetcher.h"

#include <common/endpoint.h>
#include <common/objectbroker.h>
#include <common/objectmodel.h>
#include <common/sourcelocation.h>
#include <common/toolmanagerinterface.h>
#include <common/tools/messagehandler/messagemodelroles.h>
#include <common/tools/problemreporter/problemmodelroles.h>
#include <common/tools/problemreporter/problemreporterinterface.h>

#include <QAbstractItemModel>
#include <QItemSelectionModel>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QThread>

using namespace GammaRay;

namespace {
const char ObjectTreeModel[] = "com.kdab.GammaRay.ObjectTree";
const char PropertyModel[] = "com.kdab.GammaRay.ObjectInspector.properties";
const char ModelModel[] = "com.kdab.GammaRay.ModelModel";
const char ModelContentModel[] = "com.kdab.GammaRay.ModelContent";
const char ModelCellModel[] = "com.kdab.GammaRay.ModelCellModel";
const char MessageModel[] = "com.kdab.GammaRay.MessageModel";
const char ProblemModel[] = "com.kdab.GammaRay.ProblemModel";
const char ObjectInspectorTool[] = "GammaRay::ObjectInspector";
// plugin tools are identified by the id in their JSON file
const char ModelInspectorTool[] = "gammaray_modelinspector";
const int MaxObjects = 200000;

class ProblemReporterClient : public ProblemReporterInterface
{
    Q_OBJECT
    Q_INTERFACES(GammaRay::ProblemReporterInterface)
public:
    using ProblemReporterInterface::ProblemReporterInterface;
    void requestScan() override
    {
        Endpoint::instance()->invokeObject(objectName(), "requestScan");
    }
};

QObject *createProblemReporterClient(const QString &, QObject *parent)
{
    return new ProblemReporterClient(parent);
}

QJsonObject schemaProperty(const char *type, const char *description)
{
    QJsonObject p;
    p.insert(QStringLiteral("type"), QLatin1String(type));
    p.insert(QStringLiteral("description"), QLatin1String(description));
    return p;
}

QJsonObject tool(const char *name, const char *description, const QJsonObject &properties = { },
                 const QStringList &required = { })
{
    QJsonObject schema;
    schema.insert(QStringLiteral("type"), QStringLiteral("object"));
    schema.insert(QStringLiteral("properties"), properties);
    if (!required.isEmpty())
        schema.insert(QStringLiteral("required"), QJsonArray::fromStringList(required));
    QJsonObject t;
    t.insert(QStringLiteral("name"), QLatin1String(name));
    t.insert(QStringLiteral("description"), QLatin1String(description));
    t.insert(QStringLiteral("inputSchema"), schema);
    return t;
}

// QML ids and object names are shown, addresses aren't: they mean nothing to the agent
QString nameOf(const QModelIndex &index)
{
    const auto name = index.sibling(index.row(), 0).data().toString();
    return name.startsWith(QLatin1String("0x")) ? QString() : name;
}

QString typeOf(const QModelIndex &index)
{
    // QML types of other modules come as "QtQuick/ListView", that would break the paths
    auto type = index.sibling(index.row(), 1).data().toString();
    // "Button_QMLTYPE_12" is the type Button declared in QML
    static const QRegularExpression qmlTypeSuffix(QStringLiteral("_QML(TYPE)?_\\d+$"));
    type.remove(qmlTypeSuffix);
    return type.replace(QLatin1Char('/'), QLatin1Char('.'));
}

QString segment(const QModelIndex &index)
{
    const auto name = nameOf(index);
    return name.isEmpty() ? typeOf(index) : typeOf(index) + QLatin1Char('#') + name;
}

QString pathOf(QModelIndex index)
{
    QStringList segments;
    for (; index.isValid(); index = index.parent())
        segments.push_front(segment(index));
    return segments.join(QLatin1Char('/'));
}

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
    const auto array = args.value(QLatin1String(name)).toArray();
    for (const auto &value : array)
        list.push_back(value.toString());
    return list;
}

QString messageType(int type)
{
    switch (type) {
    case QtDebugMsg:
        return QStringLiteral("debug");
    case QtInfoMsg:
        return QStringLiteral("info");
    case QtWarningMsg:
        return QStringLiteral("warning");
    case QtCriticalMsg:
        return QStringLiteral("critical");
    case QtFatalMsg:
        return QStringLiteral("fatal");
    }
    return QStringLiteral("unknown");
}

// orders the message types by severity, QtInfoMsg's value doesn't
int severity(int type)
{
    switch (type) {
    case QtDebugMsg:
        return 0;
    case QtInfoMsg:
        return 1;
    case QtWarningMsg:
        return 2;
    case QtCriticalMsg:
        return 3;
    case QtFatalMsg:
        return 4;
    }
    return 0;
}

int severity(const QString &type)
{
    static const QStringList names = { QStringLiteral("debug"), QStringLiteral("info"), QStringLiteral("warning"),
                                       QStringLiteral("critical"), QStringLiteral("fatal") };
    return std::max<int>(0, names.indexOf(type));
}

QString locationString(const QVariant &value)
{
    if (value.canConvert<SourceLocation>()) {
        const auto location = value.value<SourceLocation>();
        return location.isValid() ? location.displayString() : QString();
    }
    const auto locations = value.value<QVector<SourceLocation>>();
    return locations.isEmpty() ? QString() : locations.first().displayString();
}
}

AgentTools::AgentTools(QObject *parent)
    : QObject(parent)
    , m_session(new AgentSession(this))
{
    ObjectBroker::registerClientObjectFactoryCallback<ProblemReporterInterface *>(createProblemReporterClient);
}

AgentTools::~AgentTools() = default;

QJsonObject AgentTools::error(const QString &message)
{
    QJsonObject result;
    result.insert(QStringLiteral("error"), message);
    return result;
}

QJsonArray AgentTools::descriptions()
{
    QJsonObject launchProps;
    launchProps.insert(QStringLiteral("program"), schemaProperty("string", "Executable to start, a path or a name in PATH"));
    QJsonObject argsProp = schemaProperty("array", "Arguments for the program");
    argsProp.insert(QStringLiteral("items"), QJsonObject { { QStringLiteral("type"), QStringLiteral("string") } });
    launchProps.insert(QStringLiteral("args"), argsProp);
    launchProps.insert(QStringLiteral("cwd"), schemaProperty("string", "Working directory"));
    launchProps.insert(QStringLiteral("env"), schemaProperty("object", "Extra environment variables"));
    launchProps.insert(QStringLiteral("platform"), schemaProperty("string", "Qt platform plugin, 'offscreen' (default), or 'native' to keep the default"));
    launchProps.insert(QStringLiteral("timeout_ms"), schemaProperty("integer", "How long to wait for the probe, default 30000"));

    QJsonObject findProps;
    findProps.insert(QStringLiteral("type"), schemaProperty("string", "Class or QML type name, case-insensitive substring"));
    findProps.insert(QStringLiteral("name"), schemaProperty("string", "objectName or QML id, case-insensitive substring"));
    findProps.insert(QStringLiteral("text_contains"), schemaProperty("string", "Only objects whose 'text' property contains this, needs 'type' or 'name' too"));
    findProps.insert(QStringLiteral("limit"), schemaProperty("integer", "Maximum number of results, default 20"));

    QJsonObject treeProps;
    treeProps.insert(QStringLiteral("root"), schemaProperty("string", "Object id to start at, default: all top-level objects"));
    treeProps.insert(QStringLiteral("depth"), schemaProperty("integer", "Levels to show, default 3"));
    treeProps.insert(QStringLiteral("limit"), schemaProperty("integer", "Maximum number of objects, default 150"));

    QJsonObject infoProps;
    infoProps.insert(QStringLiteral("id"), schemaProperty("string", "Object id from find_objects or object_tree"));
    QJsonObject namesProp = schemaProperty("array", "Only these properties");
    namesProp.insert(QStringLiteral("items"), QJsonObject { { QStringLiteral("type"), QStringLiteral("string") } });
    infoProps.insert(QStringLiteral("properties"), namesProp);
    infoProps.insert(QStringLiteral("filter"), schemaProperty("string", "Only properties whose name contains this"));
    infoProps.insert(QStringLiteral("types"), schemaProperty("boolean", "Also return the property types"));
    infoProps.insert(QStringLiteral("limit"), schemaProperty("integer", "Maximum number of properties, default 80"));

    QJsonObject messageProps;
    messageProps.insert(QStringLiteral("min_type"), schemaProperty("string", "debug (default), info, warning, critical or fatal"));
    messageProps.insert(QStringLiteral("contains"), schemaProperty("string", "Only messages containing this"));
    messageProps.insert(QStringLiteral("limit"), schemaProperty("integer", "Number of the newest matching messages, default 30"));

    QJsonObject problemProps;
    problemProps.insert(QStringLiteral("scan"), schemaProperty("boolean", "Run all problem checks first, default true"));
    problemProps.insert(QStringLiteral("check"), schemaProperty("string", "Only problems of checks whose id contains this, e.g. BindingLoop, QuickItemChecker, ConnectionsCheck"));
    problemProps.insert(QStringLiteral("contains"), schemaProperty("string", "Only problems whose description or location contains this"));
    problemProps.insert(QStringLiteral("include_qt"), schemaProperty("boolean", "Also report problems located in Qt's own code and QML, default false"));
    problemProps.insert(QStringLiteral("limit"), schemaProperty("integer", "Maximum number of problems, default 30"));

    QJsonObject modelProps;
    modelProps.insert(QStringLiteral("model"), schemaProperty("string", "Object id of the model; omit to list all models and their proxies"));
    QJsonObject parentProp = schemaProperty("array", "Row numbers leading to the parent item in a tree model, default: top level");
    parentProp.insert(QStringLiteral("items"), QJsonObject { { QStringLiteral("type"), QStringLiteral("integer") } });
    modelProps.insert(QStringLiteral("parent"), parentProp);
    modelProps.insert(QStringLiteral("first_row"), schemaProperty("integer", "First row, default 0"));
    modelProps.insert(QStringLiteral("rows"), schemaProperty("integer", "Number of rows, default 30"));
    modelProps.insert(QStringLiteral("columns"), schemaProperty("integer", "Number of columns, default 8"));
    modelProps.insert(QStringLiteral("roles"), schemaProperty("boolean", "Return all roles with a value of the first column, as QML views see them, instead of the display text of each column. Slower, use few rows"));

    QJsonObject detachProps;
    detachProps.insert(QStringLiteral("terminate"), schemaProperty("boolean", "Terminate the target, default true if it was launched"));

    QJsonObject attachProps;
    attachProps.insert(QStringLiteral("pid"), schemaProperty("integer", "Process id"));
    attachProps.insert(QStringLiteral("timeout_ms"), schemaProperty("integer", "How long to wait for the probe, default 30000"));

    QJsonObject outputProps;
    outputProps.insert(QStringLiteral("lines"), schemaProperty("integer", "Number of lines, default 40"));

    return QJsonArray {
        tool("launch", "Start a Qt application with the GammaRay probe injected and connect to it. Runs headless (offscreen) by default.", launchProps, { QStringLiteral("program") }),
        tool("attach", "Inject the GammaRay probe into a running Qt application and connect to it.", attachProps, { QStringLiteral("pid") }),
        tool("detach", "Disconnect from the target.", detachProps),
        tool("status", "Whether a target is connected, and why it got disconnected."),
        tool("find_objects", "Search all QObjects of the target, including QML items. Returns ids for the other tools and the path of each object (Type#name segments, name is the objectName or QML id).", findProps),
        tool("object_tree", "Show the QObject tree (parent/child), as indented lines: id Type#name [children].", treeProps),
        tool("object_info", "Properties of an object (Q_PROPERTYs, dynamic and QML properties), its path and where it was created or declared.", infoProps, { QStringLiteral("id") }),
        tool("messages", "Log messages of the target (qDebug, qWarning, QML warnings), oldest first.", messageProps),
        tool("problems", "Run GammaRay's problem checks: binding loops, QtQuick items visible but out of view, broken connections, thread affinity, and more.", problemProps),
        tool("dump_model", "List the item models of the target, or show the content of one.", modelProps),
        tool("output", "The last lines the launched target wrote to stdout and stderr, including warnings from before the probe started, also after the target exited.", outputProps),
    };
}

QJsonObject AgentTools::call(const QString &name, const QJsonObject &args)
{
    if (name == QLatin1String("launch"))
        return m_session->launch(args);
    if (name == QLatin1String("attach"))
        return m_session->attach(args);
    if (name == QLatin1String("status"))
        return m_session->status();
    if (name == QLatin1String("output"))
        return output(args);

    using Tool = QJsonObject (AgentTools::*)(const QJsonObject &);
    static const QHash<QString, Tool> tools = {
        { QStringLiteral("find_objects"), &AgentTools::findObjects },
        { QStringLiteral("object_tree"), &AgentTools::objectTree },
        { QStringLiteral("object_info"), &AgentTools::objectInfo },
        { QStringLiteral("messages"), &AgentTools::messages },
        { QStringLiteral("problems"), &AgentTools::problems },
        { QStringLiteral("dump_model"), &AgentTools::dumpModel },
    };
    const auto tool = tools.value(name);
    if (!tool && name != QLatin1String("detach"))
        return error(QStringLiteral("unknown tool '%1'").arg(name));
    if (!m_session->isConnected()) {
        auto result = error(QStringLiteral("not connected to a target"));
        result.insert(QStringLiteral("status"), m_session->status());
        return result;
    }
    if (name == QLatin1String("detach"))
        return m_session->detach(args);
    return (this->*tool)(args);
}

QAbstractItemModel *AgentTools::model(const QString &name) const
{
    return ObjectBroker::model(name);
}

QString AgentTools::idFor(const QModelIndex &index)
{
    const auto objectId = index.sibling(index.row(), 0).data(ObjectModel::ObjectIdRole).value<ObjectId>();
    if (objectId.isNull())
        return QString();
    auto &id = m_ids[objectId.id()];
    if (id.isEmpty()) {
        id = QStringLiteral("o%1").arg(m_ids.size());
        m_objects.insert(id, objectId);
    }
    return id;
}

ObjectId AgentTools::objectFor(const QString &id) const
{
    return m_objects.value(id);
}

QVector<AgentTools::ObjectNode> AgentTools::objectNodes(const QModelIndex &root, int maxDepth, bool *complete)
{
    auto tree = model(QLatin1String(ObjectTreeModel));
    *complete = ModelFetcher::fetch(tree, root, maxDepth, MaxObjects, 0, 30000);

    QVector<ObjectNode> nodes;
    const auto rootPath = pathOf(root);
    std::function<void(const QModelIndex &, const QString &, int)> visit = [&](const QModelIndex &parent, const QString &parentPath, int depth) {
        const int rows = tree->rowCount(parent);
        for (int row = 0; row < rows; ++row) {
            const auto index = tree->index(row, 0, parent);
            ObjectNode node;
            node.id = idFor(index);
            node.type = typeOf(index);
            node.name = nameOf(index);
            node.path = parentPath.isEmpty() ? segment(index) : parentPath + QLatin1Char('/') + segment(index);
            node.depth = depth;
            node.children = tree->rowCount(index);
            m_treeIndexes.insert(node.id, QPersistentModelIndex(index));
            nodes.push_back(node);
            if (depth + 1 < maxDepth)
                visit(index, node.path, depth + 1);
        }
    };
    visit(root, rootPath, 0);
    return nodes;
}

QModelIndex AgentTools::indexInTree(const QString &id)
{
    auto index = m_treeIndexes.value(id);
    if (index.isValid())
        return index;
    bool complete = false;
    objectNodes(QModelIndex(), MaxObjects, &complete);
    return m_treeIndexes.value(id);
}

bool AgentTools::selectObject(const QString &id, const QString &toolId, QAbstractItemModel *changedModel)
{
    // the object inspector follows every selection, the model inspector only that of models
    const bool forModelInspector = toolId == QLatin1String(ModelInspectorTool);
    if ((forModelInspector ? m_selectedModel : m_selectedObject) == id)
        return true;
    const auto objectId = objectFor(id);
    if (objectId.isNull())
        return false;
    // RemoteModel only hears about changes of what it loaded already
    ModelFetcher::fetch(changedModel, QModelIndex(), 1, 1);
    ObjectBroker::object<ToolManagerInterface *>()->selectObject(objectId, toolId);
    if (ModelFetcher::waitForChange(changedModel, 1500))
        ModelFetcher::waitUntilQuiet(changedModel, 20, 1000);
    m_selectedObject = id;
    if (forModelInspector || m_modelIds.contains(id))
        m_selectedModel = id;
    return true;
}

QJsonObject AgentTools::properties(const QString &id, const QStringList &names, const QString &filter, int limit,
                                   int *count, QJsonObject *types)
{
    auto propertyModel = model(QLatin1String(PropertyModel));
    selectObject(id, QLatin1String(ObjectInspectorTool), propertyModel);
    ModelFetcher::fetch(propertyModel, QModelIndex(), 1, 5000);

    QJsonObject properties;
    *count = 0;
    const int rows = propertyModel->rowCount();
    for (int row = 0; row < rows; ++row) {
        const auto name = propertyModel->index(row, 0).data().toString();
        if (!names.isEmpty() && !names.contains(name))
            continue;
        if (!filter.isEmpty() && !name.contains(filter, Qt::CaseInsensitive))
            continue;
        ++*count;
        if (properties.size() >= limit)
            continue;
        const auto valueIndex = propertyModel->index(row, 1);
        auto value = valueIndex.data().toString();
        // booleans are shown as check boxes
        const auto checkState = valueIndex.data(Qt::CheckStateRole);
        if (value.isEmpty() && checkState.isValid())
            value = checkState.toInt() == Qt::Checked ? QStringLiteral("true") : QStringLiteral("false");
        properties.insert(name, value);
        if (types)
            types->insert(name, propertyModel->index(row, 2).data().toString());
    }
    return properties;
}

QJsonObject AgentTools::findObjects(const QJsonObject &args)
{
    const auto type = stringArg(args, "type");
    const auto name = stringArg(args, "name");
    const auto text = stringArg(args, "text_contains");
    const int limit = intArg(args, "limit", 20);
    if (!text.isEmpty() && type.isEmpty() && name.isEmpty())
        return error(QStringLiteral("'text_contains' needs 'type' or 'name' too, reading the text of every object is too slow"));

    bool complete = false;
    const auto nodes = objectNodes(QModelIndex(), MaxObjects, &complete);
    QJsonArray objects;
    int count = 0;
    int textChecked = 0;
    for (const auto &node : nodes) {
        if (!type.isEmpty() && !node.type.contains(type, Qt::CaseInsensitive))
            continue;
        if (!name.isEmpty() && !node.name.contains(name, Qt::CaseInsensitive))
            continue;
        QString nodeText;
        if (!text.isEmpty()) {
            if (++textChecked > 200)
                break;
            int found = 0;
            nodeText = properties(node.id, { QStringLiteral("text") }, QString(), 1, &found).value(QLatin1String("text")).toString();
            if (!nodeText.contains(text, Qt::CaseInsensitive))
                continue;
        }
        ++count;
        if (objects.size() >= limit)
            continue;
        QJsonObject object;
        object.insert(QStringLiteral("id"), node.id);
        object.insert(QStringLiteral("path"), node.path);
        if (!nodeText.isEmpty())
            object.insert(QStringLiteral("text"), nodeText);
        objects.push_back(object);
    }

    QJsonObject result;
    result.insert(QStringLiteral("count"), count);
    result.insert(QStringLiteral("more"), count > objects.size());
    if (textChecked > 200)
        result.insert(QStringLiteral("note"), QStringLiteral("stopped after reading the text of 200 objects, narrow 'type' or 'name'"));
    if (!complete)
        result.insert(QStringLiteral("note"), QStringLiteral("the object tree didn't finish loading, results may be incomplete"));
    result.insert(QStringLiteral("objects"), objects);
    return result;
}

QJsonObject AgentTools::objectTree(const QJsonObject &args)
{
    const auto rootId = stringArg(args, "root");
    const int depth = std::max(1, intArg(args, "depth", 3));
    const int limit = intArg(args, "limit", 150);

    QModelIndex root;
    if (!rootId.isEmpty()) {
        root = indexInTree(rootId);
        if (!root.isValid())
            return error(QStringLiteral("unknown object '%1'").arg(rootId));
    }
    bool complete = false;
    const auto nodes = objectNodes(root, depth, &complete);

    QString text;
    int shown = 0;
    for (int i = 0; i < nodes.size() && shown < limit; ++i) {
        const auto &node = nodes.at(i);
        ++shown;
        text += QString(node.depth * 2, QLatin1Char(' ')) + node.id + QLatin1Char(' ') + node.type;
        if (!node.name.isEmpty())
            text += QLatin1Char('#') + node.name;
        if (node.children > 0 && node.depth + 1 >= depth)
            text += QStringLiteral(" [%1 children]").arg(node.children);
        // collapse runs of unnamed childless siblings of the same type, like attached objects
        int same = 0;
        while (node.name.isEmpty() && node.children == 0 && i + same + 1 < nodes.size()) {
            const auto &next = nodes.at(i + same + 1);
            if (next.depth != node.depth || next.type != node.type || !next.name.isEmpty() || next.children != 0)
                break;
            ++same;
        }
        if (same > 0) {
            text += QStringLiteral(" (and %1 more: %2..%3)").arg(same).arg(nodes.at(i + 1).id, nodes.at(i + same).id);
            i += same;
        }
        text += QLatin1Char('\n');
    }

    QJsonObject result;
    if (root.isValid())
        result.insert(QStringLiteral("root_path"), pathOf(root));
    result.insert(QStringLiteral("objects"), nodes.size());
    result.insert(QStringLiteral("more"), shown >= limit);
    if (!complete)
        result.insert(QStringLiteral("note"), QStringLiteral("the object tree didn't finish loading"));
    result.insert(QStringLiteral("tree"), text);
    return result;
}

QJsonObject AgentTools::objectInfo(const QJsonObject &args)
{
    const auto id = stringArg(args, "id");
    const auto index = indexInTree(id);
    if (!index.isValid())
        return error(QStringLiteral("unknown object '%1', or it was destroyed").arg(id));

    QJsonObject result;
    result.insert(QStringLiteral("id"), id);
    result.insert(QStringLiteral("path"), pathOf(index));

    // the locations are only requested when asked for
    for (const auto role : { ObjectModel::CreationLocationRole, ObjectModel::DeclarationLocationRole })
        index.data(role);
    ModelFetcher::waitUntilQuiet(const_cast<QAbstractItemModel *>(index.model()), 30, 1000);
    const auto created = locationString(index.data(ObjectModel::CreationLocationRole));
    if (!created.isEmpty())
        result.insert(QStringLiteral("created_at"), created);
    const auto declared = locationString(index.data(ObjectModel::DeclarationLocationRole));
    if (!declared.isEmpty())
        result.insert(QStringLiteral("declared_at"), declared);

    const auto names = stringListArg(args, "properties");
    const auto filter = stringArg(args, "filter");
    const bool withTypes = args.value(QLatin1String("types")).toBool();
    const int limit = intArg(args, "limit", 80);

    int count = 0;
    QJsonObject types;
    const auto properties = this->properties(id, names, filter, limit, &count, withTypes ? &types : nullptr);
    result.insert(QStringLiteral("count"), count);
    result.insert(QStringLiteral("more"), count > properties.size());
    result.insert(QStringLiteral("properties"), properties);
    if (withTypes)
        result.insert(QStringLiteral("types"), types);
    return result;
}

QJsonObject AgentTools::messages(const QJsonObject &args)
{
    const int minSeverity = severity(stringArg(args, "min_type"));
    const auto contains = stringArg(args, "contains");
    const int limit = intArg(args, "limit", 30);

    auto messageModel = model(QLatin1String(MessageModel));
    // the newest messages are at the end, learn the row count first
    messageModel->rowCount();
    ModelFetcher::waitUntilQuiet(messageModel, 40, 2000);
    const int window = 5000;
    const int first = std::max(0, messageModel->rowCount() - window);
    ModelFetcher::fetch(messageModel, QModelIndex(), 1, window, first);

    QStringList matches;
    const int rows = messageModel->rowCount();
    for (int row = first; row < rows; ++row) {
        const auto typeIndex = messageModel->index(row, 0);
        const int type = typeIndex.data(MessageModelRole::Type).toInt();
        if (severity(type) < minSeverity)
            continue;
        const auto message = messageModel->index(row, MessageModelColumn::Message).data().toString();
        if (!contains.isEmpty() && !message.contains(contains, Qt::CaseInsensitive))
            continue;
        QString line = messageType(type) + QLatin1Char(' ') + message;
        const auto fileIndex = messageModel->index(row, MessageModelColumn::File);
        const auto file = fileIndex.data().toString();
        if (!file.isEmpty())
            line += QStringLiteral(" (at %1:%2)").arg(file).arg(fileIndex.data(MessageModelRole::Line).toInt());
        const auto category = messageModel->index(row, MessageModelColumn::Category).data().toString();
        if (!category.isEmpty() && category != QLatin1String("default"))
            line += QStringLiteral(" [%1]").arg(category);
        matches.push_back(line);
    }

    QJsonObject result;
    result.insert(QStringLiteral("count"), matches.size());
    result.insert(QStringLiteral("more"), matches.size() > limit);
    result.insert(QStringLiteral("messages"), QJsonArray::fromStringList(matches.mid(std::max<qsizetype>(0, matches.size() - limit))));
    if (rows == 0)
        result.insert(QStringLiteral("note"), QStringLiteral("messages from before the probe started, e.g. while QML gets loaded before the event loop runs, are only in the output tool"));
    return result;
}

QJsonObject AgentTools::problems(const QJsonObject &args)
{
    const int limit = intArg(args, "limit", 30);
    QJsonObject result;
    if (args.value(QLatin1String("scan")).toBool(true)) {
        auto reporter = ObjectBroker::object<ProblemReporterInterface *>();
        bool finished = false;
        const auto connection = connect(reporter, &ProblemReporterInterface::problemScansFinished, this, [&finished] { finished = true; });
        reporter->requestScan();
        QElapsedTimer timer;
        timer.start();
        while (!finished && timer.elapsed() < 15000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            QThread::msleep(1);
        }
        disconnect(connection);
        if (!finished)
            result.insert(QStringLiteral("note"), QStringLiteral("the scan didn't finish within 15 s, results may be incomplete"));
    }

    auto problemModel = model(QLatin1String(ProblemModel));
    ModelFetcher::waitUntilQuiet(problemModel, 40, 2000);
    ModelFetcher::fetch(problemModel, QModelIndex(), 1, 5000);
    // object paths need the object tree, load it once
    bool complete = false;
    if (problemModel->rowCount() > 0)
        objectNodes(QModelIndex(), MaxObjects, &complete);

    const auto check = stringArg(args, "check");
    const auto contains = stringArg(args, "contains");
    const bool includeQt = args.value(QLatin1String("include_qt")).toBool();
    QJsonArray problems;
    int count = 0;
    int hidden = 0;
    const int rows = problemModel->rowCount();
    for (int row = 0; row < rows; ++row) {
        const auto index = problemModel->index(row, 0);
        // the id ends with the address of the object
        const auto checkId = index.data(ProblemModelRoles::ProblemIdRole).toString().section(QLatin1Char(':'), 0, 0);
        const auto description = index.data().toString();
        const auto location = problemModel->index(row, 1).data().toString();
        if (!check.isEmpty() && !checkId.contains(check, Qt::CaseInsensitive))
            continue;
        if (!contains.isEmpty() && !description.contains(contains, Qt::CaseInsensitive) && !location.contains(contains, Qt::CaseInsensitive))
            continue;
        // problems inside Qt itself are rarely what the agent is after
        if (!includeQt && (location.startsWith(QLatin1String("qrc:/qt-project.org/")) || location.contains(QLatin1String("/qtbase/")) || location.contains(QLatin1String("/qtdeclarative/")) || location.isEmpty() || checkId.endsWith(QLatin1String("ThreadAffinityCheck.Self")))) {
            ++hidden;
            continue;
        }
        ++count;
        if (problems.size() >= limit)
            continue;
        QJsonObject problem;
        problem.insert(QStringLiteral("check"), checkId.section(QLatin1Char('.'), -2));
        problem.insert(QStringLiteral("description"), description);
        if (!location.isEmpty())
            problem.insert(QStringLiteral("location"), location);
        const auto id = idFor(index);
        if (!id.isEmpty()) {
            problem.insert(QStringLiteral("object"), id);
            const auto treeIndex = m_treeIndexes.value(id);
            if (treeIndex.isValid())
                problem.insert(QStringLiteral("path"), pathOf(treeIndex));
        }
        problems.push_back(problem);
    }
    if (hidden > 0)
        result.insert(QStringLiteral("hidden"), QStringLiteral("%1 problems in Qt's own code or without location, see include_qt").arg(hidden));
    result.insert(QStringLiteral("count"), count);
    result.insert(QStringLiteral("more"), count > problems.size());
    result.insert(QStringLiteral("problems"), problems);
    return result;
}

QJsonObject AgentTools::dumpModel(const QJsonObject &args)
{
    const auto modelId = stringArg(args, "model");
    if (modelId.isEmpty()) {
        auto models = model(QLatin1String(ModelModel));
        ModelFetcher::fetch(models, QModelIndex(), 8, 5000);
        QString text;
        int count = 0;
        std::function<void(const QModelIndex &, int)> visit = [&](const QModelIndex &parent, int depth) {
            for (int row = 0; row < models->rowCount(parent); ++row) {
                const auto index = models->index(row, 0, parent);
                const auto id = idFor(index);
                m_modelIds.insert(id);
                text += QString(depth * 2, QLatin1Char(' ')) + id + QLatin1Char(' ') + segment(index) + QLatin1Char('\n');
                ++count;
                visit(index, depth + 1);
            }
        };
        visit(QModelIndex(), 0);
        QJsonObject result;
        result.insert(QStringLiteral("count"), count);
        result.insert(QStringLiteral("note"), QStringLiteral("proxy models are indented below their source model"));
        result.insert(QStringLiteral("models"), text);
        return result;
    }

    if (objectFor(modelId).isNull())
        return error(QStringLiteral("unknown model '%1', use dump_model without arguments to list them").arg(modelId));

    auto content = model(QLatin1String(ModelContentModel));
    selectObject(modelId, QLatin1String(ModelInspectorTool), content);

    QModelIndex parent;
    const auto parentRows = args.value(QLatin1String("parent")).toArray();
    for (const auto &row : parentRows) {
        ModelFetcher::fetch(content, parent, 1, row.toInt() + 1);
        const auto index = content->index(row.toInt(), 0, parent);
        if (!index.isValid())
            return error(QStringLiteral("there is no row %1 in the parent").arg(row.toInt()));
        parent = index;
    }

    const int firstRow = std::max(0, intArg(args, "first_row", 0));
    const int rows = std::max(0, intArg(args, "rows", 30));
    const int columns = std::max(1, intArg(args, "columns", 8));
    ModelFetcher::fetch(content, parent, 1, rows, firstRow);
    const int columnCount = content->columnCount(parent);
    for (int column = 0; column < std::min(columns, columnCount); ++column)
        content->headerData(column, Qt::Horizontal);
    ModelFetcher::waitUntilQuiet(content, 30, 1000);

    QJsonArray headers;
    for (int column = 0; column < std::min(columns, columnCount); ++column)
        headers.push_back(content->headerData(column, Qt::Horizontal).toString());

    QJsonArray rowData;
    const int rowCount = content->rowCount(parent);
    const bool withRoles = args.value(QLatin1String("roles")).toBool();
    auto cellModel = model(QLatin1String(ModelCellModel));
    auto selection = ObjectBroker::selectionModel(content);
    for (int row = firstRow; row < std::min(rowCount, firstRow + rows); ++row) {
        if (withRoles) {
            // the content model only carries the display text, the probe lists the roles of
            // the selected cell
            selection->select(content->index(row, 0, parent), QItemSelectionModel::ClearAndSelect);
            if (ModelFetcher::waitForChange(cellModel, 1000))
                ModelFetcher::waitUntilQuiet(cellModel, 20, 1000);
            ModelFetcher::fetch(cellModel, QModelIndex(), 1, 200);
            QJsonObject roles;
            for (int roleRow = 0; roleRow < cellModel->rowCount(); ++roleRow) {
                const auto value = cellModel->index(roleRow, 1).data().toString();
                if (!value.isEmpty() && value != QLatin1String("<invalid>"))
                    roles.insert(cellModel->index(roleRow, 0).data().toString(), value);
            }
            rowData.push_back(roles);
            continue;
        }
        QJsonArray cells;
        for (int column = 0; column < std::min(columns, columnCount); ++column)
            cells.push_back(content->index(row, column, parent).data().toString());
        const auto children = content->hasChildren(content->index(row, 0, parent));
        if (children)
            cells.push_back(QStringLiteral("[has children]"));
        rowData.push_back(cells);
    }

    QJsonObject result;
    result.insert(QStringLiteral("model"), modelId);
    result.insert(QStringLiteral("path"), pathOf(indexInTree(modelId)));
    result.insert(QStringLiteral("row_count"), rowCount);
    result.insert(QStringLiteral("column_count"), columnCount);
    result.insert(QStringLiteral("headers"), headers);
    result.insert(QStringLiteral("first_row"), firstRow);
    result.insert(QStringLiteral("rows"), rowData);
    result.insert(QStringLiteral("more"), firstRow + rows < rowCount || columns < columnCount);
    return result;
}

QJsonObject AgentTools::output(const QJsonObject &args) const
{
    const int lines = intArg(args, "lines", 40);
    // a warning in a binding or a delegate repeats many times
    QStringList collapsed;
    int repeats = 0;
    const auto flush = [&collapsed, &repeats] {
        if (repeats > 0)
            collapsed.last() += QStringLiteral(" (repeated %1 times)").arg(repeats + 1);
        repeats = 0;
    };
    const auto output = m_session->output();
    for (const auto &line : output) {
        if (!collapsed.isEmpty() && collapsed.last() == line) {
            ++repeats;
            continue;
        }
        flush();
        collapsed.push_back(line);
    }
    flush();
    QJsonObject result;
    result.insert(QStringLiteral("status"), m_session->status());
    result.insert(QStringLiteral("more"), collapsed.size() > lines);
    result.insert(QStringLiteral("lines"), QJsonArray::fromStringList(collapsed.mid(std::max<qsizetype>(0, collapsed.size() - lines))));
    return result;
}

#include "agenttools.moc"
