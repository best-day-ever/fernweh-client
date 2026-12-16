#pragma once

#include <mutex>

// Shared by the control callback and the session UI. One reply belongs to
// one request on the current transport. Never combine fields from two replies.
class PlankBitrateFeedback
{
public:
    struct Reading {
        int requested = 0;
        int applied = 0;
        int peak = 0;
    };

    void reset()
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Expected = 0;
        m_Reading = {};
    }

    // Arm before sending. Even a failed send must leave the target retryable.
    void expect(int target)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Expected = target;
        m_Reading = {};
    }

    bool confirm(Reading reply)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        if (reply.requested != m_Expected || reply.applied <= 0 || !m_Expected) return false;
        m_Reading = reply;
        return true;
    }

    Reading snapshot() const
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return m_Reading;
    }

private:
    mutable std::mutex m_Mutex;
    int m_Expected = 0;
    Reading m_Reading;
};
