#pragma once

#include <SDL3/SDL_events.h>

// SDL thread only. Keep the user's capture choice across multiple handoffs,
// even if the second starts before the window regains focus.
class PlankInputRecovery {
public:
    void requestCapture() { m_Restore = true; }

    // The render thread can finish while older input is still in SDL's
    // event queue. Route that input to local controls only.
    void pictureAccepted(Uint64 now) { m_AcceptFrom = now; }
    bool localOnly(const SDL_Event& event, bool ready) const {
        if (ready && event.common.timestamp >= m_AcceptFrom) return false;
        switch (event.type) {
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
        case SDL_EVENT_MOUSE_MOTION:
        case SDL_EVENT_MOUSE_WHEEL:
        case SDL_EVENT_PEN_PROXIMITY_IN:
        case SDL_EVENT_PEN_PROXIMITY_OUT:
        case SDL_EVENT_PEN_DOWN:
        case SDL_EVENT_PEN_UP:
        case SDL_EVENT_PEN_BUTTON_DOWN:
        case SDL_EVENT_PEN_BUTTON_UP:
        case SDL_EVENT_PEN_MOTION:
        case SDL_EVENT_PEN_AXIS:
            return true;
        default:
            return false;
        }
    }

    template<class Input>
    void suspend(Input& input) {
        if (m_Suspended) return;
        m_Restore = m_Restore || input.isCaptureActive();
        m_Suspended = true;
        input.notifyFocusLost();
        input.setCaptureActive(false);
        input.beginRawHidReconnect();
    }

    template<class Input>
    void resume(Input& input, bool focused) {
        if (m_Suspended) {
            input.finishRawHidReconnect();
            m_Suspended = false;
        }
        if (focused) restoreCapture(input);
    }

    template<class Input>
    void restoreCapture(Input& input) {
        if (!m_Restore || m_Suspended) return;
        m_Restore = false;
        input.setCaptureActive(true); // The handler also enforces view-only access.
    }
private:
    Uint64 m_AcceptFrom = 0;
    bool m_Suspended = false;
    bool m_Restore = false;
};
