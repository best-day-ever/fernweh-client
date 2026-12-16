#pragma once

#include <QPair>
#include <QSet>
#include <utility>

// Two physical keys may share a VK but require distinct normalization flags.
// The Host indexes held keys by both values.
class PlankPressedKeys {
public:
    using Key = QPair<short, char>;

    Key update(short vk, char flags, bool down) {
        const Key key{static_cast<short>(0x8000 | vk), flags};
        if (down) m_Held.insert(key);
        else m_Held.remove(key);
        return key;
    }

    void consumePasteRelease() { m_Paste = true; }
    bool skipPasteRelease(bool down) { return std::exchange(m_Paste, false) && !down; }

    template<class Release>
    void releaseAll(Release release) {
        m_Paste = false;
        for (const auto& key : std::as_const(m_Held)) release(key.first, key.second);
        m_Held.clear();
    }
private:
    QSet<Key> m_Held;
    bool m_Paste = false;
};
