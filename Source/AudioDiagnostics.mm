/*
==============================================================================
   Copyright (c) Thomas Derham

   You may also use this code under the terms of the AGPLv3:
   https://www.gnu.org/licenses/agpl-3.0.en.html

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/

#import <Foundation/Foundation.h>
#include <mach/mach.h>
#include <sys/resource.h>
#include <time.h>

#include "AudioDiagnostics.h"
#include <algorithm>
#include <array>
#include <cstdarg>
#include <cstdio>

juce::PropertiesFile* getUserSettings();

using namespace Curve::Diagnostics;

namespace
{
    constexpr const char* untilKey = "audioDiagnosticsUntil";  // ms since 1970, 0 for off
    constexpr juce::int64 recordForMs = 24 * 60 * 60 * 1000;
    constexpr juce::int64 maxFileBytes = 10 * 1024 * 1024;     // then it's kept as the older one, and a new one started
    constexpr int maxEventsPerSecond = 5;                      // of a kind, written one by one; the rest are only counted
    constexpr int maxNodesPerOverrun = 8;

    constexpr const char* howToRead =
        "How to read this log:\n"
        "  OVERRUN        Curve's callback took longer than its block lasts, so there was a click or gap. The nodes that\n"
        "                 took longest that time are under it. Much less CPU time than time taken, while the preset's on\n"
        "                 one core, means it was waiting or interrupted rather than busy. \"Nearly\" is a block that\n"
        "                 left macOS and the driver too little time, so the next one was missed.\n"
        "  LATE CALLBACK  macOS or the device's driver called Curve late, though Curve had finished the last block in time.\n"
        "  LOOPBACK       Audio from other apps arrived too late (ran dry) or too fast (dropped). While Curve overruns it\n"
        "                 drops too, as Curve isn't there to take it: look at the overruns first.\n"
        "  OUTPUT GUARD   After an interruption Curve's output is held to about as loud as before for some seconds, and\n"
        "                 muted for a moment if it stays much louder, as feedback would. Also muted if it's extremely loud.\n"
        "  SETUP          The device, latency and preset, whenever they change.\n"
        "  10 s / 1 s     Figures for that time. Loads are fractions of a block: a chain at 100% has no time left.\n"
        "  If there's a click and none of these at that time, Curve kept up: look at the plug-ins' own output, the device,\n"
        "  its cables and clock, and other apps.\n";

    juce::uint64 threadCpuNs() noexcept   { return clock_gettime_nsec_np (CLOCK_THREAD_CPUTIME_ID); }

    double ticksToUs (juce::int64 ticks) noexcept
    {
        return juce::Time::highResolutionTicksToSeconds (ticks) * 1.0e6;
    }

    juce::uint32 toUint (double value) noexcept
    {
        return (juce::uint32) juce::jlimit (0.0, 4.0e9, value);
    }

    void keepHighest (std::atomic<juce::uint32>& highest, juce::uint32 value) noexcept
    {
        auto current = highest.load (std::memory_order_relaxed);
        while (value > current && ! highest.compare_exchange_weak (current, value, std::memory_order_relaxed)) {}
    }

    void keepLowest (std::atomic<juce::uint32>& lowest, juce::uint32 value) noexcept
    {
        auto current = lowest.load (std::memory_order_relaxed);
        while (value < current && ! lowest.compare_exchange_weak (current, value, std::memory_order_relaxed)) {}
    }

    const char* describeThermalState()
    {
        switch ([[NSProcessInfo processInfo] thermalState])
        {
            case NSProcessInfoThermalStateNominal:  return "normal";
            case NSProcessInfoThermalStateFair:     return "fair";
            case NSProcessInfoThermalStateSerious:  return "serious (macOS slows the Mac down)";
            case NSProcessInfoThermalStateCritical: return "critical (macOS slows the Mac down)";
        }

        return "unknown";
    }

    /** How busy the whole Mac and Curve have been since it was last asked. */
    struct CpuUse
    {
        juce::String describe()
        {
            juce::String text;

            host_cpu_load_info_data_t info {};
            mach_msg_type_number_t count = HOST_CPU_LOAD_INFO_COUNT;
            const auto host = mach_host_self();

            if (host_statistics (host, HOST_CPU_LOAD_INFO, (host_info_t) &info, &count) == KERN_SUCCESS)
            {
                juce::uint64 all = 0;

                for (int i = 0; i < CPU_STATE_MAX; ++i)
                    all += info.cpu_ticks[i] - last.cpu_ticks[i];   // 32 bits, which wrap as they should

                const juce::uint64 idle = info.cpu_ticks[CPU_STATE_IDLE] - last.cpu_ticks[CPU_STATE_IDLE];

                if (hasLast && all > 0)
                    text << "Mac's CPU " << juce::roundToInt (100.0 * (double) (all - idle) / (double) all) << "% busy";

                last = info;
            }

            mach_port_deallocate (mach_task_self(), host);

            rusage usage {};
            getrusage (RUSAGE_SELF, &usage);
            const auto cpu = (double) (usage.ru_utime.tv_sec + usage.ru_stime.tv_sec)
                           + 1.0e-6 * (double) (usage.ru_utime.tv_usec + usage.ru_stime.tv_usec);
            const auto now = juce::Time::getMillisecondCounterHiRes() * 0.001;

            if (hasLast && now > lastTime)
                text << ", Curve " << juce::roundToInt (100.0 * (cpu - lastCpu) / (now - lastTime)) << "% of a core";

            lastCpu = cpu;
            lastTime = now;
            hasLast = true;
            return text;
        }

        host_cpu_load_info_data_t last {};
        double lastCpu = 0.0, lastTime = 0.0;
        bool hasLast = false;
    };
}

//==============================================================================
struct AudioDiagnostics::Impl final
{
    //==============================================================================
    // What the audio threads write

    RecordQueue<4096> queue;

    std::atomic<juce::uint32> blocks { 0 }, overruns { 0 }, lateCallbacks { 0 }, longestUs { 0 }, longestGapUs { 0 };
    std::atomic<juce::uint64> totalUs { 0 }, totalBlockUs { 0 };
    std::atomic<juce::uint32> underruns { 0 }, drops { 0 }, lowestLevel { noLevel }, highestLevel { 0 };
    std::atomic<juce::uint32> deliveries { 0 }, emptyDeliveries { 0 }, longestDeliveryGapUs { 0 }, deliverySize { 0 };
    std::atomic<juce::uint32> tapPeak { 0 };     // in millionths of full scale
    std::atomic<juce::int64> lastDeliveryTicks { 0 };
    std::atomic<bool> timingRestarted { true };

    static constexpr juce::uint32 noLevel = 0xffffffff;

    // The audio thread's alone
    juce::int64 lastStartTicks = 0, lastNodesTicks = 0;
    double lastBlockUs = 0.0, lastDurationUs = 0.0;
    std::array<juce::AudioProcessorGraph::NodeTiming, 512> timings;

    //==============================================================================
    Callback begin (int numSamples, double sampleRate) noexcept
    {
        Callback c;
        c.startTicks = juce::Time::getHighResolutionTicks();
        c.startCpuNs = threadCpuNs();
        c.numSamples = numSamples;
        c.blockUs = sampleRate > 0.0 ? 1.0e6 * numSamples / sampleRate : 0.0;

        if (timingRestarted.exchange (false, std::memory_order_relaxed))
            lastStartTicks = 0;

        if (lastStartTicks != 0)
        {
            const auto gap = ticksToUs (c.startTicks - lastStartTicks);
            // Of the two blocks, as a device's blocks can differ in size
            const auto blockUs = juce::jmax (lastBlockUs, c.blockUs);
            keepHighest (longestGapUs, toUint (gap));

            if (const auto start = judgeStart (gap, blockUs, lastDurationUs); start != Start::onTime)
            {
                const auto late = start == Start::late;
                (late ? lateCallbacks : overruns).fetch_add (1, std::memory_order_relaxed);
                Record r;
                r.event = late ? Event::lateCallback : Event::nearOverrun;
                r.a = toUint (late ? gap : lastDurationUs);
                r.b = toUint (blockUs);
                r.c = toUint (late ? lastDurationUs : gap);
                r.ticks = c.startTicks;
                queue.push (r);
            }
        }

        lastStartTicks = c.startTicks;
        lastBlockUs = c.blockUs;
        return c;
    }

    void end (const Callback& c, const juce::AudioProcessorGraph* preset, const juce::AudioProcessorGraph* master) noexcept
    {
        const auto endTicks = juce::Time::getHighResolutionTicks();
        const auto durationUs = ticksToUs (endTicks - c.startTicks);
        lastDurationUs = durationUs;

        blocks.fetch_add (1, std::memory_order_relaxed);
        totalUs.fetch_add (toUint (durationUs), std::memory_order_relaxed);
        totalBlockUs.fetch_add (toUint (c.blockUs), std::memory_order_relaxed);
        keepHighest (longestUs, toUint (durationUs));

        if (c.blockUs <= 0.0 || durationUs <= c.blockUs)
            return;

        overruns.fetch_add (1, std::memory_order_relaxed);

        Record r;
        r.event = Event::overrun;
        r.a = toUint (durationUs);
        r.b = toUint (c.blockUs);
        r.c = toUint ((double) (threadCpuNs() - c.startCpuNs) * 0.001);
        r.d = (juce::uint32) juce::jmax (0, c.numSamples);
        r.ticks = endTicks;

        // What took the time, twice a second at most: while every block overruns, they're alike
        r.hasNodes = lastNodesTicks == 0 || ticksToUs (endTicks - lastNodesTicks) > 500000.0;

        if (queue.push (r) && r.hasNodes)
        {
            lastNodesTicks = endTicks;
            pushLongestNodes (c, preset, master);
        }
    }

    void pushLongestNodes (const Callback& c, const juce::AudioProcessorGraph* preset, const juce::AudioProcessorGraph* master) noexcept
    {
        const auto size = (int) timings.size();
        const auto numPreset = preset != nullptr ? preset->getLastBlockTimings (timings.data(), size) : 0;
        const auto num = numPreset + (master != nullptr ? master->getLastBlockTimings (timings.data() + numPreset, size - numPreset) : 0);

        std::array<int, maxNodesPerOverrun> longest;
        int numLongest = 0;

        const auto taken = [this] (int i) { return timings[(size_t) i].endTicks - timings[(size_t) i].startTicks; };

        // Those rendered in this callback, the longest first
        for (int i = 0; i < num; ++i)
        {
            if (timings[(size_t) i].startTicks < c.startTicks)
                continue;

            int place = numLongest;
            while (place > 0 && taken (i) > taken (longest[(size_t) place - 1]))
                --place;

            if (place >= maxNodesPerOverrun)
                continue;

            numLongest = juce::jmin (numLongest + 1, maxNodesPerOverrun);
            for (int j = numLongest - 1; j > place; --j)
                longest[(size_t) j] = longest[(size_t) j - 1];

            longest[(size_t) place] = i;
        }

        // The threads numbered as they come up, this one 0
        std::array<juce::Thread::ThreadID, 8> threads { juce::Thread::getCurrentThreadId() };
        int numThreads = 1;

        for (int j = 0; j < numLongest; ++j)
        {
            const auto& timing = timings[(size_t) longest[(size_t) j]];
            int thread = 0;
            while (thread < numThreads && threads[(size_t) thread] != timing.threadID)
                ++thread;

            if (thread == numThreads && numThreads < (int) threads.size())
                threads[(size_t) numThreads++] = timing.threadID;

            Record r;
            r.event = Event::nodeTiming;
            r.graph = longest[(size_t) j] < numPreset ? 0 : 1;
            r.thread = (std::uint8_t) thread;
            r.a = timing.nodeID.uid;
            r.b = toUint (ticksToUs (timing.endTicks - timing.startTicks));
            r.c = toUint (ticksToUs (timing.startTicks - c.startTicks));
            r.ticks = timing.endTicks;
            queue.push (r);
        }
    }

    void pushFifo (Event event, std::atomic<juce::uint32>& counter, int a, int b, int c) noexcept
    {
        counter.fetch_add (1, std::memory_order_relaxed);
        Record r;
        r.event = event;
        r.a = (juce::uint32) juce::jmax (0, a);
        r.b = (juce::uint32) juce::jmax (0, b);
        r.c = (juce::uint32) juce::jmax (0, c);
        r.ticks = juce::Time::getHighResolutionTicks();
        queue.push (r);
    }

    void tapDelivery (int numSamples) noexcept
    {
        const auto now = juce::Time::getHighResolutionTicks();
        const auto last = lastDeliveryTicks.exchange (now, std::memory_order_relaxed);
        const auto gap = last != 0 ? ticksToUs (now - last) : 0.0;

        // Longer, and the tap was stopped, which is logged where it's done
        if (gap < 5.0e6)
            keepHighest (longestDeliveryGapUs, toUint (gap));

        deliveries.fetch_add (1, std::memory_order_relaxed);
        deliverySize.store ((juce::uint32) juce::jmax (0, numSamples), std::memory_order_relaxed);
    }

    void outputGuard (int event, double level, double before) noexcept
    {
        Record r;
        r.event = Event::outputGuard;
        r.a = (juce::uint32) event;
        r.b = toUint ((level + 200.0) * 100.0);
        r.c = toUint ((before + 200.0) * 100.0);
        r.ticks = juce::Time::getHighResolutionTicks();
        queue.push (r);
    }

    void tapLevel (float peak) noexcept
    {
        keepHighest (tapPeak, toUint (juce::jlimit (0.0, 1000.0, (double) peak) * 1.0e6));
    }

    //==============================================================================
    // The message thread's

    Sources sources;
    std::unique_ptr<juce::TimedCallback> timer;     // gone before JUCE is, as this never is

    /** Counts since the last line of figures. */
    struct Figures
    {
        juce::uint32 blocks = 0, overruns = 0, late = 0, longestUs = 0, longestGapUs = 0;
        juce::uint64 totalUs = 0, totalBlockUs = 0;
        juce::uint32 underruns = 0, drops = 0, lowest = noLevel, highest = 0;
        juce::uint32 deliveries = 0, empty = 0, longestDeliveryGapUs = 0, tapPeak = 0;
        juce::uint32 lost = 0, notListed = 0;
        int deviceDropouts = 0, ms = 0;

        bool isTrouble() const   { return overruns + late + underruns + drops + lost > 0 || deviceDropouts > 0; }
    };

    Figures figures;
    CpuUse cpuUse;
    juce::String lastSetup;
    juce::String lastThermalState;
    juce::uint32 lastTick = 0, lastSecond = 0, lastLoadLine = 0;
    int ticksUntilSetup = 0, lastDeviceDropouts = -1;
    std::array<int, 8> eventsListed {};     // this second, of each kind
    bool listingOverrun = false, wasPlaying = false;
    juce::int64 until = 0;

    void start (juce::int64 untilMs)
    {
        until = untilMs;

        if (recording.load())
            return;

        // What was left from the last time it was on
        Record r;
        while (queue.pop (r)) {}
        queue.takeNumLost();
        takeCounts();
        figures = {};
        cpuUse = {};
        cpuUse.describe();
        lastSetup = {};
        lastThermalState = {};
        lastDeviceDropouts = -1;
        ticksUntilSetup = 0;
        eventsListed = {};
        listingOverrun = wasPlaying = false;
        lastTick = lastSecond = juce::Time::getMillisecondCounter();
        lastLoadLine = 0;
        lastDeliveryTicks.store (0);
        timingRestarted.store (true);

        openFile();
        recording.store (true);

        if (timer == nullptr)
            timer = std::make_unique<juce::TimedCallback> ([this] { tick(); });

        timer->startTimer (250);
    }

    void stop (const char* why)
    {
        if (! recording.exchange (false))
            return;

        timer->stopTimer();
        drain();
        takeCounts();
        figures.ms += (int) (juce::Time::getMillisecondCounter() - lastSecond);
        writeFigures();
        write (juce::String ("Recording stopped: ") + why);

        const juce::ScopedLock sl (fileLock);
        closeFile();
    }

    void tick()
    {
        const auto now = juce::Time::getMillisecondCounter();

        // Not itself a click, but it's when plug-in windows freeze, and presets load
        if (now - lastTick > 1000)
            write ("MAIN THREAD  Curve's windows were held up for " + juce::String (now - lastTick - 250) + " ms");

        lastTick = now;
        drain();

        if (--ticksUntilSetup < 0)
        {
            ticksUntilSetup = 7;    // every 2 s
            writeSetupIfChanged();
        }

        if (now - lastSecond >= 1000)
        {
            // More than a second, if the main thread was held up
            figures.ms += (int) (now - lastSecond);
            lastSecond = now;
            eventsListed = {};
            takeCounts();

            if (figures.isTrouble() || figures.ms >= 10000)
                writeFigures();
        }

        flush();

        if (juce::Time::currentTimeMillis() >= until)
        {
            if (auto* settings = getUserSettings())
            {
                settings->setValue (untilKey, "0");
                settings->saveIfNeeded();
            }

            stop ("it had been on for a day");
        }
    }

    void takeCounts()
    {
        const auto take = [] (auto& counter) { return counter.exchange (0, std::memory_order_relaxed); };
        auto& f = figures;

        f.blocks += take (blocks);
        f.overruns += take (overruns);
        f.late += take (lateCallbacks);
        f.longestUs = juce::jmax (f.longestUs, take (longestUs));
        f.longestGapUs = juce::jmax (f.longestGapUs, take (longestGapUs));
        f.totalUs += take (totalUs);
        f.totalBlockUs += take (totalBlockUs);
        f.underruns += take (underruns);
        f.drops += take (drops);
        f.lowest = juce::jmin (f.lowest, lowestLevel.exchange (noLevel, std::memory_order_relaxed));
        f.highest = juce::jmax (f.highest, take (highestLevel));
        f.deliveries += take (deliveries);
        f.empty += take (emptyDeliveries);
        f.longestDeliveryGapUs = juce::jmax (f.longestDeliveryGapUs, take (longestDeliveryGapUs));
        f.tapPeak = juce::jmax (f.tapPeak, take (tapPeak));
        f.lost += queue.takeNumLost();

        if (sources.getDeviceDropouts != nullptr)
        {
            // It starts again from 0 with the device
            const auto dropouts = sources.getDeviceDropouts();

            if (dropouts > 0 && lastDeviceDropouts >= 0)
                f.deviceDropouts += dropouts >= lastDeviceDropouts ? dropouts - lastDeviceDropouts : dropouts;

            lastDeviceDropouts = dropouts;
        }
    }

    static juce::String ms (double us)   { return juce::String (us * 0.001, 2) + " ms"; }

    void writeFigures()
    {
        const auto f = std::exchange (figures, {});
        const auto playing = f.blocks > 0;

        if (playing != std::exchange (wasPlaying, playing))
            write (playing ? "Audio is running" : "Audio isn't running");

        if (const juce::String thermal (describeThermalState()); thermal != lastThermalState)
        {
            lastThermalState = thermal;
            write ("Thermal state: " + thermal + ([[NSProcessInfo processInfo] isLowPowerModeEnabled] ? ", Low Power Mode on" : ""));
        }

        if (! playing && ! f.isTrouble() && f.deliveries == 0)
            return;

        juce::String line;
        line << juce::String (f.ms * 0.001, 1) << " s  ";

        if (playing)
            line << (int) f.blocks << " blocks, taking " << juce::String (100.0 * (double) f.totalUs / (double) juce::jmax ((juce::uint64) 1, f.totalBlockUs), 1)
                 << "% of their time, longest " << ms (f.longestUs) << ", longest between starts " << ms (f.longestGapUs) << ". ";

        line << "Overruns " << (int) f.overruns << ", late callbacks " << (int) f.late;

        if (lastDeviceDropouts >= 0)
            line << ", dropouts macOS counted " << f.deviceDropouts;

        if (f.deliveries > 0 || f.underruns > 0 || f.drops > 0)
        {
            line << ". Loopback: ran dry " << (int) f.underruns << ", dropped " << (int) f.drops << ", "
                 << (int) f.deliveries << " deliveries of " << (int) deliverySize.load (std::memory_order_relaxed)
                 << " samples, longest apart " << ms (f.longestDeliveryGapUs);

            if (f.lowest != noLevel)
                line << ", buffered " << (int) f.lowest << " to " << (int) f.highest << " samples";

            if (f.deliveries > 0)
                line << ", peak " << juce::Decibels::toString (juce::Decibels::gainToDecibels (f.tapPeak * 1.0e-6));

            if (f.empty > 0)
                line << ", " << (int) f.empty << " empty";
        }

        if (const auto cpu = cpuUse.describe(); cpu.isNotEmpty())
            line << ". " << cpu;

        if (f.notListed > 0)
            line << ". " << (int) f.notListed << " more events not listed";

        if (f.lost > 0)
            line << ". " << (int) f.lost << " events lost";

        write (line);

        // With trouble every second, every few seconds is enough
        const auto now = juce::Time::getMillisecondCounter();

        if (playing && sources.describeLoad != nullptr && (lastLoadLine == 0 || now - lastLoadLine >= 4000))
        {
            lastLoadLine = now;

            if (const auto load = sources.describeLoad(); load.isNotEmpty())
                write ("      " + load);
        }
    }

    void writeSetupIfChanged()
    {
        if (sources.describeSetup == nullptr)
            return;

        if (auto setup = sources.describeSetup(); setup != lastSetup)
        {
            const auto changes = describeChanges (lastSetup, setup);
            lastSetup = std::move (setup);

            {
                const juce::ScopedLock sl (fileLock);
                setupForNewFile = lastSetup;
            }

            write (changes.isNotEmpty() ? "SETUP changed, now:\n" + changes : "SETUP\n" + lastSetup);
        }
    }

    /** The lines that are new or different, and those gone, e.g. the one for an effect switched on.
        Empty if it's better written whole: at first, and when much of it changed, e.g. the preset. */
    static juce::String describeChanges (const juce::String& before, const juce::String& after)
    {
        const auto was = juce::StringArray::fromLines (before), is = juce::StringArray::fromLines (after);
        juce::StringArray changes;

        for (const auto& line : is)
            if (! was.contains (line))
                changes.add (line);

        // A line gone that another has taken the place of, e.g. the same node's, isn't listed
        const auto subject = [] (const juce::String& line) { return line.trim().upToFirstOccurrenceOf (" ", false, false); };

        for (const auto& line : was)
            if (! is.contains (line) && std::none_of (changes.begin(), changes.end(), [&] (const auto& c) { return subject (c) == subject (line); }))
                changes.add (line + "  (gone)");

        return before.isEmpty() || changes.size() * 2 > is.size() ? juce::String() : changes.joinIntoString ("\n");
    }

    void drain()
    {
        Record r;
        const auto nowTicks = juce::Time::getHighResolutionTicks();
        const auto now = juce::Time::getCurrentTime();

        while (queue.pop (r))
        {
            // Its nodes are listed, or not, with the overrun
            if (r.event != Event::nodeTiming)
            {
                // One with its nodes always is: they're what's needed, and there are few
                auto& numListed = eventsListed[(size_t) r.event];
                const auto listed = r.hasNodes || numListed < maxEventsPerSecond;
                listingOverrun = listed && r.event == Event::overrun;

                if (! listed)
                {
                    ++figures.notListed;
                    continue;
                }

                ++numListed;
            }
            else if (! listingOverrun)
            {
                continue;
            }

            write (describe (r), now - juce::RelativeTime (juce::Time::highResolutionTicksToSeconds (nowTicks - r.ticks)));
        }
    }

    juce::String describe (const Record& r) const
    {
        juce::String text;

        switch (r.event)
        {
            case Event::overrun:
                text << "OVERRUN  " << ms (r.a) << " for a block of " << ms (r.b) << " (" << (int) r.d << " samples), with "
                     << ms (r.c) << " of CPU time on the audio thread";
                break;

            case Event::nearOverrun:
                text << "OVERRUN, nearly  " << ms (r.a) << " for a block of " << ms (r.b) << ", and the next one started "
                     << ms (r.c) << " after it";
                break;

            case Event::nodeTiming:
                text << "      " << ms (r.b) << "  "
                     << (sources.describeNode != nullptr ? sources.describeNode (r.graph, r.a) : "node " + juce::String (r.a))
                     << (r.graph == 1 ? " (master)" : "") << ", from " << ms (r.c)
                     << (r.thread == 0 ? juce::String (", audio thread") : ", worker " + juce::String ((int) r.thread));
                break;

            case Event::lateCallback:
                text << "LATE CALLBACK  " << ms (r.a) << " after the last, which took " << ms (r.c) << ", for a block of " << ms (r.b);
                break;

            case Event::fifoUnderrun:
                text << "LOOPBACK ran dry: " << (int) r.a << " samples needed, " << (int) r.b << " there";
                break;

            case Event::fifoDrop:
                text << "LOOPBACK dropped " << (int) r.c << " samples: " << (int) r.a << " buffered, at most " << (int) r.b;
                break;

            case Event::outputGuard:
            {
                const auto level = juce::String (r.b * 0.01 - 200.0, 1) + " dBFS", before = juce::String (r.c * 0.01 - 200.0, 1) + " dBFS";

                if (r.a == 1)
                    text << "OUTPUT GUARD watching, as the audio was interrupted: taken as " << before << " before";
                else if (r.a == 2)
                    text << "OUTPUT GUARD muted the output: " << level << ", against " << before << " before";
                else
                    text << "OUTPUT GUARD finished";

                break;
            }
        }

        return text;
    }

    //==============================================================================
    // The file, written from any thread but the audio ones

    juce::CriticalSection fileLock;
    std::FILE* file = nullptr;
    juce::int64 fileBytes = 0;

    void openFile()
    {
        const juce::ScopedLock sl (fileLock);
        const auto log = getLogFile();
        log.getParentDirectory().createDirectory();
        file = std::fopen (log.getFullPathName().toRawUTF8(), "a");
        fileBytes = log.getSize();
        writeHeader();
    }

    void closeFile()
    {
        if (file != nullptr)
            std::fclose (file);

        file = nullptr;
        fileBytes = 0;
    }

    void writeHeader()
    {
        juce::String text;
        text << "\n=== Curve audio diagnostics, " << juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M:%S") << " ===\n"
             << "Curve " << ProjectInfo::versionString << ", macOS "
             << juce::String::fromUTF8 ([[[NSProcessInfo processInfo] operatingSystemVersionString] UTF8String])
             << ", " << juce::SystemStats::getDeviceDescription() << " (" << juce::SystemStats::getCpuModel() << ", "
             << juce::SystemStats::getNumPhysicalCpus() << " cores, "
             << juce::roundToInt (juce::SystemStats::getMemorySizeInMegabytes() / 1024.0) << " GB)\n"
             << howToRead;
        put (text);
    }

    void put (const juce::String& text)
    {
        if (file == nullptr)
            return;

        const auto* utf8 = text.toRawUTF8();
        const auto size = std::strlen (utf8);
        std::fwrite (utf8, 1, size, file);
        fileBytes += (juce::int64) size;
    }

    void write (const juce::String& text, juce::Time when = juce::Time::getCurrentTime())
    {
        const juce::ScopedLock sl (fileLock);

        // Stopped meanwhile, by another thread
        if (file == nullptr)
            return;

        if (fileBytes > maxFileBytes)
        {
            closeFile();
            const auto log = getLogFile();
            log.moveFileTo (log.getSiblingFile (log.getFileNameWithoutExtension() + " (older).log"));
            file = std::fopen (log.getFullPathName().toRawUTF8(), "a");
            fileBytes = 0;
            writeHeader();

            if (setupForNewFile.isNotEmpty())
                put ("SETUP\n" + setupForNewFile + "\n");
        }

        const auto line = when.formatted ("%m-%d %H:%M:%S.") + juce::String (when.getMilliseconds()).paddedLeft ('0', 3) + "  " + text + "\n";

        put (line);
    }

    juce::String setupForNewFile;   // With fileLock

    void flush()
    {
        const juce::ScopedLock sl (fileLock);

        if (file != nullptr)
            std::fflush (file);
    }
};

//==============================================================================
AudioDiagnostics::AudioDiagnostics() : impl (std::make_unique<Impl>()) {}

AudioDiagnostics& AudioDiagnostics::getInstance()
{
    static auto* instance = new AudioDiagnostics();
    return *instance;
}

juce::File AudioDiagnostics::getLogFile()
{
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory)
               .getChildFile ("Library/Logs/Curve/Audio Diagnostics.log");
}

void AudioDiagnostics::startFromSettings()
{
    if (auto* settings = getUserSettings())
        if (const auto until = settings->getValue (untilKey).getLargeIntValue(); until > juce::Time::currentTimeMillis())
            impl->start (juce::jmin (until, juce::Time::currentTimeMillis() + recordForMs));
}

void AudioDiagnostics::setRecording (bool shouldRecord)
{
    const auto until = shouldRecord ? juce::Time::currentTimeMillis() + recordForMs : 0;

    if (auto* settings = getUserSettings())
    {
        settings->setValue (untilKey, juce::String (until));
        settings->saveIfNeeded();
    }

    if (shouldRecord)
        impl->start (until);
    else
        impl->stop ("turned off in Preferences");
}

void AudioDiagnostics::shutdown()
{
    impl->stop ("Curve quit");
    impl->timer = nullptr;
    impl->sources = {};
}

void AudioDiagnostics::setSources (Sources s)   { impl->sources = std::move (s); }

void AudioDiagnostics::log (const char* format, ...)
{
    char text[512];
    va_list args;
    va_start (args, format);
    std::vsnprintf (text, sizeof (text), format, args);
    va_end (args);

    impl->write (juce::String::fromUTF8 (text));
    impl->flush();
}

AudioDiagnostics::Callback AudioDiagnostics::begin (int numSamples, double sampleRate) noexcept { return impl->begin (numSamples, sampleRate); }
void AudioDiagnostics::end (const Callback& c, const juce::AudioProcessorGraph* preset, const juce::AudioProcessorGraph* master) noexcept { impl->end (c, preset, master); }
void AudioDiagnostics::restartTiming() noexcept                             { impl->timingRestarted.store (true, std::memory_order_relaxed); }
void AudioDiagnostics::fifoUnderrun (int needed, int ready) noexcept        { impl->pushFifo (Event::fifoUnderrun, impl->underruns, needed, ready, 0); }
void AudioDiagnostics::fifoDrop (int ready, int most, int dropped) noexcept { impl->pushFifo (Event::fifoDrop, impl->drops, ready, most, dropped); }
void AudioDiagnostics::tapDelivery (int numSamples) noexcept                { impl->tapDelivery (numSamples); }
void AudioDiagnostics::tapLevel (float peak) noexcept                       { impl->tapLevel (peak); }
void AudioDiagnostics::outputGuard (int event, double level, double before) noexcept { impl->outputGuard (event, level, before); }
void AudioDiagnostics::tapEmpty() noexcept                                  { impl->emptyDeliveries.fetch_add (1, std::memory_order_relaxed); }

void AudioDiagnostics::fifoLevel (int ready) noexcept
{
    const auto level = (juce::uint32) juce::jmax (0, ready);
    keepLowest (impl->lowestLevel, level);
    keepHighest (impl->highestLevel, level);
}
