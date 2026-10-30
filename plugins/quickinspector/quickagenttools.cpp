/*
  quickagenttools.cpp

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "quickagenttools.h"

#include <core/probe.h>
#include <core/tools/agentquery/agentquery.h>

#include <QJsonArray>
#include <QQuickItem>
#include <QQuickWindow>

#include <algorithm>
#include <cmath>

using namespace GammaRay;

namespace {
QString number(qreal value)
{
    return QString::number(value, 'g', 6);
}

// the Layout.* attached properties that differ from their defaults
QString layoutText(QQuickItem *item)
{
    QObject *attached = nullptr;
    for (auto child : item->children()) {
        if (QString::fromLatin1(child->metaObject()->className()).endsWith(QLatin1String("LayoutAttached")))
            attached = child;
    }
    const auto real = [attached](const char *name, qreal defaultValue) {
        const auto value = attached ? attached->property(name) : QVariant();
        return value.isValid() ? value.toReal() : defaultValue;
    };
    const auto infinity = std::numeric_limits<qreal>::infinity();

    QStringList parts;
    const auto add = [&](const char *name, const char *shortName, qreal defaultValue) {
        const auto value = real(name, defaultValue);
        if (value != defaultValue && !std::isinf(value) && value < 1e6)
            parts.push_back(QStringLiteral("%1=%2").arg(QLatin1String(shortName), number(value)));
    };
    add("minimumWidth", "min_w", 0);
    add("preferredWidth", "pref_w", -1);
    add("maximumWidth", "max_w", infinity);
    add("minimumHeight", "min_h", 0);
    add("preferredHeight", "pref_h", -1);
    add("maximumHeight", "max_h", infinity);
    const bool fillWidth = attached && attached->property("fillWidth").toBool();
    const bool fillHeight = attached && attached->property("fillHeight").toBool();
    if (fillWidth)
        parts.push_back(QStringLiteral("fill_w"));
    if (fillHeight)
        parts.push_back(QStringLiteral("fill_h"));

    // A layout gives a child that doesn't fill exactly its preferred size along the layout's
    // direction, its minimum doesn't matter then. Easy to miss, so say it.
    auto layout = item->parentItem();
    if (layout && layout->inherits("QQuickLayout") && !layout->inherits("QQuickStackLayout")) {
        const auto fixedSize = [&](const char *preferred, qreal implicit, const char *minimum, const char *maximum) {
            const auto preferredValue = real(preferred, -1);
            const auto size = preferredValue >= 0 ? preferredValue : implicit;
            return number(std::clamp(size, real(minimum, 0), std::max(real(minimum, 0), real(maximum, infinity))));
        };
        if (!fillWidth && !layout->inherits("QQuickColumnLayout"))
            parts.push_back(QStringLiteral("fixed_w=%1").arg(fixedSize("preferredWidth", item->implicitWidth(), "minimumWidth", "maximumWidth")));
        if (!fillHeight && !layout->inherits("QQuickRowLayout"))
            parts.push_back(QStringLiteral("fixed_h=%1").arg(fixedSize("preferredHeight", item->implicitHeight(), "minimumHeight", "maximumHeight")));
    }
    return parts.isEmpty() ? QString() : QStringLiteral(" Layout{%1}").arg(parts.join(QLatin1Char(' ')));
}

struct TreeState
{
    int maxDepth;
    int limit;
    bool showHidden;
    int shown = 0;
    int total = 0;
    int outside = 0;
    QString text;
};

void appendItem(QQuickItem *item, int depth, const QRectF &clipRect, bool parentOutside, TreeState *state)
{
    ++state->total;
    const auto window = item->window();
    const QRectF windowRect = window ? QRectF(0, 0, window->width(), window->height()) : QRectF();
    const auto scene = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));

    QStringList flags;
    if (!item->isVisible())
        flags.push_back(QStringLiteral("hidden"));
    else if (item->opacity() == 0)
        flags.push_back(QStringLiteral("transparent"));
    if (item->width() <= 0 || item->height() <= 0)
        flags.push_back(QStringLiteral("zero size"));
    if (item->clip())
        flags.push_back(QStringLiteral("clips"));
    bool outside = parentOutside;
    if (item->isVisible() && item->width() > 0 && item->height() > 0 && window) {
        // only the topmost item of a subtree outside the window is reported, its children follow it
        if (!windowRect.intersects(scene)) {
            outside = true;
            if (!parentOutside) {
                flags.push_back(QStringLiteral("OUTSIDE WINDOW"));
                ++state->outside;
            }
        } else if (!windowRect.contains(scene)) {
            outside = true;
            if (!parentOutside) {
                flags.push_back(QStringLiteral("PARTLY OUTSIDE WINDOW"));
                ++state->outside;
            }
        } else if (clipRect.isValid() && !clipRect.contains(scene)) {
            flags.push_back(clipRect.intersects(scene) ? QStringLiteral("partly clipped by a parent") : QStringLiteral("clipped away by a parent"));
        }
    }

    const auto children = item->childItems();
    if (state->shown < state->limit) {
        ++state->shown;
        QString line = QString(depth * 2, QLatin1Char(' ')) + AgentQuery::describe(item);
        line += QStringLiteral(" x=%1 y=%2 w=%3 h=%4").arg(number(item->x()), number(item->y()), number(item->width()), number(item->height()));
        if (scene.topLeft() != QPointF(item->x(), item->y()))
            line += QStringLiteral(" scene=%1,%2").arg(number(scene.x()), number(scene.y()));
        if (item->implicitWidth() != item->width() || item->implicitHeight() != item->height())
            line += QStringLiteral(" implicit=%1x%2").arg(number(item->implicitWidth()), number(item->implicitHeight()));
        line += layoutText(item);
        if (!flags.isEmpty())
            line += QStringLiteral(" [%1]").arg(flags.join(QLatin1String(", ")));
        if (!children.isEmpty() && (depth + 1 >= state->maxDepth || (!item->isVisible() && !state->showHidden)))
            line += QStringLiteral(" [%1 children]").arg(children.size());
        state->text += line + QLatin1Char('\n');
    }
    if (depth + 1 >= state->maxDepth || (!item->isVisible() && !state->showHidden))
        return;
    const auto childClip = item->clip() ? (clipRect.isValid() ? clipRect.intersected(scene) : scene) : clipRect;
    for (auto child : children) {
        if (Probe::instance()->isValidObject(child))
            appendItem(child, depth + 1, childClip, outside, state);
    }
}

QJsonObject itemTree(const QJsonObject &args)
{
    TreeState state;
    state.maxDepth = std::max(1, args.value(QLatin1String("depth")).toInt(8));
    state.limit = args.value(QLatin1String("limit")).toInt(150);
    state.showHidden = args.value(QLatin1String("show_hidden")).toBool();

    QVector<QQuickItem *> roots;
    if (args.contains(QLatin1String("root"))) {
        QString error;
        auto object = AgentQuery::resolve(args.value(QLatin1String("root")), &error);
        if (!object)
            return AgentQuery::error(error);
        if (auto window = qobject_cast<QQuickWindow *>(object))
            roots.push_back(window->contentItem());
        else if (auto item = qobject_cast<QQuickItem *>(object))
            roots.push_back(item);
        else
            return AgentQuery::error(QStringLiteral("%1 is neither a QtQuick item nor a window").arg(AgentQuery::describe(object)));
    } else {
        const auto &all = Probe::instance()->allQObjects();
        for (auto object : all) {
            auto window = qobject_cast<QQuickWindow *>(object);
            if (window && Probe::instance()->isValidObject(window))
                roots.push_back(window->contentItem());
        }
    }

    for (auto root : std::as_const(roots)) {
        if (auto window = root->window(); window && root == window->contentItem())
            state.text += QStringLiteral("window %1 %2x%3\n").arg(AgentQuery::describe(window)).arg(window->width()).arg(window->height());
        QRectF clipRect;
        for (auto parent = root->parentItem(); parent; parent = parent->parentItem()) {
            if (parent->clip()) {
                const auto rect = parent->mapRectToScene(QRectF(0, 0, parent->width(), parent->height()));
                clipRect = clipRect.isValid() ? clipRect.intersected(rect) : rect;
            }
        }
        appendItem(root, 0, clipRect, false, &state);
    }
    QJsonObject result {
        { QStringLiteral("items"), state.total },
        { QStringLiteral("more"), state.total > state.shown },
        { QStringLiteral("outside_window"), state.outside },
        { QStringLiteral("tree"), state.text },
    };
    if (state.text.contains(QLatin1String("fixed_")))
        result.insert(QStringLiteral("legend"), QStringLiteral("Layout{fixed_w=N}: without fill_w the parent layout makes the item exactly its preferred width N, min_w doesn't apply; fixed_h likewise"));
    if (state.shown == 0)
        result.insert(QStringLiteral("note"), QStringLiteral("no QtQuick windows"));
    return result;
}
}

void QuickAgentTools::registerTools()
{
    AgentQuery::registerSyncHandler(QStringLiteral("item_tree"), itemTree);
}
