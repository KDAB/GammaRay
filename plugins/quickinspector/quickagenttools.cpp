/*
  quickagenttools.cpp

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "quickagenttools.h"

#include <core/objectdataprovider.h>
#include <core/probe.h>
#include <core/tools/agentquery/agentquery.h>

#include <common/sourcelocation.h>

#include <QJsonArray>
#include <QLibraryInfo>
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
QObject *layoutAttached(QQuickItem *item)
{
    for (auto child : item->children()) {
        if (QString::fromLatin1(child->metaObject()->className()).endsWith(QLatin1String("LayoutAttached")))
            return child;
    }
    return nullptr;
}

qreal attachedValue(QObject *attached, const char *name, qreal defaultValue)
{
    const auto value = attached ? attached->property(name) : QVariant();
    return value.isValid() ? value.toReal() : defaultValue;
}

bool isLinearLayout(QQuickItem *item, bool horizontal)
{
    return item && item->inherits(horizontal ? "QQuickRowLayout" : "QQuickColumnLayout");
}

// how much of a layout's minimum a child takes: its minimum if it fills, otherwise its preferred
// size, which a layout doesn't shrink
qreal minimumInLayout(QQuickItem *item, bool horizontal, bool *fills = nullptr)
{
    const auto attached = layoutAttached(item);
    const auto infinity = std::numeric_limits<qreal>::infinity();
    const bool fill = attached && attached->property(horizontal ? "fillWidth" : "fillHeight").toBool();
    if (fills)
        *fills = fill;
    const auto minimum = attachedValue(attached, horizontal ? "minimumWidth" : "minimumHeight", 0);
    if (fill)
        return minimum;
    const auto preferred = attachedValue(attached, horizontal ? "preferredWidth" : "preferredHeight", -1);
    const auto maximum = attachedValue(attached, horizontal ? "maximumWidth" : "maximumHeight", infinity);
    const auto size = preferred >= 0 ? preferred : (horizontal ? item->implicitWidth() : item->implicitHeight());
    return std::clamp(size, minimum, std::max(minimum, maximum));
}

QString layoutText(QQuickItem *item)
{
    const auto attached = layoutAttached(item);
    const auto infinity = std::numeric_limits<qreal>::infinity();

    QStringList parts;
    const auto add = [&](const char *name, const char *shortName, qreal defaultValue) {
        const auto value = attachedValue(attached, name, defaultValue);
        if (value != defaultValue && !std::isinf(value) && value < 1e6)
            parts.push_back(QStringLiteral("%1=%2").arg(QLatin1String(shortName), number(value)));
    };
    add("minimumWidth", "min_w", 0);
    add("preferredWidth", "pref_w", -1);
    add("maximumWidth", "max_w", infinity);
    add("minimumHeight", "min_h", 0);
    add("preferredHeight", "pref_h", -1);
    add("maximumHeight", "max_h", infinity);
    if (attached && attached->property("fillWidth").toBool())
        parts.push_back(QStringLiteral("fill_w"));
    if (attached && attached->property("fillHeight").toBool())
        parts.push_back(QStringLiteral("fill_h"));

    // A layout gives a child that doesn't fill exactly its preferred size along the layout's
    // direction, its minimum doesn't matter then. Easy to miss, so say it.
    auto layout = item->parentItem();
    if (layout && layout->inherits("QQuickLayout") && !layout->inherits("QQuickStackLayout")) {
        bool fills = false;
        if (!layout->inherits("QQuickColumnLayout")) {
            const auto size = minimumInLayout(item, true, &fills);
            if (!fills)
                parts.push_back(QStringLiteral("fixed_w=%1").arg(number(size)));
        }
        if (!layout->inherits("QQuickRowLayout")) {
            const auto size = minimumInLayout(item, false, &fills);
            if (!fills)
                parts.push_back(QStringLiteral("fixed_h=%1").arg(number(size)));
        }
    }

    // what a row or column needs at least, and from which children
    for (const bool horizontal : { true, false }) {
        if (!isLinearLayout(item, horizontal))
            continue;
        QStringList sizes;
        int count = 0;
        for (auto child : item->childItems()) {
            if (!child->isVisible())
                continue; // layouts skip invisible items
            sizes.push_back(number(minimumInLayout(child, horizontal)));
            ++count;
        }
        if (count > 0) {
            QString sum = sizes.join(QLatin1Char('+'));
            const auto spacing = item->property("spacing").toReal();
            if (count > 1 && spacing > 0)
                sum += QStringLiteral("+%1x%2 spacing").arg(count - 1).arg(number(spacing));
            parts.push_back((horizontal ? QStringLiteral("children_min_w=") : QStringLiteral("children_min_h=")) + sum);
        }
    }
    return parts.isEmpty() ? QString() : QStringLiteral(" Layout{%1}").arg(parts.join(QLatin1Char(' ')));
}

// Items Qt creates for its controls: backgrounds, labels and indicators from the styles, the
// content items of panes and windows. They are in every QtQuick Controls UI, push the
// application's items further down and rarely matter.
bool isQtInternal(QQuickItem *item)
{
    static const QStringList internalTypes = { QStringLiteral("QQuickContentItem"), QStringLiteral("QQuickRootItem"),
                                               QStringLiteral("QQuickOverlay") };
    if (internalTypes.contains(QString::fromLatin1(item->metaObject()->className())))
        return true;
    const auto type = AgentQuery::typeOf(item);
    if (type.startsWith(QLatin1String("QtQuick.Controls.impl.")) || type.startsWith(QLatin1String("QtQuick.Templates.")))
        return true;

    const auto location = ObjectDataProvider::creationLocation(item);
    if (!location.isValid())
        return false;
    const auto url = location.url();
    if (url.scheme() == QLatin1String("qrc") && url.path().startsWith(QLatin1String("/qt-project.org/")))
        return true;
    const auto path = url.isLocalFile() ? url.toLocalFile() : url.path();
    static const auto qmlImports = QLibraryInfo::path(QLibraryInfo::QmlImportsPath);
    if (!qmlImports.isEmpty() && path.startsWith(qmlImports))
        return true;
    // created in Qt's own C++ code, the location comes from the debug information
    return path.contains(QLatin1String("/qtdeclarative/src/")) || path.contains(QLatin1String("/qtbase/src/"));
}

bool hasApplicationItems(QQuickItem *item)
{
    const auto children = item->childItems();
    for (auto child : children) {
        if (!isQtInternal(child) || hasApplicationItems(child))
            return true;
    }
    return false;
}

struct TreeState
{
    int maxDepth;
    int limit;
    bool showHidden;
    bool showInternal;
    bool explicitRoot = false;
    int shown = 0;
    int total = 0;
    int outside = 0;
    int hiddenInternal = 0;
    int cutByDepth = 0;
    QString text;
};

int countItems(QQuickItem *item)
{
    int count = 1;
    for (auto child : item->childItems())
        count += countItems(child);
    return count;
}

void appendItem(QQuickItem *item, int depth, const QRectF &clipRect, bool parentOutside, TreeState *state)
{
    ++state->total;
    const auto window = item->window();
    const QRectF windowRect = window ? QRectF(0, 0, window->width(), window->height()) : QRectF();
    const auto scene = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));

    // Qt's own items: wrappers are skipped without using a level, the rest is only counted
    if (!state->showInternal && (depth > 0 || !state->explicitRoot) && isQtInternal(item)) {
        --state->total;
        if (!hasApplicationItems(item)) {
            state->hiddenInternal += countItems(item);
            return;
        }
        ++state->hiddenInternal;
        const auto childClip = item->clip() ? (clipRect.isValid() ? clipRect.intersected(scene) : scene) : clipRect;
        for (auto child : item->childItems()) {
            if (Probe::instance()->isValidObject(child))
                appendItem(child, depth, childClip, parentOutside, state);
        }
        return;
    }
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
        // only what would be shown counts, not Qt's own items
        int notShown = 0;
        for (auto child : children) {
            if (state->showInternal || !isQtInternal(child) || hasApplicationItems(child))
                ++notShown;
        }
        if (notShown > 0 && !item->isVisible() && !state->showHidden) {
            line += QStringLiteral(" [%1 children of a hidden item not shown]").arg(notShown);
        } else if (notShown > 0 && depth + 1 >= state->maxDepth) {
            line += QStringLiteral(" [%1 children below depth %2 not shown]").arg(notShown).arg(state->maxDepth);
            ++state->cutByDepth;
        }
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
    state.showInternal = args.value(QLatin1String("internals")).toBool();

    QVector<QQuickItem *> roots;
    if (args.contains(QLatin1String("root"))) {
        QString error;
        auto object = AgentQuery::resolve(args.value(QLatin1String("root")), &error);
        if (!object)
            return AgentQuery::error(error);
        state.explicitRoot = true;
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
        { QStringLiteral("more"), state.total > state.shown || state.cutByDepth > 0 },
        { QStringLiteral("outside_window"), state.outside },
        { QStringLiteral("tree"), state.text },
    };
    if (state.cutByDepth > 0)
        result.insert(QStringLiteral("cut_by_depth"), QStringLiteral("%1 items have children below depth %2, raise depth or use one of them as root").arg(state.cutByDepth).arg(state.maxDepth));
    if (state.hiddenInternal > 0)
        result.insert(QStringLiteral("qt_internal_items_hidden"), QStringLiteral("%1 items Qt creates for its controls (backgrounds, labels, content items) are hidden, internals=true shows them").arg(state.hiddenInternal));
    if (state.text.contains(QLatin1String("fixed_")))
        result.insert(QStringLiteral("legend"), QStringLiteral("Layout{fixed_w=N}: without fill_w the parent layout makes the item exactly its preferred width N, min_w doesn't apply; fixed_h likewise. children_min_w: what a row needs at least, per child"));
    if (state.shown == 0)
        result.insert(QStringLiteral("note"), QStringLiteral("no QtQuick windows"));
    return result;
}
}

void QuickAgentTools::registerTools()
{
    AgentQuery::registerSyncHandler(QStringLiteral("item_tree"), itemTree);
    AgentQuery::registerInternalObjectCheck([](QObject *object) {
        auto item = qobject_cast<QQuickItem *>(object);
        return item && isQtInternal(item);
    });
}
