#pragma once

#include <cstdint>

namespace chatkrox {

constexpr int voicePlaybackGainQ10(int volume)
{
    // Keep the normal range unchanged and add up to +3 dB above 80.
    return volume <= 80 ? 1024 : volume >= 100 ? 1448 :
           1024 + ((volume - 80) * 424) / 20;
}

inline int16_t scaleVoicePlaybackSample(int16_t sample, int gain_q10)
{
    if (gain_q10 == 1024) {
        return sample;
    }
    if (sample == -32768) {
        return sample;
    }
    const int magnitude = sample < 0 ? -sample : sample;
    const int scaled = (magnitude * gain_q10) / 1024;
    constexpr int knee = 22000;
    constexpr int headroom = 32767 - knee;
    constexpr int max_excess = (32767 * 1448) / 1024 - knee;
    constexpr int knee_curve =
        (headroom * max_excess + max_excess - headroom - 1) /
        (max_excess - headroom);
    if (scaled <= knee || scaled <= magnitude) {
        return sample < 0 ? -scaled : scaled;
    }
    const int excess = scaled - knee;
    const int compressed = knee + (excess * knee_curve) / (excess + knee_curve);
    const int output = compressed < magnitude ? magnitude : compressed;
    return sample < 0 ? -output : output;
}

} // namespace chatkrox
