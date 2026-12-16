#include "../../app/streaming/planksessionhotkeys.h"
#include "../../app/streaming/input/inputrecovery.h"
#include "../../app/streaming/input/pressedkeys.h"
#include <QtTest>

class TestSessionHotkeys : public QObject
{
    Q_OBJECT
    static SDL_KeyboardEvent key(SDL_Scancode scan, SDL_Keycode letter,
                                 bool down = true, SDL_Keymod mods =
                                 SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_SHIFT)
    {
        SDL_KeyboardEvent result {};
        result.scancode = scan;
        result.key = letter;
        result.down = down;
        result.mod = mods;
        return result;
    }
private slots:
    void bufferedInputStaysLocalAcrossFirstPicture()
    {
        PlankInputRecovery recovery;
        SDL_Event event {};
        event.key = key(SDL_SCANCODE_V, SDLK_V, true, SDL_KMOD_CTRL);
        event.type = SDL_EVENT_KEY_DOWN;
        event.common.timestamp = 25;
        QVERIFY(recovery.localOnly(event, false));
        recovery.pictureAccepted(30);
        QVERIFY(recovery.localOnly(event, true));
        for (auto type : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_WHEEL, SDL_EVENT_PEN_DOWN}) {
            event.type = type;
            QVERIFY(recovery.localOnly(event, true));
        }
        event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        event.common.timestamp = 31;
        QVERIFY(!recovery.localOnly(event, true));
        QVERIFY(recovery.localOnly(event, false));
        recovery.pictureAccepted(50);
        QVERIFY(recovery.localOnly(event, true));
        event.type = SDL_EVENT_RENDER_DEVICE_RESET;
        QVERIFY(!recovery.localOnly(event, false));
    }

    void startupCaptureWaitsForPictureAndFocus()
    {
        struct Input {
            int captures = 0;
            void finishRawHidReconnect() { QFAIL("No handoff at startup"); }
            void setCaptureActive(bool active) { if (active) ++captures; }
        } input;
        PlankInputRecovery recovery;
        recovery.requestCapture();
        QCOMPARE(input.captures, 0);
        recovery.resume(input, false);
        QCOMPARE(input.captures, 0);
        recovery.restoreCapture(input);
        recovery.restoreCapture(input);
        QCOMPARE(input.captures, 1);
    }

    void replacementCaptureRequiresSuccessAndFocus()
    {
        struct Input {
            QStringList calls;
            bool captured = true;
            bool isCaptureActive() { return captured; }
            void notifyFocusLost() { calls << "release"; }
            void setCaptureActive(bool active) {
                calls << (active ? "capture" : "ungrab");
                captured = active;
            }
            void beginRawHidReconnect() { calls << "detach"; }
            void finishRawHidReconnect() { calls << "attach"; }
        } input;
        PlankInputRecovery recovery;
        recovery.suspend(input);
        recovery.restoreCapture(input);
        QCOMPARE(input.calls, QStringList({"release", "ungrab", "detach"}));
        QVERIFY(!input.captured);
        recovery.resume(input, false);
        QCOMPARE(input.calls.last(), QString("attach"));
        QVERIFY(!input.captured);
        recovery.suspend(input);
        recovery.resume(input, false);
        recovery.restoreCapture(input);
        recovery.restoreCapture(input);
        QCOMPARE(input.calls.count("capture"), 1);
        QVERIFY(input.captured);
        input.captured = false;
        recovery.suspend(input);
        recovery.resume(input, true);
        QVERIFY(!input.captured);
        input.captured = true;
        recovery.suspend(input);
        recovery.resume(input, true);
        QCOMPARE(input.calls.last(), QString("capture"));
        QVERIFY(input.captured);
    }

    void releaseKeepsWireKeyAndNormalization()
    {
        PlankPressedKeys keys;
        QList<PlankPressedKeys::Key> released;
        auto release = [&](short key, char flags) { released.append({key, flags}); };
        for (short vk : {0xdc, 0xe2}) {
            for (char flag : {0, 1}) {
                keys.update(vk, 0, true);
                keys.update(vk, 1, true);
                keys.update(vk, 1 - flag, false);
                released.clear();
                keys.releaseAll(release);
                keys.releaseAll(release);
                QCOMPARE(released.size(), 1);
                QCOMPARE(quint16(released.first().first), quint16(0x8000 | vk));
                QCOMPARE(released.first().second, flag);
            }
        }
        keys.consumePasteRelease();
        keys.releaseAll(release);
        QVERIFY(!keys.skipPasteRelease(false));
        keys.consumePasteRelease();
        QVERIFY(!keys.skipPasteRelease(true));
        QVERIFY(!keys.skipPasteRelease(false));
        keys.consumePasteRelease();
        QVERIFY(keys.skipPasteRelease(false));
    }

    void newPressAfterMissingShortcutRelease()
    {
        PlankSessionHotkeys controls;
        QVERIFY(controls.handle(key(SDL_SCANCODE_T, SDLK_T)));
        auto event = key(SDL_SCANCODE_T, SDLK_T, true, SDL_KMOD_NONE);
        event.repeat = true;
        QVERIFY(controls.handle(event));
        event.repeat = false;
        QVERIFY(!controls.handle(event));
        event.down = false;
        QVERIFY(!controls.handle(event));
    }

    void reservedControls_data()
    {
        QTest::addColumn<int>("scan"); QTest::addColumn<quint32>("letter");
        QTest::addColumn<unsigned>("action");
        QTest::newRow("disconnect") << int(SDL_SCANCODE_Q) << quint32(SDLK_Q) << unsigned(PlankSessionHotkeys::Disconnect);
        QTest::newRow("toolbar") << int(SDL_SCANCODE_T) << quint32(SDLK_T) << unsigned(PlankSessionHotkeys::ToggleToolbar);
        QTest::newRow("immersive-mouse") << int(SDL_SCANCODE_M) << quint32(SDLK_M) << unsigned(PlankSessionHotkeys::ToggleImmersiveMouse);
        QTest::newRow("non-latin-mouse") << int(SDL_SCANCODE_M) << quint32(0x043c) << unsigned(PlankSessionHotkeys::ToggleImmersiveMouse);
        QTest::newRow("non-latin-disconnect") << int(SDL_SCANCODE_Q) << quint32(0x0439) << unsigned(PlankSessionHotkeys::Disconnect);
        QTest::newRow("non-latin-toolbar") << int(SDL_SCANCODE_T) << quint32(0x0435) << unsigned(PlankSessionHotkeys::ToggleToolbar);
        QTest::newRow("logical-letter-wins") << int(SDL_SCANCODE_Q) << quint32(SDLK_T) << unsigned(PlankSessionHotkeys::ToggleToolbar);
    }
    void reservedControls()
    {
        QFETCH(int, scan); QFETCH(quint32, letter); QFETCH(unsigned, action);
        PlankSessionHotkeys controls;
        QVERIFY(controls.handle(key(SDL_Scancode(scan), letter)));
        QVERIFY(controls.pending());
        QCOMPARE(unsigned(controls.take()), action);
        QCOMPARE(controls.take(), PlankSessionHotkeys::None);
        // Releases are consumed even when modifiers were released first.
        QVERIFY(controls.handle(key(SDL_Scancode(scan), letter, false, SDL_KMOD_NONE)));
        QVERIFY(!controls.handle(key(SDL_Scancode(scan), letter, false, SDL_KMOD_NONE)));
    }
    void ordinaryAndIncompleteChordsPassThrough()
    {
        PlankSessionHotkeys controls;
        for (auto mods : {SDL_Keymod(0), SDL_Keymod(SDL_KMOD_CTRL | SDL_KMOD_ALT),
                          SDL_Keymod(SDL_KMOD_CTRL | SDL_KMOD_SHIFT),
                          SDL_Keymod(SDL_KMOD_ALT | SDL_KMOD_SHIFT)}) {
            QVERIFY(!controls.handle(key(SDL_SCANCODE_Q, SDLK_Q, true, mods)));
            QVERIFY(!controls.handle(key(SDL_SCANCODE_T, SDLK_T, true, mods)));
        }
        QVERIFY(!controls.handle(key(SDL_SCANCODE_A, SDLK_A)));
        QVERIFY(!controls.handle(key(SDL_SCANCODE_Z, SDLK_Z)));
        QCOMPARE(controls.take(), PlankSessionHotkeys::None);
    }
    void eitherSideAndMixedModifierKeysWork()
    {
        for (auto mods : {SDL_Keymod(SDL_KMOD_LCTRL | SDL_KMOD_LALT | SDL_KMOD_LSHIFT),
                          SDL_Keymod(SDL_KMOD_RCTRL | SDL_KMOD_RALT | SDL_KMOD_RSHIFT),
                          SDL_Keymod(SDL_KMOD_RCTRL | SDL_KMOD_LALT | SDL_KMOD_RSHIFT)}) {
            PlankSessionHotkeys controls;
            QVERIFY(controls.handle(key(SDL_SCANCODE_Q, SDLK_Q, true, mods)));
            QCOMPARE(controls.take(), PlankSessionHotkeys::Disconnect);
            QVERIFY(controls.handle(key(SDL_SCANCODE_T, SDLK_T, true, mods)));
            QCOMPARE(controls.take(), PlankSessionHotkeys::ToggleToolbar);
        }
    }
    void repeatsNeverToggleOrRetrigger()
    {
        PlankSessionHotkeys controls;
        auto event = key(SDL_SCANCODE_T, SDLK_T);
        QVERIFY(controls.handle(event));
        event.repeat = true;
        for (int i = 0; i < 1000; ++i) QVERIFY(controls.handle(event));
        QCOMPARE(controls.take(), PlankSessionHotkeys::ToggleToolbar);
        QVERIFY(controls.handle(event));
        QCOMPARE(controls.take(), PlankSessionHotkeys::None);
    }
    void disconnectWinsOverToolbarInEitherOrder()
    {
        for (bool disconnectFirst : {true, false}) {
            PlankSessionHotkeys controls;
            auto q = key(SDL_SCANCODE_Q, SDLK_Q), t = key(SDL_SCANCODE_T, SDLK_T);
            QVERIFY(controls.handle(disconnectFirst ? q : t));
            QVERIFY(controls.handle(disconnectFirst ? t : q));
            QCOMPARE(controls.take(), PlankSessionHotkeys::Disconnect);
            QCOMPARE(controls.take(), PlankSessionHotkeys::None);
        }
    }
    void twoToolbarPressesCancel()
    {
        PlankSessionHotkeys controls;
        QVERIFY(controls.handle(key(SDL_SCANCODE_T, SDLK_T)));
        QVERIFY(controls.handle(key(SDL_SCANCODE_T, SDLK_T, false)));
        QVERIFY(controls.handle(key(SDL_SCANCODE_T, SDLK_T)));
        QCOMPARE(controls.take(), PlankSessionHotkeys::None);
    }
    void mouseToggleIsLatchedWithoutRepeatsAndDisconnectStillWins()
    {
        PlankSessionHotkeys controls;
        auto m=key(SDL_SCANCODE_M,SDLK_M);
        QVERIFY(controls.handle(m));
        m.repeat=true; QVERIFY(controls.handle(m));
        QCOMPARE(controls.take(),PlankSessionHotkeys::ToggleImmersiveMouse);
        QVERIFY(controls.handle(key(SDL_SCANCODE_M,SDLK_M,false,SDL_KMOD_NONE)));
        QVERIFY(controls.handle(key(SDL_SCANCODE_M,SDLK_M)));
        QVERIFY(controls.handle(key(SDL_SCANCODE_Q,SDLK_Q)));
        QCOMPARE(controls.take(),PlankSessionHotkeys::Disconnect);
    }
    void independentToolbarAndMouseRequestsBothSurvive()
    {
        PlankSessionHotkeys controls;
        QVERIFY(controls.handle(key(SDL_SCANCODE_M,SDLK_M)));
        QVERIFY(controls.handle(key(SDL_SCANCODE_T,SDLK_T)));
        const auto actions=controls.take();
        QVERIFY(actions & PlankSessionHotkeys::ToggleToolbar);
        QVERIFY(actions & PlankSessionHotkeys::ToggleImmersiveMouse);
    }
    void focusLossClearsConsumedKeysButKeepsRequestedExit()
    {
        PlankSessionHotkeys controls;
        QVERIFY(controls.handle(key(SDL_SCANCODE_Q, SDLK_Q)));
        controls.releaseKeys();
        QVERIFY(!controls.handle(key(SDL_SCANCODE_Q, SDLK_Q, false)));
        QCOMPARE(controls.take(), PlankSessionHotkeys::Disconnect);
    }
};
QTEST_GUILESS_MAIN(TestSessionHotkeys)
#include "test_sessionhotkeys.moc"
