#include "../components/XiaozhiApp/ChatkroxButton.hpp"
#include <cassert>
#include <cstdint>
#include <initializer_list>

using esp_brookesia::apps::ChatkroxButton;

static int drive(ChatkroxButton &key, uint32_t begin, uint32_t end,
                 bool down, bool visible = true)
{
    int count = 0;
    for (uint32_t t = begin; t < end; t += 10) {
        count += key.sample(t, down, visible);
    }
    return count;
}

int main()
{
    ChatkroxButton key;
    assert(drive(key, 0, 100, false) == 0);
    assert(drive(key, 100, 250, true) == 0);
    assert(drive(key, 250, 400, false) == 1);
    assert(drive(key, 400, 1200, false) == 0);
    // Contact bounce does not create a click.
    assert(drive(key, 1200, 1220, true) == 0);
    assert(drive(key, 1220, 1400, false) == 0);
    // Long hold is ignored on release.
    assert(drive(key, 1400, 2500, true) == 0);
    assert(drive(key, 2500, 2700, false) == 0);
    // A press started while hidden must not fire when the app opens.
    assert(drive(key, 2700, 2800, true, false) == 0);
    assert(drive(key, 2800, 2900, true) == 0);
    assert(drive(key, 2900, 3100, false) == 0);
    assert(drive(key, 3100, 3300, true) == 0);
    assert(drive(key, 3300, 3500, false) == 1);
    // Leaving the app cancels an in-progress short press.
    assert(drive(key, 3500, 3600, true) == 0);
    assert(drive(key, 3600, 3700, true, false) == 0);
    assert(drive(key, 3700, 3900, false) == 0);
    // Unsigned elapsed time must tolerate the 32-bit millisecond wrap.
    ChatkroxButton wrap;
    for (uint32_t i = 0; i < 100; i += 10)
        assert(!wrap.sample(UINT32_MAX - 200 + i, false, true));
    for (uint32_t i = 0; i < 200; i += 10)
        assert(!wrap.sample(UINT32_MAX - 100 + i, true, true));
    int clicks = 0;
    for (uint32_t i = 0; i < 100; i += 10)
        clicks += wrap.sample(99 + i, false, true);
    assert(clicks == 1);
    // Exact supported boundaries, including release before a 20ms sampler
    // would observe a debounced press level.
    for (uint32_t held : {40u, 800u, 810u}) {
        ChatkroxButton boundary;
        assert(drive(boundary, 0, 100, false) == 0);
        assert(drive(boundary, 100, 100 + held, true) == 0);
        assert(drive(boundary, 100 + held, 250 + held, false) ==
               (held <= 800 ? 1 : 0));
    }
}
