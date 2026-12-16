#include <QtTest>
#include "../../app/streaming/monotonicclock.h"
#include "desktopstage.h"
#include "hostrecovery.h"
#include "../../app/streaming/plankreconnectpolicy.h"
#include "../../app/streaming/sessionlifecycle.h"
#include <thread>

class TestDesktopStage : public QObject
{
    Q_OBJECT
private slots:
    void firstPictureOnlyCountsVisibleTime()
    {
        using Picture = PlankHostRecovery::FirstPicture;
        using Action = Picture::Action;
        Picture picture;
        QVERIFY(picture.poll(0, true, false) == Action::None);
        QVERIFY(picture.poll(2999, true, false) == Action::None);
        QVERIFY(!picture.awaitingVideo());
        QVERIFY(picture.poll(3000, true, false) == Action::RequestKeyframe);
        QVERIFY(picture.awaitingVideo());
        QVERIFY(picture.poll(3100, false, false) == Action::None);
        QVERIFY(picture.poll(60000, false, false) == Action::None);
        QVERIFY(picture.poll(61000, true, false) == Action::None);
        QVERIFY(picture.poll(65000, true, false) == Action::None);
        QVERIFY(picture.poll(69000, true, false) == Action::None);
        QVERIFY(picture.poll(72999, true, false) == Action::None);
        QVERIFY(picture.poll(73000, true, false) == Action::Timeout);
        QVERIFY(picture.poll(74000, true, false) == Action::None);
        QVERIFY(picture.done());
    }

    void quietDesktopStaysConnectedUntilFreshTransport()
    {
        using Picture = PlankHostRecovery::FirstPicture;
        using Action = Picture::Action;
        Picture picture;
        QVERIFY(picture.poll(0, true, false) == Action::None);
        QVERIFY(picture.poll(Picture::TimeoutMs, true, true) == Action::Presented);
        QVERIFY(picture.poll(3600000, true, false) == Action::None);
        QVERIFY(!picture.awaitingVideo());
        picture = {};
        QVERIFY(picture.poll(0, true, false) == Action::None);
        QVERIFY(picture.poll(3000, true, false) == Action::RequestKeyframe);
        QVERIFY(picture.poll(3600000, true, false) == Action::None); // wake from sleep
        QVERIFY(picture.poll(3604000, true, false) == Action::None);
        QVERIFY(picture.poll(3608000, true, false) == Action::None);
        QVERIFY(picture.poll(3612000, true, false) == Action::Timeout);
        PlankSessionLifecycle session;
        QVERIFY(session.started() && session.requestRecovery());
        QVERIFY(!session.stopIfStreaming());
        QVERIFY(session.beginRecovery());
    }

    void inputWaitsForCurrentLivePicture()
    {
        PlankSessionLifecycle session;
        QVERIFY(session.started());
        QVERIFY(!session.inputReady());
        session.picturePresented();
        QVERIFY(session.inputReady());
        QVERIFY(session.requestRecovery() && session.beginRecovery());
        session.picturePresented(); // old swap completing during teardown
        QVERIFY(!session.inputReady());
        QVERIFY(session.startReplacement());
        session.picturePresented(); // decoder qualification
        QVERIFY(session.recovered());
        QVERIFY(!session.inputReady());
        session.picturePresented();
        QVERIFY(session.inputReady());
        session.stop();
        QVERIFY(!session.inputReady());
    }

    void replacementMustSurviveUntilPublication()
    {
        using Loss = PlankSessionLifecycle::Loss;
        PlankSessionLifecycle session;
        QVERIFY(session.started());
        QVERIFY(session.connectionLost(true) == Loss::Reconnect);
        QVERIFY(session.connectionLost(true) == Loss::Ignore);
        QVERIFY(session.beginRecovery());
        QVERIFY(session.connectionLost(true) == Loss::Ignore); // retiring receiver
        QVERIFY(session.startReplacement());
        QVERIFY(session.connectionLost(true) == Loss::Ignore); // worker owns retry
        QVERIFY(session.replacementLost());
        QVERIFY(!session.recovered());
        QVERIFY(!session.startReplacement());
        session.retireReplacement();
        QVERIFY(session.startReplacement());
        QVERIFY(session.recovered());
        QVERIFY(!session.timeoutRecovery());
        QVERIFY(session.streaming());
        QVERIFY(session.connectionLost(true) == Loss::Reconnect);
        QVERIFY(session.beginRecovery());
        QVERIFY(session.startReplacement());
        QVERIFY(session.connectionLost(false) == Loss::Terminate);
        session.retireReplacement();
        QVERIFY(session.stopping());
        QVERIFY(!session.recovered());
        PlankSessionLifecycle initial;
        QVERIFY(initial.connectionLost(true) == Loss::Terminate);
        QVERIFY(!initial.started());
        PlankSessionLifecycle expired;
        QVERIFY(expired.started() && expired.requestRecovery() && expired.beginRecovery());
        QVERIFY(expired.startReplacement() && expired.timeoutRecovery());
        QVERIFY(!expired.recovered() && expired.stopping());
    }

    void lossRacingPublicationCannotLeaveADeadStream()
    {
        for (int i = 0; i < 500; ++i) {
            PlankSessionLifecycle session;
            QVERIFY(session.started() && session.requestRecovery() &&
                    session.beginRecovery() && session.startReplacement());
            std::thread receiver([&] { session.connectionLost(true); });
            const bool published = session.recovered();
            receiver.join();
            QVERIFY(!session.streaming());
            QVERIFY(published ? session.state() == PlankSessionLifecycle::State::RecoveryQueued :
                                session.replacementLost());
            session.stop();
            QVERIFY(!session.recovered());
        }
    }

    void diagnosticSampleAgesAreBounded()
    {
        // Packet and rendered-statistics samples share the monotonic epoch;
        // SDL presentation timers may start at an unrelated process offset.
        QCOMPARE(PlankClock::ageMilliseconds(500, 750), std::uint32_t(250));
        QCOMPARE(PlankClock::ageMilliseconds(0, 750), std::uint32_t(60000));
        QCOMPARE(PlankClock::ageMilliseconds(750, 500), std::uint32_t(0));
        QCOMPARE(PlankClock::ageMilliseconds(500, 500), std::uint32_t(0));
        QCOMPARE(PlankClock::ageMilliseconds(1, 60001), std::uint32_t(60000));
        QCOMPARE(PlankClock::ageMilliseconds(1, std::uint64_t(1) << 40), std::uint32_t(60000));
        QCOMPARE(PlankClock::ageMilliseconds(500, 750, 100), std::uint32_t(100));
    }

    void reconnectWaitDeadline()
    {
        PlankReconnectPolicy policy;
        QVERIFY(!policy.allowsRequest(0));
        policy.allowUntil(30000);
        QVERIFY(policy.allowsRequest(29999));
        QVERIFY(!policy.allowsRequest(30000));
        QVERIFY(!policy.allowsRequest(60000)); // Unanswered prompt remains paused.
        policy.allowUntil(90000); // Explicit Keep Waiting, not a timer retry.
        QVERIFY(policy.allowsRequest(60000));
        QVERIFY(!policy.allowsRequest(90000));
    }

    void reconnectRejectionPolicy()
    {
        for (int status : {400, 403, 404, 423}) {
            QVERIFY(PlankReconnectPolicy::terminalStatus(status, true));
            QVERIFY(PlankReconnectPolicy::terminalStatus(status, false));
        }
        QVERIFY(PlankReconnectPolicy::terminalStatus(401, true));
        QVERIFY(!PlankReconnectPolicy::terminalStatus(401, true, true)); // Confirmed desktop handover or sign-out.
        QVERIFY(PlankReconnectPolicy::terminalStatus(403, true, true));
        QVERIFY(PlankReconnectPolicy::terminalStatus(423, true, true));
        QVERIFY(!PlankReconnectPolicy::terminalStatus(401, false)); // Expired worker token.
        for (int status : {409, 425, 429, 500, 502, 503, 504}) {
            QVERIFY(!PlankReconnectPolicy::terminalStatus(status, true));
            QVERIFY(!PlankReconnectPolicy::terminalStatus(status, false));
        }
    }

    void initialLaunchWaitsOnlyForExplicitActiveDesktopResponse()
    {
        constexpr auto active = "PLANK workstation session is active";
        QVERIFY(PlankReconnectPolicy::activeDesktopResponse(409, active));
        QVERIFY(!PlankReconnectPolicy::activeDesktopResponse(409, "Host output topology changed; refresh and retry"));
        QVERIFY(!PlankReconnectPolicy::activeDesktopResponse(409, ""));
        for (int status : {401, 403, 423, 425, 503}) {
            QVERIFY(!PlankReconnectPolicy::activeDesktopResponse(status, active));
        }
    }

    void sdlHandoffAdmissionCanContinuePastTheNotice()
    {
        PlankReconnectPolicy policy;
        QCOMPARE(policy.startRecovery(1000, 15000, false, true), uint64_t(16000));
        QVERIFY(policy.allowsRequest(16000));
        // The broker accepted a connection just after the original prompt.
        // The following poll must still be able to authenticate and launch.
        QVERIFY(policy.allowsRequest(17700));
        QVERIFY(policy.allowsRequest(43000));
        QVERIFY(!PlankReconnectPolicy::terminalStatus(409, true));
        QVERIFY(PlankReconnectPolicy::terminalStatus(403, true, true));
        policy.allowUntil(0);
        QVERIFY(!policy.allowsRequest(43000));
    }

    void sdlAutomaticDisconnectAllowsTimeForAPlannedHandoff()
    {
        PlankReconnectPolicy policy;
        QCOMPARE(policy.startRecovery(1000, 15000, true, true), uint64_t(61000));
        QVERIFY(policy.allowsRequest(43000));
        QVERIFY(!policy.allowsRequest(61000));
        QCOMPARE(policy.startRecovery(1000, 90000, true, true), uint64_t(91000));
        QVERIFY(policy.allowsRequest(90999));
        QVERIFY(!policy.allowsRequest(91000));

        // An ordinary outage still obeys the user's automatic disconnect time.
        QCOMPARE(policy.startRecovery(1000, 15000, true, false), uint64_t(16000));
        QVERIFY(policy.allowsRequest(15999));
        QVERIFY(!policy.allowsRequest(16000));
    }

    void displayTransitionReauthenticatesUntilReplacementIsReady()
    {
        PlankDisplayTransitionPolicy transition(120000);
        QVERIFY(!transition.needsAuthentication());
        QVERIFY(!transition.retryAuthentication(503, 500));

        // Launch returned425, then the old worker's bearer returned401.
        transition.authenticationLost(1000);
        QVERIFY(transition.needsAuthentication());
        // A fresh broker admission can see offline/busy/rate-limit responses
        // while GDM and the new worker start. None requires a manual connect.
        for (int status : {401, 409, 425, 429, 500, 502, 503, 504}) {
            QVERIFY(transition.retryAuthentication(status, 1500));
        }
        transition.authenticated();
        QVERIFY(!transition.needsAuthentication());
        QVERIFY(!transition.retryAuthentication(503, 2000));
        QVERIFY(!transition.expired(2000)); // Continue topology/launch in this attempt.
    }

    void displayTransitionDenialsHaveOneNonSlidingGrace()
    {
        PlankDisplayTransitionPolicy transition(120000);
        transition.authenticationLost(1000);
        QVERIFY(transition.retryAuthentication(401, 15999));
        QVERIFY(!transition.retryAuthentication(401, 16000));
        // Even a second worker change cannot extend denial retries.
        transition.authenticated();
        transition.authenticationLost(17000);
        QVERIFY(!transition.retryAuthentication(401, 17000));
        QVERIFY(transition.retryAuthentication(503, 17000));
        // Ownership/authorization failures are terminal throughout the grace.
        for (int status : {400, 403, 404, 423}) {
            QVERIFY(!transition.retryAuthentication(status, 1500));
        }
        QVERIFY(PlankReconnectPolicy::terminalStatus(401, true));
    }

    void displayTransitionDeadlineIncludesRequestTime_data()
    {
        QTest::addColumn<qulonglong>("maximumWaitMs");
        QTest::newRow("legacy-layout") << qulonglong(45000);
        QTest::newRow("arrangement") << qulonglong(120000);
    }

    void displayTransitionDeadlineIncludesRequestTime()
    {
        QFETCH(qulonglong, maximumWaitMs);
        PlankDisplayTransitionPolicy transition(maximumWaitMs);
        transition.authenticationLost(maximumWaitMs - 1000);
        QVERIFY(transition.retryAuthentication(401, maximumWaitMs - 1));
        QVERIFY(!transition.expired(maximumWaitMs - 1));
        // Time supplied by a monotonic clock includes slow HTTP requests,
        // not just the half-second polling sleeps.
        for (qulonglong elapsed : {maximumWaitMs, maximumWaitMs + 15000}) {
            QVERIFY(transition.expired(elapsed));
            for (int status : {401, 409, 425, 429, 503}) {
                QVERIFY(!transition.retryAuthentication(status, elapsed));
            }
        }
    }

    void automaticRecoveryDoesNotPauseForTheNotice()
    {
        PlankReconnectPolicy policy;
        policy.allowContinuously();
        for (uint64_t now : {0ULL, 14999ULL, 15000ULL, 30000ULL, 60000ULL, 86400000ULL})
            QVERIFY(policy.allowsRequest(now));
        // Explicit disconnect revokes recovery. A later session can still
        // choose the bounded automatic-disconnect policy.
        policy.allowUntil(0);
        QVERIFY(!policy.allowsRequest(60000));
        policy.allowUntil(75000);
        QVERIFY(policy.allowsRequest(74999));
        QVERIFY(!policy.allowsRequest(75000));
    }

    void boundsWorkerProbeTrigger()
    {
        using namespace PlankHostRecovery;
        QVERIFY(!videoSilent(10000, 0)); // No first frame yet.
        QVERIFY(!videoSilent(999, 1000));
        QVERIFY(!videoSilent(1999, 1000));
        QVERIFY(!videoSilent(2000, 1000)); // Healthy idle cadence is 1 fps.
        QVERIFY(!videoSilent(2300, 1000)); // Scheduling/network jitter is normal.
        QVERIFY(!videoSilent(3999, 1000));
        QVERIFY(videoSilent(4000, 1000));
        QVERIFY(!videoSilent(2001, 2000)); // Incoming video cancels recovery.
    }

    void requiresPinnedCertificateAndReplacement()
    {
        using namespace PlankHostRecovery;
        const QString first = "11111111-1111-4111-8111-111111111111";
        const QString second = "22222222-2222-4222-8222-222222222222";
        const QByteArray certificate(32, 'a');
        QVERIFY(replacementConfirmed(first, second, certificate, certificate));
        QVERIFY(!replacementConfirmed(first, first, certificate, certificate));
        QVERIFY(!replacementConfirmed(first, second, certificate, QByteArray(32, 'b')));
        QVERIFY(!replacementConfirmed(first, second, {}, {}));
        for (const QString& invalid : {QString(), QStringLiteral("not-an-instance"),
                                       QStringLiteral("00000000-0000-0000-0000-000000000000"),
                                       "{" + second + "}"}) {
            QVERIFY(!replacementConfirmed(first, invalid, certificate, certificate));
            QVERIFY(!replacementConfirmed(invalid, second, certificate, certificate));
        }
    }

    void requiresAuthenticatedGreeter()
    {
        QJsonObject response {{"state", "authenticated"},
                              {"session_token", "synthetic-test-token"},
                              {"desktop_stage", "greeter"}};
        QVERIFY(plankAuthenticatedGreeter(response));
        for (const QString& stage : {QStringLiteral("user"), QStringLiteral("unknown"),
                                     QStringLiteral("closing"), QStringLiteral("Greeter"), QString()}) {
            response["desktop_stage"] = stage;
            QVERIFY(!plankAuthenticatedGreeter(response));
        }
        response["desktop_stage"] = "greeter";
        for (const QString& state : {QStringLiteral("challenge"), QStringLiteral("denied"), QString()}) {
            response["state"] = state;
            QVERIFY(!plankAuthenticatedGreeter(response));
        }
        response["state"] = "authenticated";
        response.remove("session_token");
        QVERIFY(!plankAuthenticatedGreeter(response));
        response["session_token"] = "";
        QVERIFY(!plankAuthenticatedGreeter(response));
        response["session_token"] = 123;
        QVERIFY(!plankAuthenticatedGreeter(response));
        QVERIFY(!plankAuthenticatedGreeter({}));
    }

    void parsesDesktopSignOut()
    {
        using State = PlankDesktopSignOut::State;
        const QString alice = QStringLiteral("alice");
        PlankDesktopSignOut reply = PlankDesktopSignOut::fromResponse(409, alice, "available");
        QCOMPARE(reply.state, State::Available);
        QCOMPARE(reply.owner, alice);
        QCOMPARE(PlankDesktopSignOut::fromResponse(409, alice, "connected").state, State::Connected);
        QCOMPARE(PlankDesktopSignOut::fromResponse(503, alice, "started").state, State::Started);
        QCOMPARE(PlankDesktopSignOut::fromResponse(409, "alice@ipa.example", "available").owner,
                 QStringLiteral("alice@ipa.example"));

        // Status and offer must agree; other launch refusals are not ours.
        QCOMPARE(PlankDesktopSignOut::fromResponse(503, alice, "available").state, State::None);
        QCOMPARE(PlankDesktopSignOut::fromResponse(409, alice, "started").state, State::None);
        QCOMPARE(PlankDesktopSignOut::fromResponse(200, alice, "available").state, State::None);
        QCOMPARE(PlankDesktopSignOut::fromResponse(409, alice, "Available").state, State::None);
        QCOMPARE(PlankDesktopSignOut::fromResponse(409, alice, QString()).state, State::None);
        for (const QString& owner : {QString(), QStringLiteral("alice bob"), QStringLiteral(" alice"),
                                     QStringLiteral("alice\n"), QStringLiteral("a\tb"),
                                     QString(257, QChar('a'))}) {
            reply = PlankDesktopSignOut::fromResponse(409, owner, "available");
            QCOMPARE(reply.state, State::None);
            QVERIFY(reply.owner.isEmpty());
        }
    }

    void decidesDesktopSignOutStep()
    {
        using Step = PlankDesktopSignOut::Step;
        const auto reply = [](int status, const char* owner, const char* offer) {
            return PlankDesktopSignOut::fromResponse(status, owner, offer);
        };
        const auto step = PlankDesktopSignOut::nextStep;
        const QString none;
        const QString alice = QStringLiteral("alice");

        QCOMPARE(step({}, false, true, none), Step::NotApplicable);
        // Available: offer once, and only with credentials for the reconnect.
        QCOMPARE(step(reply(409, "alice", "available"), false, true, none), Step::Confirm);
        QCOMPARE(step(reply(409, "alice", "available"), false, false, none), Step::InUse);
        QCOMPARE(step(reply(409, "alice", "available"), true, true, none), Step::InUse);
        QCOMPARE(step(reply(409, "alice", "available"), false, true, alice), Step::Unexpected);
        // The owner changed between the offer and the confirmed retry.
        QCOMPARE(step(reply(409, "bob", "available"), false, true, alice), Step::Confirm);
        // Connected never offers sign-out, before or after a retry.
        QCOMPARE(step(reply(409, "alice", "connected"), false, true, none), Step::InUse);
        QCOMPARE(step(reply(409, "bob", "connected"), false, true, alice), Step::InUse);
        QCOMPARE(step(reply(409, "alice", "connected"), true, true, none), Step::InUse);
        // Started only answers the sign-out this Client asked for.
        QCOMPARE(step(reply(503, "alice", "started"), false, true, alice), Step::AwaitGreeter);
        QCOMPARE(step(reply(503, "alice", "started"), false, true, none), Step::Unexpected);
        QCOMPARE(step(reply(503, "bob", "started"), false, true, alice), Step::Unexpected);

        // While waiting for the sign-in screen.
        QVERIFY(PlankDesktopSignOut::stillSigningOut(reply(409, "alice", "available"), alice));
        QVERIFY(!PlankDesktopSignOut::stillSigningOut(reply(409, "bob", "available"), alice));
        QVERIFY(!PlankDesktopSignOut::stillSigningOut(reply(409, "alice", "connected"), alice));
        QVERIFY(!PlankDesktopSignOut::stillSigningOut(reply(409, "alice", "available"), none));
        QVERIFY(!PlankDesktopSignOut::stillSigningOut({}, alice));
    }

    void joinRequiresAnExplicitAvailableDesktop()
    {
        for (const QString& offer : {QStringLiteral("available"), QStringLiteral("connected")}) {
            QVERIFY(PlankDesktopSignOut::fromResponse(409, "alice", offer, "1").collaborationAvailable);
            for (const QString& hint : {QString(), QStringLiteral("0"), QStringLiteral("true"),
                                       QStringLiteral("01"), QStringLiteral(" 1")}) {
                QVERIFY(!PlankDesktopSignOut::fromResponse(409, "alice", offer, hint).collaborationAvailable);
            }
        }
        QVERIFY(!PlankDesktopSignOut::fromResponse(503, "alice", "started", "1").collaborationAvailable);
        QVERIFY(!PlankDesktopSignOut::fromResponse(403, "alice", "available", "1").collaborationAvailable);
        QVERIFY(!PlankDesktopSignOut::fromResponse(409, "", "available", "1").collaborationAvailable);
    }

    void supportUnlockRequiresAnExplicitOfferAndCanonicalGeneration()
    {
        const auto reply = [](const QString& unlock, const QString& generation) {
            return PlankDesktopSignOut::fromResponse(409, "alice", "available", "0", unlock, generation);
        };
        QVERIFY(reply("1", "7").supportUnlockAvailable);
        QCOMPARE(reply("1", "7").desktopGeneration, QString("7"));
        QVERIFY(reply("1", "18446744073709551615").supportUnlockAvailable);
        for (const QString& generation : {QString(), QStringLiteral("0"), QStringLiteral("01"),
              QStringLiteral("-1"), QStringLiteral("+1"), QStringLiteral(" 7"),
              QStringLiteral("18446744073709551616"), QStringLiteral("7\n")}) {
            QVERIFY(!reply("1", generation).supportUnlockAvailable);
        }
        for (const QString& unlock : {QString(), QStringLiteral("0"), QStringLiteral("true")})
            QVERIFY(!reply(unlock, "7").supportUnlockAvailable);
        QVERIFY(!PlankDesktopSignOut::fromResponse(409, "alice", "available", "1", "1", "7").supportUnlockAvailable);
        QVERIFY(!PlankDesktopSignOut::fromResponse(503, "alice", "started", "0", "1", "7").supportUnlockAvailable);
        QVERIFY(!PlankDesktopSignOut::fromResponse(409, "", "available", "0", "1", "7").supportUnlockAvailable);
    }
};

QTEST_GUILESS_MAIN(TestDesktopStage)
#include "test_desktopstage.moc"
