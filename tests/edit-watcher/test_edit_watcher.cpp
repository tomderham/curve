/*  What marks a preset as edited: the settings of Curve's own plug-ins compared with those saved,
    and controls moved in any other (see EditWatcher).

    Built against Curve's own GainNode.cpp (see run.sh), which also stands in for another plug-in.
*/

#include "../../Source/Plugins/GainNode.h"
#include "../../Source/Plugins/EditWatcher.h"
#include <cstdio>
#include <thread>

juce::AudioProcessorEditor* GainNode::createEditor() { return nullptr; }

namespace
{
int failures = 0;

void check (const char* what, bool ok)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FAILED", what);
    failures += ok ? 0 : 1;
}

void wait()   { juce::MessageManager::getInstance()->runDispatchLoopUntil (350); }

juce::String stateOf (juce::AudioProcessor& p)
{
    juce::MemoryBlock m;
    p.getStateInformation (m);
    return m.toBase64Encoding();
}

juce::String stateOf (const juce::String& xml)
{
    juce::MemoryBlock m;
    juce::AudioProcessor::copyXmlToBinary (*juce::parseXML (xml), m);
    return m.toBase64Encoding();
}

void moveByHand (InternalParameter& p, float value)
{
    p.beginChangeGesture();
    p.set (value);
    p.endChangeGesture();
}
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;

    {
        GainNode own, other;
        Curve::EditWatcher watcher;
        bool marked = false;
        int edits = 0;
        int asked = 0, otherAsked = 0;
        auto saved = stateOf (own);

        watcher.canCompare = [&] (juce::AudioProcessor& p) { return &p == &own; };
        watcher.differsFromSaved = [&] (juce::AudioProcessor& p)
        {
            ++(&p == &own ? asked : otherAsked);
            return stateOf (p) != saved;
        };
        watcher.isMarked = [&] { return marked; };
        watcher.onEdited = [&] { marked = true; ++edits; };
        watcher.watch ({ &own, &other });
        watcher.watch ({ &own, &other });   // again, as when another's added

        // As a preset is loaded or saved
        const auto settle = [&] { saved = stateOf (own); marked = false; edits = 0; asked = 0; watcher.reset(); };
        const auto expect = [&] (const char* what, bool edited)
        {
            wait();
            check (what, marked == edited && edits == (edited ? 1 : 0));
            settle();
        };

        expect ("Nothing changed", false);

        moveByHand (own.getGainParameter(), 1.2f);
        expect ("Gain turned by hand", true);

        own.getGainParameter().set (2.8f);
        expect ("A setting changed without a gesture", true);

        std::thread ([&] { own.getGainParameter().set (3.5f); }).join();
        expect ("Changed on another thread", true);

        moveByHand (own.getGainParameter(), 3.5f);
        expect ("Set to what it was", false);

        {
            juce::MemoryBlock m;
            own.getStateInformation (m);
            own.setStateInformation (m.getData(), (int) m.getSize());
        }
        expect ("Its saved settings loaded", false);

        moveByHand (own.getMuteParameter(), 1.0f);
        settle();
        expect ("Saved, or another preset loaded, before it was looked at", false);

        moveByHand (own.getMuteParameter(), 0.0f);
        watcher.lookNow();
        check ("Looked at now, before a reset that would lose it", marked && edits == 1);
        settle();
        watcher.lookNow();
        check ("Looked at now, with nothing changed", ! marked && edits == 0);

        for (int i = 0; i < 50; ++i)
            own.getGainParameter().set ((float) i * 0.1f);
        wait();
        for (int i = 0; i < 50; ++i)
            own.getGainParameter().set ((float) i * 0.2f);
        wait();
        check ("A sweep marks it once, and it isn't asked again while marked", edits == 1 && asked == 1);
        settle();

        watcher.windowUsed (own);
        wait();
        check ("Its window used, with nothing changed: asked, not marked", ! marked && asked == 1);
        settle();

        // Any other plug-in: never asked for its settings
        moveByHand (other.getGainParameter(), 4.0f);
        expect ("Another plug-in's control moved", true);

        other.getGainParameter().beginChangeGesture();
        other.getGainParameter().set (5.0f);
        expect ("Another plug-in's control moved and still held", true);
        other.getGainParameter().endChangeGesture();

        other.getGainParameter().beginChangeGesture();
        other.getGainParameter().endChangeGesture();
        expect ("Another plug-in's control touched, not moved", false);

        // A gesture that began before it was watched: its end doesn't count against the next
        {
            GainNode late;
            late.getGainParameter().beginChangeGesture();
            watcher.watch ({ &late });
            late.getGainParameter().endChangeGesture();
            moveByHand (late.getGainParameter(), 2.0f);
            expect ("Moved after a gesture that began before it was watched", true);
            watcher.forget (late);
        }

        other.getGainParameter().set (6.0f);
        other.updateHostDisplay();
        watcher.windowUsed (other);
        expect ("Another plug-in changing by itself, or its window used", false);

        watcher.changed (other);
        expect ("A program chosen for another plug-in", true);
        check ("It was never asked for its settings", otherAsked == 0);

        watcher.forget (own);
        moveByHand (own.getGainParameter(), 7.0f);
        expect ("One no longer in the graph", false);
        watcher.forget (other);
    }

    // What's saved to carry on from isn't a change
    const auto same = [] (const char* a, const char* b)
    {
        return Curve::withoutPlace (stateOf (juce::String (a))) == Curve::withoutPlace (stateOf (juce::String (b)));
    };

    check ("A Player's track", same ("<PLAYER track='0' level='1'/>", "<PLAYER track='3' level='1'/>"));
    check ("A Player's level is a change", ! same ("<PLAYER track='0' level='1'/>", "<PLAYER track='0' level='0.5'/>"));
    check ("A Score Viewer's page", same ("<SCOREVIEWER file='a' page='0'/>", "<SCOREVIEWER file='a' page='2'/>"));
    check ("A Score Viewer's file is a change", ! same ("<SCOREVIEWER file='a' page='0'/>", "<SCOREVIEWER file='b' page='0'/>"));
    check ("A Loop Player playing", same ("<LOOPPLAYER playing='0' slot='1'/>", "<LOOPPLAYER playing='1' slot='2'/>"));
    check ("A Meter's window size", same ("<METER_SETTINGS mode='1' width='10' height='5'/>", "<METER_SETTINGS mode='1' width='20' height='9'/>"));
    check ("Another's attribute of the same name is a change", ! same ("<OTHER track='0'/>", "<OTHER track='1'/>"));

    const auto gain = stateOf (juce::String ("<GAIN_SETTINGS gainDb='1'/>"));
    check ("Others are as given", Curve::withoutPlace (gain) == gain && Curve::withoutPlace ({}) == juce::String()
                                      && Curve::withoutPlace ("not a state") == "not a state");

    std::printf (failures == 0 ? "All passed\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
