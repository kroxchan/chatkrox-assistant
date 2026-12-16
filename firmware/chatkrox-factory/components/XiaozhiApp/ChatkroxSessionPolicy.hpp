#pragma once
#include <cstdint>
#include <atomic>

namespace esp_brookesia::apps {

struct ChatkroxSessionPolicy {
    enum class Tts { Reject, IdlePush, Conversation };

    static Tts admitTts(bool visible, bool channel_open, bool idle,
                        bool conversation, bool reminder)
    {
        if (!visible || !channel_open) return Tts::Reject;
        if (idle) return Tts::IdlePush;
        if (conversation && !reminder) return Tts::Conversation;
        return Tts::Reject;
    }

    static bool resumeListening(bool idle_push, bool auto_listen)
    {
        return !idle_push && auto_listen;
    }

    static bool sameTurn(uint32_t incoming, uint32_t current)
    {
        return incoming != 0 && incoming == current;
    }
};

// Receive-thread batch identity; invalidation is safe from the controller task.
class ChatkroxTtsStream {
public:
    bool begin(bool visible, bool open, bool idle, bool conversation,
               bool reminder, uint32_t generation)
    {
        const bool accepted = generation != 0 &&
            ChatkroxSessionPolicy::admitTts(visible, open, idle, conversation, reminder)
                != ChatkroxSessionPolicy::Tts::Reject;
        _generation.store(accepted ? generation : 0);
        return accepted;
    }
    uint32_t token() const { return _generation.load(); }
    bool accepts(uint32_t current) const
    {
        return ChatkroxSessionPolicy::sameTurn(token(), current);
    }
    void invalidate() { _generation.store(0); }
private:
    std::atomic<uint32_t> _generation{0};
};

} // namespace esp_brookesia::apps
