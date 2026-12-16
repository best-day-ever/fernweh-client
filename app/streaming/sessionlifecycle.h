#pragma once
#include <atomic>

// The existing session worker owns successful startup/recovery transitions.
// Callback threads may request recovery; any thread may cancel permanently.
// No later completion can revive a cancelled session.
class PlankSessionLifecycle
{
public:
    enum class State { Starting, Streaming, RecoveryQueued, Recovering,
                       ReplacementStarting, ReplacementLost, Stopping, Stopped };
    enum class Loss { Ignore, Reconnect, Terminate };
    State state() const { return m_State.load(); }
    bool streaming() const { return state() == State::Streaming; }
    // The session worker publishes a live picture only for its current
    // decoder. Transport readiness alone must never re-enable remote input.
    bool inputReady() const { return streaming() && m_LivePicture.load(); }
    void picturePresented() { if (streaming()) m_LivePicture.store(true); }
    bool recovering() const { return isRecovering(state()); }
    bool recoveryPending() const {
        const auto current = state();
        return current == State::RecoveryQueued || isRecovering(current);
    }
    bool stopping() const {
        const auto current = state();
        return current == State::Stopping || current == State::Stopped;
    }
    bool started() { return transition(State::Starting, State::Streaming); }
    bool stopIfStreaming() { return transition(State::Streaming, State::Stopping); }
    bool timeoutRecovery() {
        auto current = state();
        while (current == State::RecoveryQueued || isRecovering(current)) {
            if (m_State.compare_exchange_weak(current, State::Stopping)) return true;
        }
        return false;
    }
    bool requestRecovery() { return transition(State::Streaming, State::RecoveryQueued); }
    bool beginRecovery() {
        if (!transition(State::RecoveryQueued, State::Recovering)) return false;
        m_LivePicture.store(false);
        return true;
    }
    // The worker joins all previous producers before arming another transport.
    // Loss and publication compete on the same state, including during decoder setup.
    bool startReplacement() { return transition(State::Recovering, State::ReplacementStarting); }
    bool replacementLost() const { return state() == State::ReplacementLost; }
    void retireReplacement() {
        if (!transition(State::ReplacementStarting, State::Recovering))
            transition(State::ReplacementLost, State::Recovering);
    }
    bool recovered() {
        return transition(State::ReplacementStarting, State::Streaming) ||
               transition(State::Recovering, State::Streaming);
    }
    Loss connectionLost(bool retry) {
        auto current = state();
        for (;;) {
            State next;
            switch (current) {
            case State::Starting: next = State::Stopping; break;
            case State::Streaming: next = retry ? State::RecoveryQueued : State::Stopping; break;
            case State::ReplacementStarting: next = retry ? State::ReplacementLost : State::Stopping; break;
            default: return Loss::Ignore;
            }
            if (m_State.compare_exchange_weak(current, next)) {
                if (next == State::Stopping) return Loss::Terminate;
                return next == State::RecoveryQueued ? Loss::Reconnect : Loss::Ignore;
            }
        }
    }
    void stop() {
        auto current = state();
        while (current != State::Stopping && current != State::Stopped &&
               !m_State.compare_exchange_weak(current, State::Stopping)) {}
    }
    void finished() { m_State.store(State::Stopped); }
private:
    static bool isRecovering(State current) {
        return current == State::Recovering || current == State::ReplacementStarting ||
               current == State::ReplacementLost;
    }
    bool transition(State from, State to) { return m_State.compare_exchange_strong(from, to); }
    std::atomic<State> m_State{State::Starting};
    std::atomic_bool m_LivePicture{false};
};
