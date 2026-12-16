#include "VoicePlaybackGain.hpp"
#include <cassert>

int main()
{
    using chatkrox::voicePlaybackGainQ10;
    using chatkrox::scaleVoicePlaybackSample;
    assert(voicePlaybackGainQ10(0) == 1024);
    assert(voicePlaybackGainQ10(80) == 1024);
    assert(voicePlaybackGainQ10(100) == 1448);
    assert(voicePlaybackGainQ10(150) == 1448);
    assert(scaleVoicePlaybackSample(-32768, 1024) == -32768);
    assert(scaleVoicePlaybackSample(10000, 1448) == 14140);
    assert(scaleVoicePlaybackSample(-10000, 1448) == -14140);
    assert(scaleVoicePlaybackSample(0, 1448) == 0);
    int previous = 0;
    for (int sample = 0; sample <= 32767; ++sample) {
        int output = scaleVoicePlaybackSample(sample, 1448);
        assert(output >= previous);
        assert(output >= sample);
        assert(output <= 32767);
        previous = output;
    }
    assert(scaleVoicePlaybackSample(-32768, 1448) == -32768);
}
