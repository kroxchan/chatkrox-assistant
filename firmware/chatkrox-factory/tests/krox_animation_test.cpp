#include "KroxAnimationModel.hpp"
#include <cassert>
#include <vector>

int main()
{
    using namespace krox;
    // One short synthetic frame, followed by strict size checks.
    std::vector<uint8_t> pack{'K','R','X','1',1,0,0,0, 4,0,0,0, 0xff,0xd8,0xff,0xd9};
    Frames frames;
    assert(frames.parse(pack.data(), pack.size()) && frames.count == 1);
    assert(frames.at(0).size == 4 && frames.at(1).size == 0);
    assert(!frames.parse(pack.data(), pack.size() - 1));
    assert(frames.count == 0);
    pack[8] = 250;
    assert(!frames.parse(pack.data(), pack.size()));
    pack[8] = 4;
    pack.push_back(0);
    assert(!frames.parse(pack.data(), pack.size()));

    Timeline timeline;
    constexpr uint32_t start = UINT32_MAX - 100;
    auto frame = timeline.sample(start, Clip::Idle, 0, 48);
    assert(frame.clip == Clip::Idle && frame.index == 0);
    frame = timeline.sample(start + 300, Clip::Idle, 0, 48);
    assert(frame.index == 2);
    frame = timeline.sample(start + 400, Clip::Thinking, 0, 60);
    assert(frame.clip == Clip::Thinking && frame.index == 0);
    frame = timeline.sample(start + 450, Clip::Thinking, 1, 60);
    assert(frame.clip == Clip::Dunk && frame.index == 0);
    frame = timeline.sample(start + 450 + 46 * FrameMs, Clip::Idle, 1, 48);
    assert(frame.clip == Clip::Dunk && frame.index == 46);
    frame = timeline.sample(start + 450 + 47 * FrameMs, Clip::Idle, 1, 48);
    assert(frame.clip == Clip::Idle && frame.index == 0);
    assert(timeline.sample(start + 8000, Clip::Speaking, 1, 48).clip == Clip::Speaking);
    assert(timeline.sample(start + 8100, Clip::Still, 1, 1).clip == Clip::Still);

    const uint16_t pale = (29u << 11) | (59u << 5) | 29u;
    const uint16_t orange = (31u << 11) | (30u << 5);
    assert(thinkingPixel(44, 180, pale) == 0xffff);
    assert(thinkingPixel(272, 180, pale) == 0xffff);
    assert(thinkingPixel(60, 316, pale) == 0xffff);
    assert(thinkingPixel(44, 20, orange) == orange);
    assert(thinkingPixel(44, 20, 0) == 0);
    assert(thinkingPixel(160, 180, pale) == pale);
}
