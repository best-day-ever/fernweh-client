#pragma once

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>
#include <atomic>

constexpr int SDL_CODE_PLANK_RECONNECT = 105;
constexpr int SDL_CODE_PLANK_BITRATE_APPLIED = 106;
constexpr int SDL_CODE_PLANK_CURSOR = 107;
constexpr int SDL_CODE_PLANK_TABLET_CURSOR = 108;
constexpr int SDL_CODE_PLANK_CURSOR_POSITION = 109;
constexpr int SDL_CODE_PLANK_RECONNECT_COMPLETE = 110;
constexpr int SDL_CODE_PLANK_DECODED_FRAME_SIZE = 115;
constexpr int SDL_CODE_PLANK_APPLY_SCREENS = 116;
constexpr int SDL_CODE_PLANK_COLLABORATION_PERMISSION = 117;
constexpr int SDL_CODE_PLANK_POINTER_CAPTURE = 118;

namespace PlankSessionEvents {
// Only for idempotent commands with no payload. Preserve normal queue order.
// If SDL filters or rejects a post, the loop consumes the intent directly.
template<Uint32 Type, int Code = 0>
class RequiredEvent {
public:
    void post() {
        SDL_Event event = makeEvent();
        if (!SDL_PushEvent(&event)) m_Pending.store(true);
    }

    bool takeRejected(SDL_Event& event) {
        // Only the SDL thread consumes, so avoid a write on the hot path.
        if (!m_Pending.load(std::memory_order_relaxed) || !m_Pending.exchange(false)) return false;
        event = makeEvent();
        return true;
    }
    void clearRejected() { m_Pending.store(false); }
private:
    static SDL_Event makeEvent() {
        SDL_Event event {};
        event.type = Type;
        if (Type == SDL_EVENT_USER) event.user.code = Code;
        return event;
    }
    std::atomic_bool m_Pending{false};
};

struct ControlEvents {
    RequiredEvent<SDL_EVENT_QUIT> quit;
    RequiredEvent<SDL_EVENT_USER, SDL_CODE_PLANK_RECONNECT> reconnect;
    RequiredEvent<SDL_EVENT_USER, SDL_CODE_PLANK_RECONNECT_COMPLETE> complete;
    RequiredEvent<SDL_EVENT_USER, SDL_CODE_PLANK_APPLY_SCREENS> applyScreens;
    RequiredEvent<SDL_EVENT_USER, SDL_CODE_PLANK_COLLABORATION_PERMISSION> permission;
    RequiredEvent<SDL_EVENT_RENDER_DEVICE_RESET> reset;
    RequiredEvent<SDL_EVENT_USER, SDL_CODE_PLANK_CURSOR> cursor;
    RequiredEvent<SDL_EVENT_USER, SDL_CODE_PLANK_CURSOR_POSITION> position;
    RequiredEvent<SDL_EVENT_USER, SDL_CODE_PLANK_TABLET_CURSOR> tablet;
    RequiredEvent<SDL_EVENT_USER, SDL_CODE_PLANK_POINTER_CAPTURE> pointer;
    RequiredEvent<SDL_EVENT_USER, SDL_CODE_PLANK_DECODED_FRAME_SIZE> dimensions;
    RequiredEvent<SDL_EVENT_USER, SDL_CODE_PLANK_BITRATE_APPLIED> bitrate;

    // The event thread may consume the request while Windows reports the
    // minimized window outside every display. Retry once it has a display.
    bool deferReset(bool minimized) {
        m_DeferredReset = minimized;
        return minimized;
    }
    bool needsDecoder(bool missing) const { return missing || m_DeferredReset; }

    bool takeRejected(SDL_Event& event, bool reconnecting) {
        if (quit.takeRejected(event)) return true;
        // A completion is also an input barrier. Drain keys and clicks from
        // the handoff before the replacement is allowed to receive input.
        if (complete.takeRejected(event)) {
            if (!SDL_HasEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST)) return true;
            complete.post();
        }
        if (!reconnecting && (reconnect.takeRejected(event) || permission.takeRejected(event) ||
                              applyScreens.takeRejected(event) || reset.takeRejected(event))) return true;
        // Cursor mailboxes suppress further notifications until consumed.
        return pointer.takeRejected(event) || dimensions.takeRejected(event) ||
               cursor.takeRejected(event) || tablet.takeRejected(event) ||
               position.takeRejected(event) || bitrate.takeRejected(event);
    }
private:
    bool m_DeferredReset = false;
};

// Called and consumed by the session event thread. A rejected/filtered enqueue
// must not leave a barrier that no future event can release.
inline bool queueWindowEventBarrier(int& pending, int code)
{
    SDL_Event event {};
    event.type = SDL_EVENT_USER;
    event.user.code = code;
    if (!SDL_PushEvent(&event)) return false;
    ++pending;
    return true;
}

inline void completeWindowEventBarrier(int& pending)
{
    if (pending > 0) --pending;
}

inline bool dispatchWindowEventBarrier(const SDL_UserEvent& event, int& pending, int code)
{
    if (event.code != code) return false;
    completeWindowEventBarrier(pending);
    return true;
}

// A visible native window does not guarantee that a Shown/resize notification
// is still queued. Bootstrap (and repair after fullscreen teardown) from the
// decoder's state instead. Do not enqueue the reset: a full queue must not
// strand video without a decoder, and existing control/close events stay intact.
inline bool waitForEvent(SDL_Event& event, int timeoutMs, SDL_Window* window,
                         bool decoderMissing)
{
    if (decoderMissing && window != nullptr &&
            !(SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED)) {
        event = {};
        event.type = SDL_EVENT_RENDER_DEVICE_RESET;
        return true;
    }
    return SDL_WaitEventTimeout(&event, timeoutMs);
}

// SDL emits Quit only for the last visible top-level window. A stream can
// own several windows, so each owned Close request must end the session.
inline bool closeRequestsDisconnect(const SDL_Event& event, bool isPresentationWindow)
{
    return event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && isPresentationWindow;
}
}
