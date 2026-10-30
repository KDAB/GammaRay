/*
  agenttools.cpp

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "agenttools.h"
#include "agentsession.h"

#include <common/endpoint.h>
#include <common/objectbroker.h>
#include <common/tools/agentquery/agentqueryinterface.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QThread>

using namespace GammaRay;

namespace {
class AgentQueryClient : public AgentQueryInterface
{
    Q_OBJECT
    Q_INTERFACES(GammaRay::AgentQueryInterface)
public:
    using AgentQueryInterface::AgentQueryInterface;
    void query(quint64 id, const QString &tool, const QByteArray &arguments) override
    {
        Endpoint::instance()->invokeObject(objectName(), "query", { id, tool, arguments });
    }
};

QObject *createAgentQueryClient(const QString &, QObject *parent)
{
    return new AgentQueryClient(parent);
}

QJsonObject schemaProperty(const char *type, const char *description)
{
    QJsonObject p { { QStringLiteral("type"), QLatin1String(type) }, { QStringLiteral("description"), QLatin1String(description) } };
    if (qstrcmp(type, "array") == 0)
        p.insert(QStringLiteral("items"), QJsonObject());
    return p;
}

QJsonObject tool(const char *name, const char *description, const QJsonObject &properties = {},
                 const QStringList &required = {})
{
    QJsonObject schema { { QStringLiteral("type"), QStringLiteral("object") }, { QStringLiteral("properties"), properties } };
    if (!required.isEmpty())
        schema.insert(QStringLiteral("required"), QJsonArray::fromStringList(required));
    return { { QStringLiteral("name"), QLatin1String(name) },
             { QStringLiteral("description"), QLatin1String(description) },
             { QStringLiteral("inputSchema"), schema } };
}

const char ObjectArg[] = "Object: an id (o12), a path (Main#window/ToolBar#bar/Button#ok) or a unique objectName, QML id or type";
const char ModelArg[] = "Item model: an id, a path or a unique name, see dump_model without arguments";
}

AgentTools::AgentTools(QObject *parent)
    : QObject(parent)
    , m_session(new AgentSession(this))
{
    ObjectBroker::registerClientObjectFactoryCallback<AgentQueryInterface *>(createAgentQueryClient);
}

AgentTools::~AgentTools() = default;

QJsonObject AgentTools::error(const QString &message)
{
    return { { QStringLiteral("error"), message } };
}

QString AgentTools::guide()
{
    return QStringLiteral(
        "gammaray-agent inspects and drives a running Qt application through GammaRay's probe.\n"
        "\n"
        "Session: launch starts the target headless with the probe (attach injects it into a running one). "
        "Keep the session while you work: after changing and rebuilding the target, call restart, which launches it "
        "again with the same arguments. Only detach when you are done.\n"
        "\n"
        "Objects can be given as an id from an earlier answer (o12, valid until the target restarts), as a path "
        "(Main#window/AppToolBar#appToolBar/ToolButton#exportButton: Type#name segments along the QObject parents, "
        "[n] tells same-looking siblings apart, it may start at any object and stays valid across restarts), "
        "or as an objectName, QML id or type that is unique.\n"
        "\n"
        "Which tool:\n"
        "- QtQuick layout and geometry: item_tree, the visual items of a subtree with geometry, implicit size, "
        "Layout.* values, what a layout's children need, and flags like OUTSIDE WINDOW, in one call. It hides the "
        "items Qt creates inside its controls (internals=true shows them), depth counts the application's items.\n"
        "- Finding objects: find_objects; give it properties to read them for all matches at once.\n"
        "- Values and origin of one object: object_info (with properties: only those, also Layout.minimumWidth or anchors.left).\n"
        "- Why a property has its value, binding loops: bindings shows a binding and everything it reads.\n"
        "- Item models: dump_model lists them (with proxies) or shows rows; roles=true shows what QML delegates see. "
        "check_model runs QAbstractItemModelTester; launch with check_models=true checks every model from its creation.\n"
        "- Log: messages (seen by the probe), output (stdout and stderr, also from before the probe started and after a crash).\n"
        "- Reproducing: invoke_method calls slots, signals and Q_INVOKABLE methods; set_property writes properties.\n"
        "- problems runs GammaRay's checks; they are broad, prefer the tools above when you know what to look at.\n"
        "\n"
        "Every call is a round trip for you: ask several questions at once with batch, e.g. launch or restart followed by "
        "item_tree and messages. On the command line, several calls can also go into one shell command.\n"
        "\n"
        "Answers are trimmed: \"more\": true means there is more, raise limit or narrow the question.");
}

QJsonArray AgentTools::descriptions()
{
    QJsonObject launch {
        { QStringLiteral("program"), schemaProperty("string", "Executable, a path or a name in PATH") },
        { QStringLiteral("args"), schemaProperty("array", "Arguments, strings") },
        { QStringLiteral("cwd"), schemaProperty("string", "Working directory") },
        { QStringLiteral("env"), schemaProperty("object", "Extra environment variables") },
        { QStringLiteral("platform"), schemaProperty("string", "Qt platform plugin, 'offscreen' (default) or 'native'") },
        { QStringLiteral("check_models"), schemaProperty("boolean", "Check every item model with QAbstractItemModelTester from its creation, see check_model") },
        { QStringLiteral("timeout_ms"), schemaProperty("integer", "How long to wait for the probe, default 30000") },
    };
    QJsonObject attach {
        { QStringLiteral("pid"), schemaProperty("integer", "Process id") },
        { QStringLiteral("timeout_ms"), schemaProperty("integer", "How long to wait for the probe, default 30000") },
    };
    QJsonObject detach { { QStringLiteral("terminate"), schemaProperty("boolean", "Terminate the target, default true if it was launched") } };
    QJsonObject output { { QStringLiteral("lines"), schemaProperty("integer", "Number of lines, default 40") } };
    QJsonObject find {
        { QStringLiteral("type"), schemaProperty("string", "Class, base class or QML type, case-insensitive substring") },
        { QStringLiteral("name"), schemaProperty("string", "objectName or QML id, case-insensitive substring") },
        { QStringLiteral("text_contains"), schemaProperty("string", "Only objects whose text property contains this") },
        { QStringLiteral("properties"), schemaProperty("array", "Property names to read for each match, e.g. [\"visible\", \"width\", \"Layout.minimumWidth\"]") },
        { QStringLiteral("limit"), schemaProperty("integer", "Maximum number of results, default 20") },
    };
    QJsonObject tree {
        { QStringLiteral("root"), schemaProperty("string", ObjectArg) },
        { QStringLiteral("depth"), schemaProperty("integer", "Levels to show, default 3") },
        { QStringLiteral("limit"), schemaProperty("integer", "Maximum number of lines, default 150") },
    };
    QJsonObject info {
        { QStringLiteral("id"), schemaProperty("string", ObjectArg) },
        { QStringLiteral("properties"), schemaProperty("array", "Only these properties; grouped and attached ones too, e.g. anchors.left, Layout.minimumWidth") },
        { QStringLiteral("filter"), schemaProperty("string", "Only properties whose name contains this") },
        { QStringLiteral("types"), schemaProperty("boolean", "Also return the property types") },
        { QStringLiteral("limit"), schemaProperty("integer", "Maximum number of properties, default 80") },
    };
    QJsonObject items {
        { QStringLiteral("root"), schemaProperty("string", "Item or window to start at (see objects), default: all QtQuick windows") },
        { QStringLiteral("depth"), schemaProperty("integer", "Levels to show, default 8") },
        { QStringLiteral("limit"), schemaProperty("integer", "Maximum number of lines, default 150") },
        { QStringLiteral("show_hidden"), schemaProperty("boolean", "Also show the children of invisible items") },
        { QStringLiteral("internals"), schemaProperty("boolean", "Also show the items Qt creates inside its controls, like backgrounds and content items") },
    };
    QJsonObject dump {
        { QStringLiteral("model"), schemaProperty("string", "Item model (see objects); omit to list all models and their proxies") },
        { QStringLiteral("parent"), schemaProperty("array", "Row numbers leading to the parent item in a tree model") },
        { QStringLiteral("first_row"), schemaProperty("integer", "First row, default 0") },
        { QStringLiteral("rows"), schemaProperty("integer", "Number of rows, default 30") },
        { QStringLiteral("columns"), schemaProperty("integer", "Number of columns, default 8") },
        { QStringLiteral("roles"), schemaProperty("boolean", "All named roles of the first column, as QML delegates see them, instead of the display text of each column") },
    };
    QJsonObject check { { QStringLiteral("model"), schemaProperty("string", ModelArg) } };
    QJsonObject bindingArgs {
        { QStringLiteral("id"), schemaProperty("string", ObjectArg) },
        { QStringLiteral("property"), schemaProperty("string", "Only the binding of this property") },
        { QStringLiteral("depth"), schemaProperty("integer", "How far to follow dependencies, default 6") },
    };
    QJsonObject problemArgs {
        { QStringLiteral("check"), schemaProperty("string", "Only checks whose id contains this, e.g. BindingLoop, QuickItemChecker") },
        { QStringLiteral("contains"), schemaProperty("string", "Only problems whose description or location contains this") },
        { QStringLiteral("include_qt"), schemaProperty("boolean", "Also problems located in Qt's own code") },
        { QStringLiteral("scan"), schemaProperty("boolean", "Run the checks first, default true") },
        { QStringLiteral("limit"), schemaProperty("integer", "Maximum number of problems, default 30") },
    };
    QJsonObject messageArgs {
        { QStringLiteral("min_type"), schemaProperty("string", "debug (default), info, warning, critical or fatal") },
        { QStringLiteral("contains"), schemaProperty("string", "Only messages containing this") },
        { QStringLiteral("limit"), schemaProperty("integer", "Number of the newest messages, default 30") },
    };
    QJsonObject invoke {
        { QStringLiteral("id"), schemaProperty("string", ObjectArg) },
        { QStringLiteral("method"), schemaProperty("string", "Name of a slot, signal or Q_INVOKABLE method") },
        { QStringLiteral("args"), schemaProperty("array", "Arguments, converted to the parameter types; objects as locators") },
        { QStringLiteral("queued"), schemaProperty("boolean", "Queue the call instead of waiting for it, for methods that run an event loop like QDialog::exec()") },
    };
    QJsonObject set {
        { QStringLiteral("id"), schemaProperty("string", ObjectArg) },
        { QStringLiteral("property"), schemaProperty("string", "Property name, also grouped or attached like Layout.fillWidth") },
        { QStringLiteral("value"), schemaProperty("string", "New value, converted to the property type; enums by name") },
    };

    QJsonObject batchArgs {
        { QStringLiteral("calls"), schemaProperty("array", "The calls, in order: [{\"tool\": \"restart\"}, {\"tool\": \"item_tree\", \"args\": {\"root\": \"toolBar\"}}]") },
        { QStringLiteral("stop_on_error"), schemaProperty("boolean", "Stop at the first call that fails, default true") },
    };

    return QJsonArray {
        tool("batch", "Run several of these tools in one request and get all answers at once, e.g. restart after a rebuild and then the questions to check the fix.", batchArgs, { QStringLiteral("calls") }),
        tool("launch", "Start a Qt application headless with GammaRay's probe and connect to it.", launch, { QStringLiteral("program") }),
        tool("attach", "Inject GammaRay's probe into a running Qt application and connect to it.", attach, { QStringLiteral("pid") }),
        tool("restart", "Terminate the launched target and launch it again with the same arguments, e.g. after rebuilding it."),
        tool("detach", "Disconnect from the target.", detach),
        tool("status", "Whether a target is connected, and why it got disconnected."),
        tool("output", "The target's stdout and stderr: also messages from before the probe started, and after it exited or crashed.", output),
        tool("find_objects", "Search all QObjects including QML items by type and name; returns ids, paths and optionally property values.", find),
        tool("object_tree", "The QObject parent/child tree as indented lines.", tree),
        tool("object_info", "Properties of an object and where it was created and declared.", info, { QStringLiteral("id") }),
        tool("item_tree", "QtQuick visual item tree with geometry, scene position, implicit size, Layout.* values and flags such as OUTSIDE WINDOW, clipped or hidden.", items),
        tool("dump_model", "List the item models with their proxies, or show rows of one.", dump),
        tool("check_model", "Check an item model with QAbstractItemModelTester, now and on all its later changes.", check, { QStringLiteral("model") }),
        tool("bindings", "The QML bindings of an object and, indented, what each one reads; marks binding loops.", bindingArgs, { QStringLiteral("id") }),
        tool("problems", "Run GammaRay's problem checks: binding loops, items out of view, connections, ...", problemArgs),
        tool("messages", "Log messages seen by the probe, oldest first, repeats counted.", messageArgs),
        tool("invoke_method", "Call a slot, signal or Q_INVOKABLE method of an object.", invoke, { QStringLiteral("id"), QStringLiteral("method") }),
        tool("set_property", "Write a property of an object.", set, { QStringLiteral("id"), QStringLiteral("property"), QStringLiteral("value") }),
    };
}

QJsonObject AgentTools::call(const QString &name, const QJsonObject &args)
{
    if (name == QLatin1String("batch"))
        return batch(args);
    if (name == QLatin1String("launch")) {
        auto result = m_session->launch(args);
        if (!result.contains(QLatin1String("error")))
            m_launchArgs = args;
        return result;
    }
    if (name == QLatin1String("attach"))
        return m_session->attach(args);
    if (name == QLatin1String("restart"))
        return restart();
    if (name == QLatin1String("status"))
        return m_session->status();
    if (name == QLatin1String("output"))
        return output(args);
    if (name == QLatin1String("detach")) {
        if (!m_session->isConnected())
            return error(QStringLiteral("not connected"));
        return m_session->detach(args);
    }
    if (!m_session->isConnected()) {
        auto result = error(QStringLiteral("not connected to a target, use launch or attach"));
        result.insert(QStringLiteral("status"), m_session->status());
        return result;
    }
    return askProbe(name, args);
}

QJsonObject AgentTools::batch(const QJsonObject &args)
{
    const auto calls = args.value(QLatin1String("calls")).toArray();
    const bool stopOnError = args.value(QLatin1String("stop_on_error")).toBool(true);
    QJsonArray results;
    for (const auto &value : calls) {
        const auto entry = value.toObject();
        const auto tool = entry.value(QLatin1String("tool")).toString();
        const auto result = tool == QLatin1String("batch") ? error(QStringLiteral("batch can't contain batch"))
                                                            : call(tool, entry.value(QLatin1String("args")).toObject());
        results.push_back(QJsonObject { { QStringLiteral("tool"), tool }, { QStringLiteral("result"), result } });
        if (stopOnError && result.contains(QLatin1String("error")))
            break;
    }
    QJsonObject result { { QStringLiteral("results"), results } };
    if (results.size() < calls.size())
        result.insert(QStringLiteral("stopped"), QStringLiteral("after an error, %1 calls not run").arg(calls.size() - results.size()));
    return result;
}

QJsonObject AgentTools::askProbe(const QString &tool, const QJsonObject &args)
{
    auto probe = ObjectBroker::object<AgentQueryInterface *>();
    const auto id = ++m_lastQuery;
    QByteArray answer;
    bool answered = false;
    const auto connection = connect(probe, &AgentQueryInterface::answered, this, [&](quint64 answerId, const QByteArray &result) {
        if (answerId != id)
            return;
        answer = result;
        answered = true;
    });
    probe->query(id, tool, QJsonDocument(args).toJson(QJsonDocument::Compact));

    QElapsedTimer timer;
    timer.start();
    while (!answered && m_session->isConnected() && timer.elapsed() < 60000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        if (!answered)
            QThread::msleep(1);
    }
    disconnect(connection);
    if (answered)
        return QJsonDocument::fromJson(answer).object();

    auto result = error(m_session->isConnected() ? QStringLiteral("the probe didn't answer within 60 s, the target may be blocked")
                                                 : QStringLiteral("the target disconnected while answering"));
    result.insert(QStringLiteral("status"), m_session->status());
    const auto lines = m_session->output();
    result.insert(QStringLiteral("last_output"), QJsonArray::fromStringList(lines.mid(std::max<qsizetype>(0, lines.size() - 10))));
    return result;
}

QJsonObject AgentTools::restart()
{
    if (m_launchArgs.isEmpty())
        return error(QStringLiteral("nothing was launched in this session"));
    if (m_session->isConnected())
        m_session->detach({ { QStringLiteral("terminate"), true } });
    m_session->reset();
    return m_session->launch(m_launchArgs);
}

QJsonObject AgentTools::output(const QJsonObject &args) const
{
    const int lines = args.value(QLatin1String("lines")).toInt(40);
    // a warning in a binding or a delegate repeats many times
    QStringList collapsed;
    int repeats = 0;
    const auto flush = [&collapsed, &repeats] {
        if (repeats > 0)
            collapsed.last() += QStringLiteral(" (repeated %1 times)").arg(repeats + 1);
        repeats = 0;
    };
    QString last;
    const auto output = m_session->output();
    for (const auto &line : output) {
        if (line == last) {
            ++repeats;
            continue;
        }
        flush();
        collapsed.push_back(line);
        last = line;
    }
    flush();
    return {
        { QStringLiteral("status"), m_session->status() },
        { QStringLiteral("more"), collapsed.size() > lines },
        { QStringLiteral("lines"), QJsonArray::fromStringList(collapsed.mid(std::max<qsizetype>(0, collapsed.size() - lines))) },
    };
}

#include "agenttools.moc"
