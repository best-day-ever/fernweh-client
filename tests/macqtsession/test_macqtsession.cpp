#include "sessionwindow.h"
#include "metalsessionshell.h"
#include "remotekeymap.h"
#include "sessionshortcut.h"
#include <QDir>
#include <QQuickRenderControl>
#include <QQuickRenderTarget>
#include <QTabletEvent>
#include <QtTest>

namespace {
class Control final : public QQuickRenderControl
{
public:
    explicit Control(QWindow* host) : m_Host(host) {}
    QWindow* renderWindow(QPoint* offset) override
    {
        if (offset) *offset = {};
        return m_Host;
    }
private:
    QWindow* m_Host;
};
void pointer(QQuickWindow& window, QEvent::Type type, QPointF point, Qt::MouseButton button)
{
    QMouseEvent event(type, point, point, point, button,
        type == QEvent::MouseButtonRelease ? Qt::NoButton : button, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &event);
}
}

class MacQtSessionTest final : public QObject
{
    Q_OBJECT
private slots:
    void toolbarMetersFollowVideoAndControlsStayImmediate()
    {
        QWindow host;
        Control control(&host);
        QtSessionWindow scene(&host, &control);
        scene.setLiveSession(true);
        QSignalSpy changes(&scene, &QtSessionWindow::telemetryChanged);
        scene.setTelemetry({{"fps", 12}});
        scene.flushVideoReadouts();
        QCOMPARE(changes.count(), 0);
        scene.toggleToolbar();
        QCOMPARE(changes.count(), 1);
        scene.setTelemetry({{"fps", 25}});
        scene.setTelemetry({{"fps", 30}, {"loss", 1.0}});
        QCOMPARE(changes.count(), 1);
        scene.flushVideoReadouts();
        QCOMPARE(changes.count(), 2);
        QCOMPARE(scene.telemetry().value("fps").toInt(), 30);
        scene.setTelemetry({{"fps", 24}});
        QTRY_COMPARE_WITH_TIMEOUT(changes.count(), 3, 500);
        scene.setWaiting(true);
        scene.setTelemetry({{"fps", 20}});
        scene.flushVideoReadouts();
        QCOMPARE(changes.count(), 3);
        scene.setWaiting(false);
        QCOMPARE(changes.count(), 4);
        scene.toggleToolbar();
        scene.setTelemetry({{"fps", 50}, {"collaborationText", "Guest"}});
        QCOMPARE(changes.count(), 5);
    }

    void physicalMacKeysAndShortcuts()
    {
        QCOMPARE(qtRemoteKey(0).vk, 0x41); // A has a valid zero Cocoa code.
        QCOMPARE(qtRemoteKey(56).vk, 0xa0);
        QCOMPARE(qtRemoteKey(60).vk, 0xa1);
        QCOMPARE(qtRemoteKey(55).vk, 0x5b);
        QCOMPARE(qtRemoteKey(59).vk, 0xa2);
        QCOMPARE(qtRemoteKey(76).vk, 0x0d);
        QCOMPARE(qtRemoteKey(52).vk, 0x0d); // Portable keyboard's Enter alias.
        QCOMPARE(qtRemoteKey(102).vk, 0x1d); // JIS Eisu and Kana.
        QCOMPARE(qtRemoteKey(104).vk, 0x1c);
        // Retain the existing Mac keyboard protocol, including extended PC
        // keys on external keyboards and the application/context-menu key.
        QCOMPARE(qtRemoteKey(105).vk, 0x2c);
        QCOMPARE(qtRemoteKey(107).vk, 0x91);
        QCOMPARE(qtRemoteKey(113).vk, 0x13);
        QCOMPARE(qtRemoteKey(110).vk, 0x5d);
        QCOMPARE(qtRemoteKey(1000).vk, 0);
        const auto mods = qtPhysicalModifiers(Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(mods, Qt::MetaModifier | Qt::ShiftModifier);
        QCOMPARE(qtSessionShortcut(12, Qt::Key_unknown,
            Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier), int(Qt::Key_Q));
        // Ordinary Command-Q belongs to the remote app, not local disconnect.
        QCOMPARE(qtSessionShortcut(12, Qt::Key_Q, Qt::MetaModifier), 0);
        QCOMPARE(qtSessionShortcut(17, Qt::Key_unknown,
            Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier), int(Qt::Key_T));
        QCOMPARE(qtSessionShortcut(46, Qt::Key_M,
            Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier), int(Qt::Key_M));
    }
    void immersivePointerRoutesButtonsAndRejectsPreReleaseMotion()
    {
        QWindow host; host.resize(1280, 900);
        Control control(&host); QtSessionWindow scene(&host, &control);
        scene.resize(host.size()); scene.setRemoteInputEnabled(true);
        scene.setPresentation({QSize(1280,900), QRectF(0,0,1280,900),
            QRectF(0,0,1280,900), QSize(1280,900), host.size()});
        scene.setImmersiveMouse(true, true); scene.setPointerCaptured(true);
        QSignalSpy buttons(&scene, &QtSessionWindow::remoteButton);
        pointer(scene, QEvent::MouseButtonPress, {5,5}, Qt::LeftButton);
        pointer(scene, QEvent::MouseButtonRelease, {5,5}, Qt::LeftButton);
        QCOMPARE(buttons.size(), 2); // Frozen cursor over the toolbar still controls the Host.
        scene.setPointerCaptured(false);
        scene.discardPointerMotionBefore(100);
        QSignalSpy motion(&scene, &QtSessionWindow::remoteMotion);
        QMouseEvent old(QEvent::MouseMove, {400,400}, {400,400}, {}, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        old.setTimestamp(99); QCoreApplication::sendEvent(&scene,&old);
        QCOMPARE(motion.size(),0);
        QMouseEvent current(QEvent::MouseMove, {410,410}, {410,410}, {}, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        current.setTimestamp(101); QCoreApplication::sendEvent(&scene,&current);
        QCOMPARE(motion.size(),1);
    }
    void screensPromptActionsStayLocalAndRespectVisibility()
    {
        QWindow host; host.resize(1440, 900);
        Control control(&host); QtSessionWindow scene(&host, &control);
        scene.resize(host.size()); scene.setPinned(true); scene.setLiveSession(true);
        scene.setRemoteInputEnabled(true);
        scene.setPresentation({QSize(1440,900), QRectF(0,0,1440,900),
            QRectF(0,0,1440,900), QSize(1440,900), host.size()});
        scene.setScreensPrompt(QStringLiteral("Two displays changed"));
        QImage image(host.size(), QImage::Format_ARGB32_Premultiplied);
        scene.setRenderTarget(QQuickRenderTarget::fromPaintDevice(&image));
        control.polishItems(); control.sync(); control.render();
        const auto captures = qEnvironmentVariable("PLANK_QT_SESSION_CAPTURE_DIR");
        if (!captures.isEmpty()) {
            QVERIFY(QDir().mkpath(captures));
            QVERIFY(image.save(captures + QStringLiteral("/macos-qt-screens-prompt.png")));
        }
        QSignalSpy remote(&scene, &QtSessionWindow::remoteButton);
        QSignalSpy apply(&scene, &QtSessionWindow::screensApplyRequested);
        QSignalSpy keep(&scene, &QtSessionWindow::screensKeepRequested);
        QSignalSpy setup(&scene, &QtSessionWindow::screensSetupRequested);
        for (const auto* name : {"screensApplyButton", "screensKeepButton", "screensSetupButton"}) {
            auto* button = scene.rootObject()->findChild<QQuickItem*>(name);
            QVERIFY(button);
            const auto point = button->mapToScene(button->boundingRect().center());
            pointer(scene, QEvent::MouseButtonPress, point, Qt::LeftButton);
            pointer(scene, QEvent::MouseButtonRelease, point, Qt::LeftButton);
        }
        QCOMPARE(apply.size(), 1); QCOMPARE(keep.size(), 1); QCOMPARE(setup.size(), 1);
        QVERIFY(remote.isEmpty());
        scene.setScreensPrompt({});
        auto* prompt = scene.rootObject()->findChild<QQuickItem*>("screensPrompt");
        QVERIFY(prompt); QVERIFY(!prompt->isVisible());
    }
    void screenPromptUsesNormalIdleHideEvenWhileHovered()
    {
        QWindow host; host.resize(1440, 900);
        Control control(&host); QtSessionWindow scene(&host, &control);
        scene.resize(host.size()); scene.setLiveSession(true);
        scene.setScreensPrompt(QStringLiteral("Displays changed"));
        QVERIFY(scene.toolbarVisible());
        auto* toolbar = scene.rootObject()->findChild<QQuickItem*>("sessionToolbar");
        QVERIFY(toolbar);
        const auto point = toolbar->mapToScene(toolbar->boundingRect().center());
        pointer(scene, QEvent::MouseMove, point, Qt::NoButton);
        QTRY_VERIFY_WITH_TIMEOUT(!scene.toolbarVisible(), 6500);
        QCOMPARE(scene.screensPrompt(), QStringLiteral("Displays changed"));
        auto* prompt = scene.rootObject()->findChild<QQuickItem*>("screensPrompt");
        QVERIFY(prompt); QVERIFY(!prompt->isVisible());
    }
    void fullscreenDisplayMenuTracksPresentationSelection()
    {
        QWindow host; host.resize(1440,900);
        Control control(&host); QtSessionWindow scene(&host,&control);
        scene.resize(host.size());
        host.setWindowState(Qt::WindowFullScreen);
        auto* single=scene.rootObject()->findChild<QObject*>("fullscreenThisMonitor");
        auto* all=scene.rootObject()->findChild<QObject*>("fullscreenBothMonitors");
        QVERIFY(single); QVERIFY(all);
        for (const bool span : {true,false,true}) {
            scene.setDisplayMode(true,span);
            QTRY_COMPARE(all->property("checked").toBool(),span);
            QCOMPARE(single->property("checked").toBool(),!span);
        }
    }
    void missingLocalReleaseDoesNotSwallowTheNextRemoteRelease()
    {
        QWindow host;
        Control control(&host);
        QtSessionWindow scene(&host, &control);
        scene.setLiveSession(true);
        scene.setRemoteInputEnabled(false);
        QSignalSpy remote(&scene, &QtSessionWindow::remoteKey);
        QSignalSpy resume(&scene, &QtSessionWindow::inputRecaptureRequested);
        QKeyEvent shortcut(QEvent::KeyPress, Qt::Key_Z,
                Qt::MetaModifier | Qt::AltModifier | Qt::ShiftModifier, 6, 6, 0);
        QCoreApplication::sendEvent(&scene, &shortcut);
        QCOMPARE(resume.count(), 1);
        scene.setRemoteInputEnabled(true);
        scene.cancelInput();
        for (auto type : {QEvent::KeyPress, QEvent::KeyRelease}) {
            QKeyEvent event(type, Qt::Key_Z, Qt::NoModifier, 6, 6, 0);
            QCoreApplication::sendEvent(&scene, &event);
        }
        QCOMPARE(remote.count(), 2);
        QVERIFY(remote.first().at(2).toBool());
        QVERIFY(!remote.last().at(2).toBool());
    }

    void toolbarShortcutWorksWithReleasedInputAndKeepsPinPreference()
    {
        QWindow host; host.resize(1440,900);
        Control control(&host); QtSessionWindow scene(&host,&control);
        scene.resize(host.size()); scene.setLiveSession(true); scene.setWaiting(true);
        QSignalSpy remote(&scene, &QtSessionWindow::remoteKey);
        const auto mods = Qt::MetaModifier | Qt::AltModifier | Qt::ShiftModifier;
        const auto send = [&](QEvent::Type type, bool repeat = false) {
            QKeyEvent event(type, Qt::Key_T, mods, 17, 17, 0, {}, repeat);
            QCoreApplication::sendEvent(&scene, &event);
        };
        send(QEvent::KeyPress);
        QVERIFY(scene.toolbarVisible());
        send(QEvent::KeyPress, true);
        QVERIFY(scene.toolbarVisible());
        scene.setWaiting(false); scene.setRemoteInputEnabled(true);
        send(QEvent::KeyRelease);
        QVERIFY(remote.isEmpty());
        scene.setPinned(true);
        scene.toggleToolbar();
        QVERIFY(!scene.toolbarVisible()); QVERIFY(scene.pinned());
        scene.toggleToolbar();
        QVERIFY(scene.toolbarVisible()); QVERIFY(scene.pinned());
        scene.setPinned(false);
        scene.toggleToolbar(); scene.toggleToolbar();
        QVERIFY(scene.toolbarVisible());
        QTRY_VERIFY_WITH_TIMEOUT(!scene.toolbarVisible(), 6500);
        QVERIFY(!scene.pinned());
    }
    void redirectedSceneKeepsControlsAndRemoteInputSeparate()
    {
        QWindow host;
        host.resize(1440, 900);
        Control control(&host);
        QtSessionWindow scene(&host, &control);
        scene.resize(host.size());
        scene.setLiveSession(true);
        scene.setPinned(true);
        scene.setRemoteInputEnabled(true);
        QCOMPARE(scene.status(), QQmlComponent::Ready);
        QVERIFY(scene.rootObject());
        QCOMPARE(scene.rootObject()->size(), QSizeF(host.size()));
        QCOMPARE(QQuickRenderControl::renderWindowFor(&scene), &host);
        scene.setPresentation({QSize(2880, 1800), QRectF(0, 0, 2880, 1800),
            QRectF(0, 0, 2880, 1800), QSize(2880, 1800), host.size()});
        QImage image(host.size(), QImage::Format_ARGB32_Premultiplied);
        scene.setRenderTarget(QQuickRenderTarget::fromPaintDevice(&image));
        control.polishItems(); control.sync(); control.render();
        const auto captures = qEnvironmentVariable("PLANK_QT_SESSION_CAPTURE_DIR");
        if (!captures.isEmpty()) {
            QVERIFY(QDir().mkpath(captures));
            QVERIFY(image.save(captures + QStringLiteral("/macos-qt-toolbar.png")));
        }

        QSignalSpy buttons(&scene, &QtSessionWindow::remoteButton);
        pointer(scene, QEvent::MouseButtonPress, {720, 450}, Qt::LeftButton);
        pointer(scene, QEvent::MouseButtonRelease, {720, 450}, Qt::LeftButton);
        QCOMPARE(buttons.count(), 2);
        QCOMPARE(buttons.first().at(2).toPointF(), QPointF(1440, 900));

        auto* fullscreen = scene.rootObject()->findChild<QQuickItem*>("fullscreenButton");
        QVERIFY(fullscreen);
        QSignalSpy toggles(&scene, &QtSessionWindow::fullscreenRequested);
        const auto point = fullscreen->mapToScene(fullscreen->boundingRect().center());
        pointer(scene, QEvent::MouseButtonPress, point, Qt::LeftButton);
        pointer(scene, QEvent::MouseButtonRelease, point, Qt::LeftButton);
        QCOMPARE(toggles.count(), 1);
        QCOMPARE(buttons.count(), 2);

        auto* newConnection = scene.rootObject()->findChild<QQuickItem*>("newConnectionButton");
        QVERIFY(newConnection);
        QSignalSpy newWindows(&scene, &QtSessionWindow::newConnectionRequested);
        QSignalSpy disconnects(&scene, &QtSessionWindow::disconnectRequested);
        const auto newPoint = newConnection->mapToScene(newConnection->boundingRect().center());
        pointer(scene, QEvent::MouseButtonPress, newPoint, Qt::LeftButton);
        pointer(scene, QEvent::MouseButtonRelease, newPoint, Qt::LeftButton);
        QCOMPARE(newWindows.count(), 1);
        QCOMPARE(disconnects.count(), 0);
        QCOMPARE(buttons.count(), 2); // New connection is a local control.

        scene.setTelemetry({{QStringLiteral("fileTransferEnabled"), true}});
        auto* sendFiles = scene.rootObject()->findChild<QQuickItem*>("sendFilesButton");
        QVERIFY(sendFiles);
        QSignalSpy fileChoices(&scene, &QtSessionWindow::filesRequested);
        const auto filePoint = sendFiles->mapToScene(sendFiles->boundingRect().center());
        pointer(scene, QEvent::MouseButtonPress, filePoint, Qt::LeftButton);
        pointer(scene, QEvent::MouseButtonRelease, filePoint, Qt::LeftButton);
        QCOMPARE(fileChoices.size(), 1);
        QCOMPARE(buttons.count(), 2);

        const QPointingDevice pen(QStringLiteral("test pen"), 1, QInputDevice::DeviceType::Stylus,
            QPointingDevice::PointerType::Pen, QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 3);
        const auto tablet = [&](QEvent::Type type, QPointF position, bool down) {
            QTabletEvent event(type, &pen, position, position, down ? .7 : 0, 10, 20, 0, 0, 0,
                Qt::NoModifier, Qt::LeftButton, down ? Qt::LeftButton : Qt::NoButton);
            QCoreApplication::sendEvent(&scene, &event);
        };
        QSignalSpy strokes(&scene, &QtSessionWindow::remotePen);
        QSignalSpy cancels(&scene, &QtSessionWindow::remotePenCancelled);
        tablet(QEvent::TabletPress, {720,450}, true);
        tablet(QEvent::TabletRelease, {1600,1000}, false);
        QCOMPARE(strokes.count(), 2);
        QCOMPARE(strokes.last().at(6).toInt(), int(Qt::NoButton));
        tablet(QEvent::TabletPress, {720,450}, true);
        tablet(QEvent::TabletRelease, point, false); // release over the toolbar
        QCOMPARE(strokes.count(), 4);
        QCOMPARE(strokes.last().at(6).toInt(), int(Qt::NoButton));
        tablet(QEvent::TabletPress, {720,450}, true);

        scene.resize(1100, 700);
        QVERIFY(!cancels.isEmpty());
        QCOMPARE(scene.rootObject()->size(), QSizeF(1100, 700));
        QVERIFY(!scene.presentation().valid()); // Input awaits matching new geometry.
        scene.setWaiting(true);
        QCOMPARE(host.cursor().shape(), Qt::ArrowCursor);
        control.invalidate();
    }
    void windowedSizeUsesLogicalAvailableArea()
    {
        QCOMPARE(QtMetalSessionShell::defaultWindowedSize({1440, 900}, {5120, 2160}), QSize(1152, 486));
        QCOMPARE(QtMetalSessionShell::defaultWindowedSize({1440, 900}, {}), QSize(1152, 720));
        QVERIFY(QtMetalSessionShell::defaultWindowedSize({}, {3840, 2160}).isEmpty());
    }
};

QTEST_MAIN(MacQtSessionTest)
#include "test_macqtsession.moc"
