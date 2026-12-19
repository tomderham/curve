// Tests for moving a node's connections to the plug-in replacing it, in Source/Plugins/NodeReplacement.h

#include "../../Source/Plugins/NodeReplacement.h"

#include <cstdio>

using namespace Curve::NodeReplacement;

static int failures = 0;

#define CHECK(condition) \
    do { if (! (condition)) { std::printf ("FAILED line %d: %s\n", __LINE__, #condition); ++failures; } } while (false)

static constexpr std::uint32_t in = 1, out = 2, oldNode = 3, newNode = 4, other = 5;

static bool has (const Result& r, Connection c)
{
    return std::find (r.connections.begin(), r.connections.end(), c) != r.connections.end();
}

static const Pins stereo { { 2 }, { 2 } };
static const Pins mono   { { 1 }, { 1 } };

static void testStereoToStereoKeepsEveryWire()
{
    const std::vector<Connection> all { { in, 0, oldNode, 0 }, { in, 1, oldNode, 1 },
                                        { oldNode, 0, out, 0 }, { oldNode, 1, out, 1 },
                                        { in, 0, out, 0 } };   // not the old node's
    const auto r = mapConnections (all, oldNode, newNode, stereo, stereo);

    CHECK (r.connections.size() == 4);
    CHECK (r.numDropped == 0);
    CHECK (has (r, { in, 0, newNode, 0 }));
    CHECK (has (r, { in, 1, newNode, 1 }));
    CHECK (has (r, { newNode, 0, out, 0 }));
    CHECK (has (r, { newNode, 1, out, 1 }));
}

static void testMonoInputFromOneSourceFeedsBothChannels()
{
    const auto r = mapConnections ({ { in, 0, oldNode, 0 } }, oldNode, newNode, mono, stereo);

    CHECK (r.connections.size() == 2);
    CHECK (has (r, { in, 0, newNode, 0 }));
    CHECK (has (r, { in, 0, newNode, 1 }));
}

static void testMonoInputFedFromAPairSplitsIt()
{
    // Left and right summed into the mono plug-in: the stereo one takes them a channel each
    const auto r = mapConnections ({ { in, 0, oldNode, 0 }, { in, 1, oldNode, 0 } }, oldNode, newNode, mono, stereo);

    CHECK (r.connections.size() == 2);
    CHECK (has (r, { in, 0, newNode, 0 }));
    CHECK (has (r, { in, 1, newNode, 1 }));
}

static void testMonoOutputToAPairSplitsIt()
{
    const auto r = mapConnections ({ { oldNode, 0, out, 0 }, { oldNode, 0, out, 1 } }, oldNode, newNode, mono, stereo);

    CHECK (r.connections.size() == 2);
    CHECK (has (r, { newNode, 0, out, 0 }));
    CHECK (has (r, { newNode, 1, out, 1 }));
}

static void testMonoOutputToOnePinTakesTheLeft()
{
    const auto r = mapConnections ({ { oldNode, 0, out, 0 } }, oldNode, newNode, mono, stereo);

    CHECK (r.connections.size() == 1);
    CHECK (has (r, { newNode, 0, out, 0 }));
}

static void testStereoOutputToMonoSendsItBothWays()
{
    const auto r = mapConnections ({ { oldNode, 0, out, 0 }, { oldNode, 1, out, 1 } }, oldNode, newNode, stereo, mono);

    CHECK (r.connections.size() == 2);
    CHECK (r.numDropped == 0);
    CHECK (has (r, { newNode, 0, out, 0 }));
    CHECK (has (r, { newNode, 0, out, 1 }));
}

static void testStereoInputToMonoKeepsTheLeft()
{
    const auto r = mapConnections ({ { in, 0, oldNode, 0 }, { in, 1, oldNode, 1 } }, oldNode, newNode, stereo, mono);

    CHECK (r.connections.size() == 1);
    CHECK (r.numDropped == 1);
    CHECK (has (r, { in, 0, newNode, 0 }));
}

static void testSidechainMovesByBus()
{
    // Main stereo plus a stereo sidechain; the new plug-in has a mono main bus, so its sidechain
    // starts at channel 1
    const Pins oldPins { { 2, 2 }, { 2 } }, newPins { { 1, 2 }, { 1 } };
    const auto r = mapConnections ({ { other, 0, oldNode, 2 }, { other, 1, oldNode, 3 } }, oldNode, newNode, oldPins, newPins);

    CHECK (r.connections.size() == 2);
    CHECK (has (r, { other, 0, newNode, 1 }));
    CHECK (has (r, { other, 1, newNode, 2 }));
}

static void testMissingOrDisabledBusDrops()
{
    const Pins oldPins { { 2, 2 }, { 2 } };
    const auto none = mapConnections ({ { other, 0, oldNode, 2 } }, oldNode, newNode, oldPins, stereo);
    CHECK (none.connections.empty());
    CHECK (none.numDropped == 1);

    const Pins off { { 2, 0 }, { 2 } };
    const auto disabled = mapConnections ({ { other, 0, oldNode, 2 } }, oldNode, newNode, oldPins, off);
    CHECK (disabled.connections.empty());
    CHECK (disabled.numDropped == 1);
}

static void testInstrumentToEffectLosesItsInputsOnly()
{
    const Pins instrument { {}, { 2 }, true, false };
    const auto r = mapConnections ({ { in, midiChannel, oldNode, midiChannel }, { oldNode, 0, out, 0 }, { oldNode, 1, out, 1 } },
                                   oldNode, newNode, instrument, stereo);

    CHECK (r.connections.size() == 2);
    CHECK (r.numDropped == 1);
    CHECK (has (r, { newNode, 0, out, 0 }));
}

static void testMidiKeptWhereTaken()
{
    const Pins instrument { {}, { 2 }, true, true };
    const auto r = mapConnections ({ { in, midiChannel, oldNode, midiChannel }, { oldNode, midiChannel, other, midiChannel } },
                                   oldNode, newNode, instrument, instrument);

    CHECK (r.connections.size() == 2);
    CHECK (has (r, { in, midiChannel, newNode, midiChannel }));
    CHECK (has (r, { newNode, midiChannel, other, midiChannel }));
}

static void testNoConnectionsIsNothing()
{
    const auto r = mapConnections ({ { in, 0, out, 0 } }, oldNode, newNode, stereo, stereo);
    CHECK (r.connections.empty());
    CHECK (r.numDropped == 0);
}

int main()
{
    testStereoToStereoKeepsEveryWire();
    testMonoInputFromOneSourceFeedsBothChannels();
    testMonoInputFedFromAPairSplitsIt();
    testMonoOutputToAPairSplitsIt();
    testMonoOutputToOnePinTakesTheLeft();
    testStereoOutputToMonoSendsItBothWays();
    testStereoInputToMonoKeepsTheLeft();
    testSidechainMovesByBus();
    testMissingOrDisabledBusDrops();
    testInstrumentToEffectLosesItsInputsOnly();
    testMidiKeptWhereTaken();
    testNoConnectionsIsNothing();

    std::printf (failures == 0 ? "All node replacement tests passed\n" : "%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
