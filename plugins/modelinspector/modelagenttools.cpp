/*
  modelagenttools.cpp

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "modelagenttools.h"

#include <core/probe.h>
#include <core/tools/agentquery/agentquery.h>

#include <QAbstractItemModel>
#include <QAbstractItemModelTester>
#include <QJsonArray>
#include <QPointer>

using namespace GammaRay;

namespace {
// a model checked by QAbstractItemModelTester, and what the tester reported about it
struct Watch
{
    QPointer<QAbstractItemModel> model;
    QAbstractItemModelTester *tester = nullptr;
    QStringList findings;
    int dropped = 0;
};

QHash<QAbstractItemModel *, Watch *> s_watches;
// the tester's messages don't name the model, the one that emitted a signal last is the culprit
Watch *s_current = nullptr;
QtMessageHandler s_previousHandler = nullptr;

void recordMessage(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    if (s_current && context.category && qstrcmp(context.category, "qt.modeltest") == 0) {
        auto line = message;
        if (context.file)
            line += QStringLiteral(" (qabstractitemmodeltester.cpp:%1)").arg(context.line);
        if (s_current->findings.size() < 50 && !s_current->findings.contains(line))
            s_current->findings.push_back(line);
        else
            ++s_current->dropped;
    }
    if (s_previousHandler)
        s_previousHandler(type, context, message);
}

Watch *watch(QAbstractItemModel *model)
{
    if (auto existing = s_watches.value(model))
        return existing;
    if (!s_previousHandler)
        s_previousHandler = qInstallMessageHandler(recordMessage);

    auto entry = new Watch;
    entry->model = model;
    s_watches.insert(model, entry);
    const auto setCurrent = [entry] { s_current = entry; };
    // connected before the tester, so that these run first
    QObject::connect(model, &QAbstractItemModel::rowsAboutToBeInserted, model, setCurrent);
    QObject::connect(model, &QAbstractItemModel::rowsInserted, model, setCurrent);
    QObject::connect(model, &QAbstractItemModel::rowsAboutToBeRemoved, model, setCurrent);
    QObject::connect(model, &QAbstractItemModel::rowsRemoved, model, setCurrent);
    QObject::connect(model, &QAbstractItemModel::rowsAboutToBeMoved, model, setCurrent);
    QObject::connect(model, &QAbstractItemModel::rowsMoved, model, setCurrent);
    QObject::connect(model, &QAbstractItemModel::columnsAboutToBeInserted, model, setCurrent);
    QObject::connect(model, &QAbstractItemModel::columnsInserted, model, setCurrent);
    QObject::connect(model, &QAbstractItemModel::columnsAboutToBeRemoved, model, setCurrent);
    QObject::connect(model, &QAbstractItemModel::columnsRemoved, model, setCurrent);
    QObject::connect(model, &QAbstractItemModel::dataChanged, model, setCurrent);
    QObject::connect(model, &QAbstractItemModel::headerDataChanged, model, setCurrent);
    QObject::connect(model, &QAbstractItemModel::layoutAboutToBeChanged, model, setCurrent);
    QObject::connect(model, &QAbstractItemModel::layoutChanged, model, setCurrent);
    QObject::connect(model, &QAbstractItemModel::modelAboutToBeReset, model, setCurrent);
    QObject::connect(model, &QAbstractItemModel::modelReset, model, setCurrent);
    QObject::connect(model, &QObject::destroyed, [model] {
        auto entry = s_watches.take(model);
        if (s_current == entry)
            s_current = nullptr;
        delete entry;
    });

    s_current = entry;
    entry->tester = new QAbstractItemModelTester(model, QAbstractItemModelTester::FailureReportingMode::Warning, model);
    return entry;
}

QJsonObject checkModel(const QJsonObject &args)
{
    QString error;
    auto model = qobject_cast<QAbstractItemModel *>(AgentQuery::resolve(args.value(QLatin1String("model")), &error));
    if (!model)
        return AgentQuery::error(error.isEmpty() ? QStringLiteral("that object isn't an item model") : error);

    const bool watchedBefore = s_watches.contains(model);
    auto entry = watch(model);
    QJsonObject result {
        { QStringLiteral("model"), AgentQuery::describe(model) },
        { QStringLiteral("ok"), entry->findings.isEmpty() },
        { QStringLiteral("findings"), QJsonArray::fromStringList(entry->findings) },
    };
    if (entry->dropped > 0)
        result.insert(QStringLiteral("dropped"), entry->dropped);
    result.insert(QStringLiteral("note"),
                  watchedBefore ? QStringLiteral("findings since the model is checked; it stays checked")
                                : QStringLiteral("checked the current content; from now on its change signals are checked too, call again after the next change"));
    return result;
}
}

void ModelAgentTools::registerTools(Probe *probe)
{
    AgentQuery::registerSyncHandler(QStringLiteral("check_model"), checkModel);

    // GAMMARAY_CHECK_MODELS checks every model from its creation, for bugs in the signals that
    // happen before anyone could ask
    if (!qEnvironmentVariableIsSet("GAMMARAY_CHECK_MODELS"))
        return;
    const auto &all = probe->allQObjects();
    for (auto object : all) {
        if (auto model = qobject_cast<QAbstractItemModel *>(object); model && probe->isValidObject(model))
            watch(model);
    }
    QObject::connect(probe, &Probe::objectCreated, probe, [](QObject *object) {
        if (auto model = qobject_cast<QAbstractItemModel *>(object))
            watch(model);
    });
}

QStringList ModelAgentTools::findings(QAbstractItemModel *model)
{
    auto entry = s_watches.value(model);
    return entry ? entry->findings : QStringList();
}
