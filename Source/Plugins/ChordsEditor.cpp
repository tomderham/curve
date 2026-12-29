/*
==============================================================================
   Curve
   Copyright (c) Thomas Derham

   The modifications for Curve are licensed to you solely under the terms of the
   AGPLv3 license terms.

   CURVE IS PROVIDED "AS IS" WITHOUT ANY WARRANTY, AND ALL
   WARRANTIES, WHETHER EXPRESSED OR IMPLIED, INCLUDING WARRANTY OF
   MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE, ARE DISCLAIMED.
==============================================================================
*/

#include "ChordsNode.h"
#include "ScalingEditor.h"

namespace
{
//==============================================================================
/** The chords in a row: the one to play large in the middle, the next on its right with the time until
    it, and those before on the left, smaller and fainter. If the one after the next is known already, as
    when they come quickly, it's small at the far right. The next moves to the middle a little before it
    starts, blue until it does. */
class ChordsView final : public juce::Component
{
public:
    void show (ChordsNode::Snapshot newSnapshot, int newSemitonesDown, ChordDsp::Accidentals newAccidentals)
    {
        // Nothing's reaching it, e.g. it's muted, or the interface has stopped
        const auto time = juce::Time::getMillisecondCounter();
        if (! juce::exactlyEqual (newSnapshot.heard, snapshot.heard) || newSnapshot.state != snapshot.state)
            lastMoved = time;
        const bool wasStalled = std::exchange (stalled, time - lastMoved > 500);

        const bool same = wasStalled == stalled && juce::exactlyEqual (newSnapshot.heard, snapshot.heard) && newSnapshot.state == snapshot.state
                          && newSnapshot.bypassed == snapshot.bypassed && newSemitonesDown == semitonesDown && newAccidentals == accidentals;
        snapshot = std::move (newSnapshot);
        semitonesDown = newSemitonesDown;
        accidentals = newAccidentals;
        if (! same)
            repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat();
        g.setColour (Curve::Colours::surface);
        g.fillRoundedRectangle (area, 6.0f);

        const ChordDsp::Row row (snapshot.changes, snapshot.settled);
        const double now = snapshot.heard, front = row.frontAt (now);

        juce::String message;
        if (snapshot.state == ChordsNode::State::failed)            message = "The chord model isn't working: " + snapshot.error;
        else if (snapshot.state != ChordsNode::State::listening)    message = "Loading...";
        else if (snapshot.bypassed)                                 message = "Bypassed";
        else if (stalled)                                           message = "Waiting for audio";
        else if (row.items.empty())                                 message = "Listening...";

        if (message.isNotEmpty())
        {
            g.setColour (Curve::Colours::dimText);
            g.setFont (juce::FontOptions (15.0f));
            g.drawFittedText (message, getLocalBounds().reduced (16), juce::Justification::centred, 3);
            return;
        }

        for (size_t i = 0; i < row.items.size(); ++i)
            if (const double place = (double) i - front; place > -4.0 && place < 3.0)
                paintChord (g, area, row.items[i], (float) place, now);
    }

private:
    // Where a chord is and how it looks at each place in the row, from the fourth before the front to
    // the third after it: its middle and width, as parts of the view's, its height and its opacity
    struct Look { float x, width, height, alpha; };

    static Look lookAt (float place)
    {
        static constexpr Look looks[] { { 0.00f, 0.08f, 12.0f, 0.0f }, { 0.055f, 0.08f, 14.0f, 0.4f }, { 0.145f, 0.09f, 17.0f, 0.55f }, { 0.255f, 0.11f, 23.0f, 0.75f },
                                        { 0.52f, 0.39f, 88.0f, 1.0f }, { 0.82f, 0.19f, 38.0f, 1.0f }, { 0.955f, 0.07f, 17.0f, 0.55f }, { 1.0f, 0.06f, 12.0f, 0.0f } };
        const float p = juce::jlimit (0.0f, 7.0f, place + 4.0f);
        const int from = juce::jmin (6, (int) p);
        const float t = p - (float) from;
        const auto& a = looks[from];
        const auto& b = looks[from + 1];
        const auto mix = [t] (float x, float y) { return x + t * (y - x); };
        return { mix (a.x, b.x), mix (a.width, b.width), mix (a.height, b.height), mix (a.alpha, b.alpha) };
    }

    void paintChord (juce::Graphics& g, juce::Rectangle<float> area, const ChordDsp::Row::Item& item, float place, double now) const
    {
        // Larger in a taller window, as far as there's width for it
        auto look = lookAt (place);
        look.height *= juce::jmax (1.0f, area.getHeight() / 142.0f);
        const float x = area.getX() + look.x * area.getWidth(), y = area.getCentreY();
        const int tonic = item.tonics[(size_t) ChordDsp::noteDown (0, -semitonesDown)];
        const juce::String name (ChordDsp::chordName (ChordDsp::chordDown (item.chord, semitonesDown), ChordDsp::noteDown (item.bass, semitonesDown), tonic, accidentals, item.noThird));

        // Blue until it starts, bright while it's heard, then dim
        const float started = (float) juce::jlimit (0.0, 1.0, (now - item.start) / 0.08), ended = (float) juce::jlimit (0.0, 1.0, (now - item.end) / 0.25);
        const auto colour = Curve::Colours::link.interpolatedWith (Curve::Colours::text, started).interpolatedWith (Curve::Colours::dimText, ended);

        // Drawn at one size and scaled, so it moves smoothly
        juce::GlyphArrangement glyphs;
        glyphs.addLineOfText (juce::FontOptions (88.0f).withStyle ("Bold"), name, 0.0f, 0.0f);
        const auto bounds = glyphs.getBoundingBox (0, -1, true);
        const float scale = juce::jmin (look.height / 88.0f, look.width * area.getWidth() / juce::jmax (1.0f, bounds.getWidth()));
        g.setColour (colour.withMultipliedAlpha (look.alpha));
        glyphs.draw (g, juce::AffineTransform::translation (-bounds.getCentreX(), 88.0f * 0.33f).scaled (scale).translated (x, y));

        // The time until it starts, and as a bar that shrinks to nothing as it does
        if (const double left = item.start - now; left > 0.0 && place < 1.5f)
        {
            const float under = y + 0.5f * look.height + 6.0f, width = juce::jmin (look.width * area.getWidth(), 32.0f * (float) left);
            g.fillRoundedRectangle (juce::Rectangle<float> (width, 4.0f).withCentre ({ x, under }), 2.0f);

            if (place > 0.0f)
            {
                g.setColour (Curve::Colours::dimText.withMultipliedAlpha (juce::jmin (1.0f, place)));
                g.setFont (juce::FontOptions (13.0f));
                g.drawText (juce::String (left, 1) + " s", juce::Rectangle<float> (60.0f, 16.0f).withCentre ({ x, under + 14.0f }), juce::Justification::centred);
            }
        }
    }

    ChordsNode::Snapshot snapshot;
    juce::uint32 lastMoved = juce::Time::getMillisecondCounter();
    int semitonesDown = 0;
    ChordDsp::Accidentals accidentals = ChordDsp::Accidentals::fromKey;
    bool stalled = false;
};

//==============================================================================
class ChordsEditor final : public Curve::ScalingEditor,
                           private juce::Timer
{
public:
    explicit ChordsEditor (ChordsNode& owner) : ScalingEditor (owner, 620, 224, Bypass::inTitleRow), node (owner)
    {
        titleLabel.setText ("Chords", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        content.addAndMakeVisible (view);

        bypassSwitch.setTooltip ("Turn Chords on or off: off, the sound isn't held back");

        delayLabel.setText ("Delay", juce::dontSendNotification);
        delayLabel.setFont (juce::FontOptions (13.0f));
        delayLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (delayLabel);

        delay.setSliderStyle (juce::Slider::LinearHorizontal);
        delay.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 20);
        delayBinding = std::make_unique<InternalSliderBinding> (node.getDelayParameter(), delay);
        delay.setDoubleClickReturnValue (true, ChordsNode::defaultDelay);
        delay.setTooltip ("How long the sound is held back: more gives earlier notice of each chord");
        content.addAndMakeVisible (delay);

        capo.addItemList (ChordsNode::getCapoNames(), 1);
        capo.setTooltip ("Shows the shapes to play with a capo, or on a guitar tuned down by semitones");
        capoBinding = std::make_unique<InternalComboBoxBinding> (node.getCapoParameter(), capo);
        content.addAndMakeVisible (capo);

        spellingLabel.setText ("Spelling", juce::dontSendNotification);
        spellingLabel.setFont (juce::FontOptions (13.0f));
        spellingLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (spellingLabel);

        spelling.addItemList ({ "Auto", "Sharps", "Flats" }, 1);
        spelling.setTooltip ("Names the black notes as the song's key has them, or always as sharps or flats");
        spellingBinding = std::make_unique<InternalComboBoxBinding> (node.getSpellingParameter(), spelling);
        content.addAndMakeVisible (spelling);

        status.setFont (juce::FontOptions (12.0f));
        status.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        status.setJustificationType (juce::Justification::centredRight);
        content.addAndMakeVisible (status);

        node.addViewer();
        viewing = true;
        refresh();
        startTimerHz (60);
        setStretch ({ 2.0f, 1.6f });
        openAtBaseSize();
    }

    ~ChordsEditor() override
    {
        stopTimer();
        if (viewing)
            node.removeViewer();
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        titleLabel.setBounds (96, 10, content.getWidth() - 192, 20);     // clear of the power and help buttons
        auto area = content.getLocalBounds().reduced (12).withTrimmedTop (24);
        auto row = area.removeFromBottom (26);
        area.removeFromBottom (8);
        view.setBounds (area);
        delayLabel.setBounds (row.removeFromLeft (44));
        delay.setBounds (row.removeFromLeft (150));
        row.removeFromLeft (8);
        capo.setBounds (row.removeFromLeft (130));
        row.removeFromLeft (8);
        spellingLabel.setBounds (row.removeFromLeft (60));
        spelling.setBounds (row.removeFromLeft (84));
        status.setBounds (row);
    }

private:
    void timerCallback() override
    {
        // While the window can't be seen, nothing's worked out for it. It catches up when it can be again
        const auto* peer = getPeer();
        if (const bool canBeSeen = peer == nullptr || ! peer->isOccluded(); canBeSeen != viewing)
        {
            viewing = canBeSeen;
            if (viewing) node.addViewer(); else node.removeViewer();
        }

        if (viewing)
            refresh();
    }

    void refresh()
    {
        auto s = node.getSnapshot();

        const int cents = juce::roundToInt (s.tuning);
        status.setText (s.state != ChordsNode::State::listening ? juce::String()
                            : "Tuning " + juce::String (cents > 0 ? "+" : "") + juce::String (cents) + " cents",
                        juce::dontSendNotification);
        view.show (std::move (s), node.getSemitonesDown(), (ChordDsp::Accidentals) node.getSpellingParameter().getIndex());
    }

    ChordsNode& node;
    ChordsView view;
    bool viewing = false;
    juce::Label titleLabel, delayLabel, spellingLabel, status;
    juce::Slider delay;
    std::unique_ptr<InternalSliderBinding> delayBinding;
    juce::ComboBox capo;
    std::unique_ptr<InternalComboBoxBinding> capoBinding;
    juce::ComboBox spelling;
    std::unique_ptr<InternalComboBoxBinding> spellingBinding;
    InternalButtonBinding bypassBinding { node.getBypassParam(), bypassSwitch };
};
} // namespace

juce::AudioProcessorEditor* ChordsNode::createEditor()    { return new ChordsEditor (*this); }
