/*  What the audio threads use of AudioDiagnostics: records go through the queue whole, in order and
    from several threads at once; when it's full they're counted as lost and it carries on once
    there's room; and a late callback is told from one after an overrun.
*/

#include "../../Source/AudioDiagnosticsCore.h"
#include <cstdio>
#include <memory>
#include <thread>
#include <vector>

using namespace Curve::Diagnostics;

static int failures = 0;

static void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

static Record make (std::uint32_t thread, std::uint32_t n)
{
    Record r;
    r.a = thread;
    r.b = n;
    r.c = n * 7 + thread;
    r.ticks = (std::int64_t) n * 3;
    return r;
}

static void testFull()
{
    RecordQueue<16> queue;
    Record r;
    check ("an empty queue has nothing to read", ! queue.pop (r));

    int pushed = 0;
    for (std::uint32_t i = 0; i < 40; ++i)
        pushed += queue.push (make (0, i)) ? 1 : 0;

    check ("a full queue takes no more", pushed == 16);
    check ("and counts those lost", queue.takeNumLost() == 24 && queue.takeNumLost() == 0);

    bool inOrder = true;
    for (std::uint32_t i = 0; i < 16; ++i)
        inOrder = queue.pop (r) && r.b == i && inOrder;

    check ("those it has are kept, in order", inOrder && ! queue.pop (r));

    // The log used to stop here, after more events than it had room for
    bool carriesOn = true;
    for (std::uint32_t i = 0; i < 100; ++i)
        carriesOn = queue.push (make (0, i)) && queue.pop (r) && r.b == i && carriesOn;

    check ("once emptied, it carries on at once", carriesOn);
}

static void testThreads()
{
    constexpr std::uint32_t numThreads = 4, numEach = 50000;
    auto queue = std::make_unique<RecordQueue<256>>();
    std::atomic<std::uint32_t> running { numThreads }, pushed { 0 };
    std::vector<std::thread> threads;

    for (std::uint32_t t = 0; t < numThreads; ++t)
        threads.emplace_back ([&, t]
        {
            std::uint32_t count = 0;
            for (std::uint32_t i = 0; i < numEach; ++i)
                count += queue->push (make (t, i)) ? 1 : 0;

            pushed += count;
            --running;
        });

    std::uint32_t popped = 0;
    std::int64_t last[numThreads] = { -1, -1, -1, -1 };
    bool whole = true, inOrder = true;
    Record r;

    for (;;)
    {
        const auto done = running.load() == 0;

        if (queue->pop (r))
        {
            ++popped;
            whole = whole && r.a < numThreads && r.c == r.b * 7 + r.a && r.ticks == (std::int64_t) r.b * 3;

            if (r.a < numThreads)
            {
                inOrder = inOrder && (std::int64_t) r.b > last[r.a];
                last[r.a] = r.b;
            }
        }
        else if (done)
        {
            break;
        }
    }

    for (auto& t : threads)
        t.join();

    check ("from several threads, each record is whole", whole);
    check ("and each thread's are in order", inOrder);
    check ("every one is read or counted as lost", popped == pushed && popped + queue->takeNumLost() == numThreads * numEach);
}

static void testLate()
{
    constexpr double block = 2666.7;
    check ("a callback on time isn't late", judgeStart (block, block, 500.0) == Start::onTime);
    check ("nor one a little late", judgeStart (block * 1.5, block, 500.0) == Start::onTime);
    check ("one a whole block late is", judgeStart (block * 2.0, block, 500.0) == Start::late);
    check ("but not after one that overran, which is counted already", judgeStart (block * 2.0, block, block * 1.6) == Start::onTime);
    check ("after one that nearly did, it's Curve's doing", judgeStart (block * 2.0, block, block * 0.97) == Start::afterNearOverrun);
    check ("which is no trouble if the next is on time", judgeStart (block, block, block * 0.97) == Start::onTime);
    check ("nor for a fraction of a ms, with very short blocks", judgeStart (600.0, 333.0, 100.0) == Start::onTime);
    check ("nor with no block length", judgeStart (5000.0, 0.0, 0.0) == Start::onTime);
}

int main()
{
    testFull();
    testThreads();
    testLate();

    if (failures > 0)
    {
        std::printf ("%d audio diagnostics checks failed\n", failures);
        return 1;
    }

    std::printf ("All audio diagnostics tests passed\n");
    return 0;
}
