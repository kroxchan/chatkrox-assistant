#include "../components/XiaozhiApp/ChatkroxSessionPolicy.hpp"
#include <cassert>
#include <cstdio>

using esp_brookesia::apps::ChatkroxSessionPolicy;

int main()
{
    using P = ChatkroxSessionPolicy;
    assert(P::admitTts(true, true, true, false, true) == P::Tts::IdlePush);
    assert(P::admitTts(true, true, true, false, false) == P::Tts::IdlePush);
    assert(P::admitTts(false, true, true, false, true) == P::Tts::Reject);
    assert(P::admitTts(true, false, true, false, true) == P::Tts::Reject);
    assert(P::admitTts(true, true, false, true, true) == P::Tts::Reject);
    assert(P::admitTts(true, true, false, true, false) == P::Tts::Conversation);
    assert(P::admitTts(true, true, false, false, false) == P::Tts::Reject);
    assert(!P::resumeListening(true, true));
    assert(!P::resumeListening(false, false));
    assert(P::resumeListening(false, true));
    // Packets/text/stop from an aborted batch never join the next turn.
    assert(P::sameTurn(7, 7));
    assert(!P::sameTurn(7, 8));
    assert(!P::sameTurn(0, 8));
    esp_brookesia::apps::ChatkroxTtsStream stream;
    assert(stream.begin(true, true, true, false, true, 7));
    assert(stream.accepts(7)); // First audio arrives before controller processes start.
    const auto queued_stop = stream.token();
    stream.invalidate(); // BOOT abort.
    assert(!stream.accepts(7));
    assert(!stream.accepts(8)); // Next BOOT starts listening; old audio stays rejected.
    assert(!P::sameTurn(queued_stop, 8));
    assert(stream.begin(true, true, false, true, false, 8));
    assert(stream.accepts(8)); // Fresh server start accepts the next reply.
    assert(!stream.begin(true, true, false, true, true, 8)); // Busy reminder rejected.
    assert(!stream.accepts(8));
    stream.invalidate();
    assert(stream.begin(true, true, true, false, true, 9)); // A later reminder works.
    std::puts("Reminder/session policy passed");
}
