#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace krox {

inline constexpr uint32_t FrameMs = 125;
inline constexpr unsigned MaxFrames = 64;
inline constexpr unsigned DunkFrames = 47;
enum class Clip : uint8_t { Still, Idle, Thinking, Speaking, Dunk, Count };

inline uint16_t thinkingPixel(unsigned x, unsigned y, uint16_t pixel)
{
    // The real border is inset in some frames; other frames put the orange
    // ball inside that area. Only lift pale, near-neutral pixels to white.
    if (x >= 54 && x < 266 && y >= 9 && y < 314) return pixel;
    const int r = ((pixel >> 11) & 31) * 255 / 31;
    const int g = ((pixel >> 5) & 63) * 255 / 63;
    const int b = (pixel & 31) * 255 / 31;
    return r >= 226 && g >= 226 && b >= 222 && r - b <= 23 && b - r <= 23
           ? uint16_t{0xffff} : pixel;
}

struct Frame {
    uint8_t *data = nullptr;
    size_t size = 0;
};

struct Frames {
    Frame entries[MaxFrames]{};
    unsigned count = 0;

    bool parse(uint8_t *data, size_t size)
    {
        count = 0;
        if (!data || size < 8 || std::memcmp(data, "KRX1", 4) != 0) return false;
        const uint32_t n = read32(data + 4);
        if (n == 0 || n > MaxFrames) return false;
        size_t pos = 8;
        for (uint32_t i = 0; i < n; ++i) {
            if (size - pos < 4) return false;
            const uint32_t length = read32(data + pos);
            pos += 4;
            if (length < 4 || length > size - pos || data[pos] != 0xff ||
                    data[pos + 1] != 0xd8 || data[pos + length - 2] != 0xff ||
                    data[pos + length - 1] != 0xd9) return false;
            entries[i] = {data + pos, length};
            pos += length;
        }
        if (pos != size) return false;
        count = n;
        return true;
    }

    Frame at(unsigned i) const { return i < count ? entries[i] : Frame{}; }

private:
    static uint32_t read32(const uint8_t *p)
    {
        return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
    }
};

struct Sample {
    Clip clip;
    unsigned index;
};

class Timeline {
public:
    Sample sample(uint32_t now, Clip wanted, uint32_t celebration, unsigned count)
    {
        if (celebration != _seen_celebration) {
            _seen_celebration = celebration;
            _celebration_start = now;
            _celebrating = true;
        }
        if (_celebrating) {
            const uint32_t elapsed = now - _celebration_start;
            if (elapsed < DunkFrames * FrameMs) return {Clip::Dunk, elapsed / FrameMs};
            _celebrating = false;
            _current = Clip::Count;
        }
        if (wanted != _current) {
            _current = wanted;
            _start = now;
        }
        return {wanted, count ? ((now - _start) / FrameMs) % count : 0};
    }

private:
    Clip _current = Clip::Count;
    uint32_t _start = 0;
    uint32_t _seen_celebration = 0;
    uint32_t _celebration_start = 0;
    bool _celebrating = false;
};

} // namespace krox
