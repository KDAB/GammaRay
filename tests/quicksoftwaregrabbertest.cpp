/*
  quicksoftwaregrabbertest.cpp

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

// Tests the QtQuick remote view with the software renderer (SoftwareScreenGrabber), and what all
// screen grabbers share. Doesn't need a GPU, see quickrhigrabbertest for the QRhi based grabber.

#include "basequicktest.h"

#include <plugins/quickinspector/quickdecorationsdrawer.h>
#include <plugins/quickinspector/quickinspectorinterface.h>
#include <plugins/quickinspector/quickitemgeometry.h>
#include <common/objectbroker.h>
#include <common/remoteviewframe.h>
#include <common/remoteviewinterface.h>
#include <core/probe.h>

#include <QElapsedTimer>
#include <QQuickItem>
#include <QQuickWidget>
#include <QSGRendererInterface>

#include <algorithm>
#include <functional>

using namespace GammaRay;

class QuickSoftwareGrabberTest : public BaseQuickTest
{
    Q_OBJECT

private:
    RemoteViewInterface *m_remoteView = nullptr;
    QuickInspectorInterface *m_inspector = nullptr;

    /// Acknowledges received frames, as the client would, until one for which @p accept returns
    /// true arrives. Returns an invalid frame on timeout.
    RemoteViewFrame waitForFrame(QQuickWindow *window, const std::function<bool(const RemoteViewFrame &)> &accept)
    {
        QSignalSpy frameSpy(m_remoteView, &RemoteViewInterface::frameUpdated);
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < 5000) {
            m_remoteView->clientViewUpdated();
            window->update();
            QTest::qWait(20);
            for (const auto &args : std::as_const(frameSpy)) {
                const auto frame = args.at(0).value<RemoteViewFrame>();
                if (frame.isValid() && accept(frame))
                    return frame;
            }
            frameSpy.clear();
        }
        return {};
    }

    /// Waits for a frame in which the selected item has the geometry @p rect, null when none is selected.
    bool waitForItemRect(const QRectF &rect)
    {
        return waitForFrame(view(), [&rect](const RemoteViewFrame &frame) {
                   return frame.data.value<QuickItemGeometry>().itemRect == rect;
               })
            .isValid();
    }

    bool showView(const QString &source)
    {
        view()->setResizeMode(QQuickView::SizeRootObjectToView);
        view()->resize(200, 150);
        if (!showSource(source))
            return false;
        Probe::instance()->selectObject(view());
        m_remoteView->setViewActive(true);
        return true;
    }

private slots:
    void initTestCase()
    {
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
    }

    void init() override
    {
        BaseQuickTest::init();

        m_remoteView = ObjectBroker::object<RemoteViewInterface *>(QStringLiteral("com.kdab.GammaRay.QuickRemoteView"));
        QVERIFY(m_remoteView);
        m_inspector = ObjectBroker::object<QuickInspectorInterface *>();
        QVERIFY(m_inspector);
        m_inspector->setServerSideDecorationsEnabled(false);
    }

    void cleanup() override
    {
        if (m_remoteView)
            m_remoteView->setViewActive(false);
        BaseQuickTest::cleanup();
    }

    void testGrab()
    {
        QVERIFY(showView(QStringLiteral("qrc:/manual/rotationinvariant.qml")));

        const auto frame = waitForFrame(view(), [](const RemoteViewFrame &) { return true; });
        QVERIFY(frame.isValid());
        QCOMPARE(frame.graphicsApi(), static_cast<int>(QSGRendererInterface::Software));
        QVERIFY(frame.transform().isIdentity());

        const QImage image = frame.image();
        QCOMPARE(image.size(), view()->size() * view()->devicePixelRatio());
        const int r = image.width() - 3;
        const int b = image.height() - 3;
        QCOMPARE(image.pixelColor(2, 2), QColor(255, 0, 0));
        QCOMPARE(image.pixelColor(r, 2), QColor(0, 255, 0));
        QCOMPARE(image.pixelColor(2, b), QColor(0, 0, 255));
        QCOMPARE(image.pixelColor(r, b), QColor(255, 255, 0));
    }

    void testDecorations_data()
    {
        QTest::addColumn<bool>("componentsTraces");
        QTest::addColumn<QString>("source");
        QTest::newRow("selected item") << false << "qrc:/manual/rotationinvariant.qml";
        QTest::newRow("component traces") << true << "qrc:/manual/controlstraces.qml";
    }

    // The decorations are drawn into the inspected window, not into the frame. Needs a QQuickWidget: since
    // Qt 6.9 they are missing in a QQuickWindow, QSGSoftwareRenderer::currentPaintDevice() is null there.
    void testDecorations()
    {
        QFETCH(bool, componentsTraces);
        QFETCH(QString, source);

        QQuickWidget widget;
        widget.setResizeMode(QQuickWidget::SizeRootObjectToView);
        widget.setSource(QUrl(source));
        widget.resize(200, 150);
        widget.show();
        QVERIFY(QTest::qWaitForWindowExposed(&widget));
        QVERIFY(widget.rootObject());

        Probe::instance()->selectObject(widget.quickWindow());
        m_remoteView->setViewActive(true);
        Probe::instance()->selectObject(widget.rootObject()->childItems().first());
        QuickDecorationsSettings settings;
        settings.componentsTraces = componentsTraces;
        m_inspector->setOverlaySettings(settings);

        const QImage plain = widget.grabFramebuffer();
        QVERIFY(!plain.isNull());

        m_inspector->setServerSideDecorationsEnabled(true);
        const QImage decorated = widget.grabFramebuffer();
        QCOMPARE(decorated.size(), plain.size());
        const QPoint inside = QPoint(30, 40) * plain.devicePixelRatio();
        const QPoint outside = QPoint(150, 120) * plain.devicePixelRatio();
        QVERIFY(decorated.pixelColor(inside) != plain.pixelColor(inside));
        QCOMPARE(decorated.pixelColor(outside), plain.pixelColor(outside));

        m_inspector->setServerSideDecorationsEnabled(false);
        QCOMPARE(widget.grabFramebuffer(), plain);
    }

    void testComponentTraces()
    {
        QVERIFY(showView(QStringLiteral("qrc:/manual/controlstraces.qml")));
        QSignalSpy settingsSpy(m_inspector, &QuickInspectorInterface::overlaySettings);
        QuickDecorationsSettings settings;
        settings.componentsTraces = true;
        m_inspector->setOverlaySettings(settings);
        QCOMPARE(settingsSpy.size(), 1);
        QVERIFY(settingsSpy.at(0).at(0).value<QuickDecorationsSettings>().componentsTraces);

        const auto frame = waitForFrame(view(), [](const RemoteViewFrame &f) {
            return !f.data.value<QVector<QuickItemGeometry>>().isEmpty();
        });
        QVERIFY(frame.isValid());

        // Neither items that aren't controls nor hidden controls
        const auto traces = frame.data.value<QVector<QuickItemGeometry>>();
        QStringList names;
        for (const auto &trace : traces)
            names << trace.traceName;
        QCOMPARE(names, QStringList({ "pane", "button" }));

        const auto &pane = traces.at(0);
        QCOMPARE(pane.itemRect, QRectF(10, 20, 100, 80));
        QCOMPARE(pane.backgroundRect, QRectF(10, 20, 100, 80));
        QCOMPARE(pane.contentItemRect, QRectF(17, 25, 88, 70));
        QCOMPARE(pane.padding, 5.0);
        QCOMPARE(pane.leftPadding, 7.0);
        QCOMPARE(pane.rightPadding, 5.0);
        QCOMPARE(traces.at(1).itemRect, QRectF(17, 25, 40, 30));
    }

    void testMoveSelectedItemToOtherWindow()
    {
        QVERIFY(showView(QStringLiteral("qrc:/manual/rotationinvariant.qml")));
        QQuickWindow otherWindow;
        QQuickItem *item = view()->rootObject()->childItems().at(0);
        Probe::instance()->selectObject(item);
        QVERIFY(waitForItemRect(QRectF(0, 0, 100, 75)));

        item->setParentItem(otherWindow.contentItem());
        QVERIFY(waitForItemRect(QRectF()));
    }

    // The client shows that the view is unavailable when it gets a frame without an image.
    void testHideWindow()
    {
        QVERIFY(showView(QStringLiteral("qrc:/manual/rotationinvariant.qml")));
        QVERIFY(waitForFrame(view(), [](const RemoteViewFrame &) { return true; }).isValid());

        QSignalSpy frameSpy(m_remoteView, &RemoteViewInterface::frameUpdated);
        view()->hide();
        QTRY_VERIFY(std::any_of(frameSpy.cbegin(), frameSpy.cend(), [](const QList<QVariant> &args) {
            return args.at(0).value<RemoteViewFrame>().image().isNull();
        }));
    }
};

QTEST_MAIN(QuickSoftwareGrabberTest)

#include "quicksoftwaregrabbertest.moc"
