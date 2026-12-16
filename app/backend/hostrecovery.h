#pragma once

#include <QByteArray>
#include <QString>
#include <QUuid>

namespace PlankHostRecovery {
// The host deliberately sends an idle desktop at about one frame per second.
// Allow several missed idle intervals before probing/reporting a stalled worker.
constexpr quint64 SilenceMs = 3000;
constexpr quint64 ProbeIntervalMs = 1000;

// One timer per negotiated stream. Rebuilding the decoder must not extend
// the wait, and a static desktop after the first picture is always valid.
class FirstPicture {
public:
    enum class Action { None, RequestKeyframe, Presented, Timeout };
    static constexpr quint64 TimeoutMs = 15000;
    static constexpr quint64 StallGapMs = 5000;

    Action poll(quint64 now, bool visible, bool presented) {
        if (m_Done) return Action::None;
        if (presented) {
            m_Done = true;
            return Action::Presented;
        }
        // A sleeping laptop or suspended process cannot observe presentation.
        // Keep the time already spent waiting, but exclude the scheduling gap.
        if (visible && m_Visible && now >= m_Previous && now - m_Previous < StallGapMs)
            m_Elapsed += now - m_Previous;
        m_Visible = visible;
        m_Previous = now;
        if (!visible) return Action::None;
        if (m_Elapsed >= TimeoutMs) {
            m_Done = true;
            return Action::Timeout;
        }
        if (!m_Requested && m_Elapsed >= SilenceMs) {
            m_Requested = true;
            return Action::RequestKeyframe;
        }
        return Action::None;
    }

    bool awaitingVideo() const { return m_Requested && !m_Done; }
    bool done() const { return m_Done; }
private:
    quint64 m_Previous = 0;
    quint64 m_Elapsed = 0;
    bool m_Visible = false;
    bool m_Requested = false;
    bool m_Done = false;
};

inline QString canonicalInstance(const QString& value)
{
    const QUuid id(value);
    if (id.isNull() || value.size() != 36) return {};
    const QString canonical = id.toString(QUuid::WithoutBraces);
    return value.compare(canonical, Qt::CaseInsensitive) == 0 ? canonical : QString();
}

inline bool videoSilent(quint64 now, quint64 lastVideo)
{
    // Schedules a credential-free worker-replacement probe, not an outage
    // warning. Capture may legitimately idle without producing video frames.
    return lastVideo != 0 && now >= lastVideo && now - lastVideo >= SilenceMs;
}

inline bool replacementConfirmed(const QString& before, const QString& after,
                                 const QByteArray& expectedCertificate,
                                 const QByteArray& actualCertificate)
{
    const QString oldId = canonicalInstance(before);
    const QString newId = canonicalInstance(after);
    return !oldId.isEmpty() && !newId.isEmpty() && oldId != newId &&
            expectedCertificate.size() == 32 && expectedCertificate == actualCertificate;
}
}
