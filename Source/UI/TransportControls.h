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

#pragma once

#include <JuceHeader.h>
#include "CurveColours.h"
#include "OutputMonitor.h"
#include "OutputVolume.h"
#include "VolumeKeyManager.h"
#include "../Midi/MidiControlEngine.h"
#include "../Midi/MidiMapping.h"
#include "../Plugins/PluginGraph.h"
#include "../Plugins/MidiLearnable.h"

/*  The controls for the preset's tempo and transport, and for everything Curve plays, as the
    editor's top bar and the Transport tool's window both have them, and the menu bar panel's
    Tempo and Output sections do.
*/
namespace CurveControls
{

/** A font of the size given, or smaller if the text wouldn't fit across width at that size */
inline FontOptions fitting (const String& text, float size, float width)
{
    const auto wide = GlyphArrangement::getStringWidth (FontOptions (size), text);
    return FontOptions (wide > width && wide > 0.0f ? jmax (8.0f, size * width / wide) : size);
}


//==============================================================================
/*  Mono, Dim and Mute, and the volume, as the menu bar panel's Output section has them, for
    everything Curve plays (see OutputMonitor, VolumeKeyManager). Follows changes made in the panel
    and by the volume keys.
*/
class OutputStrip final : public Component,
                                            private Timer
{
public:
    OutputStrip()
    {
        const auto setUp = [this] (SwitchButton& b, const char* name, Colour colour, const char* tip, std::atomic<bool>& flag)
        {
            b.setButtonText (name);
            b.onColour = colour;
            b.setTooltip (tip);
            b.onClick = [this, &flag] { flag.store (! flag.load()); refresh(); };
            addAndMakeVisible (b);
        };

        setUp (monoButton, "Mono", Curve::Colours::accent, "Mix each pair of outputs to mono", OutputMonitor::mono);
        setUp (dimButton,  "Dim",  Colour (0xfff59e0b),   "Turn Curve's output down by 20 dB", OutputMonitor::dimmed);
        setUp (muteButton, "Mute", Curve::Colours::danger, "Mute Curve's output", OutputMonitor::muted);

        volume.setSliderStyle (Slider::LinearHorizontal);
        volume.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        volume.setColour (Slider::trackColourId, Colours::white.withAlpha (0.55f));
        volume.setColour (Slider::backgroundColourId, Colours::white.withAlpha (0.12f));
        volume.setColour (Slider::thumbColourId, Colours::white);
        volume.onValueChange = [this]
        {
            if (kind == VolumeKeyManager::VolumeControl::interface)
                VolumeKeyManager::setInterfaceVolume ((float) volume.getValue());
            else if (kind == VolumeKeyManager::VolumeControl::curve)
                VolumeKeyManager::setVolume (roundToInt (volume.getValue()), false);

            refresh();
        };
        addAndMakeVisible (volume);

        volumeLabel.setJustificationType (Justification::centredRight);
        volumeLabel.setColour (Label::textColourId, Curve::Colours::dimText);
        volumeLabel.setFont (FontOptions (11.5f));
        addAndMakeVisible (volumeLabel);

        refresh();
        startTimerHz (5);
    }

    // As wide as it needs to be, or less: the volume goes first, then the switches
    static constexpr int switchWidth = 44, volumeWidth = 140;

    /** On two rows, the switches above the volume, e.g. in a narrow window */
    void setStacked (bool shouldStack)
    {
        if (std::exchange (stacked, shouldStack) != shouldStack)
            resized();
    }

    void resized() override
    {
        auto r = getLocalBounds();
        const auto oneRowWidth = 3 * switchWidth + 8 + volumeWidth;
        const bool hasVolume = kind != VolumeKeyManager::VolumeControl::none;
        const bool onTwoRows = stacked && hasVolume;

        auto switches = onTwoRows ? r.removeFromTop ((r.getHeight() - 6) / 2) : r;

        if (onTwoRows)
            r.removeFromTop (6);

        const bool fitsVolume = hasVolume && (onTwoRows || r.getWidth() >= oneRowWidth);

        // Taller than the usual row, e.g. in the Transport's own window, larger, as far as there's room
        const auto scale = jmax (1.0f, (float) switches.getHeight() / 34.0f);
        const auto room = (switches.getWidth() - (fitsVolume && ! onTwoRows ? 8 + volumeWidth + 70 : 0)) / 3;
        // On a row of their own, or without the volume, as wide as fits; beside it, larger as there's room
        const auto width = onTwoRows ? switches.getWidth() / 3
                         : fitsVolume ? jmax (switchWidth, jmin (roundToInt ((float) switchWidth * scale), room))
                                      : jmin (room, jmax (switchWidth, roundToInt ((float) switchWidth * scale)));

        // Larger as the row is, but leaving the slider most of the row
        volumeLabel.setFont (fitting ("-88.8 dB", 11.5f * jmin (scale, 1.6f), (float) r.getWidth() * 0.4f));

        for (auto* b : { &monoButton, &dimButton, &muteButton })
        {
            b->setBounds (switches.removeFromLeft (width).reduced (1, 0));
            b->setVisible (width >= 28);
        }

        if (! onTwoRows)
        {
            switches.removeFromLeft (8);
            r = switches;
        }

        volume.setVisible (fitsVolume);
        volumeLabel.setVisible (fitsVolume);

        if (fitsVolume)
        {
            // Room for the widest reading, so it's never cut short ("-6.9 ..."), plus the label's border
            const auto border = volumeLabel.getBorderSize();
            const auto labelWidth = GlyphArrangement::getStringWidthInt (volumeLabel.getFont(), "-88.8 dB")
                                  + border.getLeftAndRight() + 2;
            volumeLabel.setBounds (r.removeFromRight (labelWidth));
            volume.setBounds (r);
        }
    }

private:
    struct SwitchButton final : public Button
    {
        SwitchButton() : Button ({}) { setWantsKeyboardFocus (false); }
        Colour onColour;

        void paintButton (Graphics& g, bool highlighted, bool down) override
        {
            const auto area = getLocalBounds().toFloat().reduced (0.5f, 2.0f);
            const bool on = getToggleState();

            g.setColour (on ? onColour.withAlpha (down ? 0.7f : 0.9f)
                            : Colours::white.withAlpha (down ? 0.22f : highlighted ? 0.14f : 0.07f));
            g.fillRoundedRectangle (area, 5.0f);

            // As Tap's beside them, and Curve's other buttons
            g.setColour (on ? Colours::white : Colours::white.withAlpha (highlighted ? 1.0f : 0.85f));
            g.setFont (fitting (getButtonText(), jmin ((float) getHeight() * 0.6f, jmax (14.0f, (float) getHeight() * 0.36f)), area.getWidth() - 4.0f));
            g.drawText (getButtonText(), area, Justification::centred);
        }
    };

    // Not while the editor's hidden, as it is most of the time: asking for the interface's volume is
    // a call to CoreAudio. Shown again, it's up to date within a tick
    void timerCallback() override
    {
        if (isShowing())
            refresh();
    }

    void refresh()
    {
        monoButton.setToggleState (OutputMonitor::mono.load(), dontSendNotification);
        dimButton.setToggleState (OutputMonitor::dimmed.load(), dontSendNotification);
        muteButton.setToggleState (OutputMonitor::muted.load(), dontSendNotification);

        const auto newKind = VolumeKeyManager::getVolumeControl();

        if (newKind != kind)
        {
            kind = newKind;

            if (kind == VolumeKeyManager::VolumeControl::interface)
                volume.setRange (0.0, 1.0, 0.0);
            else
                volume.setRange (0.0, (double) OutputVolume::maxSteps, 1.0);

            volume.setTooltip (kind == VolumeKeyManager::VolumeControl::interface
                                 ? "Output interface volume"
                                 : "Curve output volume");
            resized();
        }

        // Asked once, for both
        const auto interfaceVolume = kind == VolumeKeyManager::VolumeControl::interface ? VolumeKeyManager::getInterfaceVolume() : 0.0f;

        // Not while it's being dragged, which sets it
        if (! volume.isMouseButtonDown())
        {
            if (kind == VolumeKeyManager::VolumeControl::interface)
                volume.setValue (interfaceVolume, dontSendNotification);
            else if (kind == VolumeKeyManager::VolumeControl::curve)
                volume.setValue (VolumeKeyManager::getVolumeSteps(), dontSendNotification);
        }

        volumeLabel.setText (kind == VolumeKeyManager::VolumeControl::interface
                               ? String (roundToInt (interfaceVolume * 100.0f)) + "%"
                               : VolumeKeyManager::describeVolume(),
                             dontSendNotification);
    }

    SwitchButton monoButton, dimButton, muteButton;
    bool stacked = false;
    Slider volume;
    Label volumeLabel;
    VolumeKeyManager::VolumeControl kind = VolumeKeyManager::VolumeControl::none;
};

//==============================================================================
/*  Start/Stop, the tempo, the time signature, and Tap, for the plug-ins that follow the host's
    tempo and transport. In MIDI Learn, clicking one picks it as the target instead, as the bypass
    button does (but for the time signature, which isn't one).
*/
class TransportStrip final : public Component,
                                               private Timer
{
public:
    // For the graph's transport, and the MIDI Learn engine, if there is one, to pick targets with
    TransportStrip (PluginGraph& g, std::function<MidiControlEngine*()> getEngineToUse)
        : graph (g), getEngine (std::move (getEngineToUse))
    {
        playButton.isPlaying = [this] { return transport().isPlaying(); };
        tempoLabel.panelIsLearning = [this] { auto* engine = getEngine(); return engine != nullptr && engine->isLearning(); };

        playButton.onClick = [this]
        {
            if (! learn (MidiMappingTarget::Kind::transport))
                graph.setTransportPlaying (! transport().isPlaying());
        };
        playButton.setTooltip ("Start or stop the transport");
        MidiLearnable::mark (playButton);
        addAndMakeVisible (playButton);

        tempoLabel.setEditable (true, true, false);
        tempoLabel.setJustificationType (Justification::centred);
        tempoLabel.setColour (Label::outlineColourId, Colours::white.withAlpha (0.2f));
        tempoLabel.setTooltip ("Preset tempo");
        tempoLabel.onTextChange = [this]
        {
            if (const auto bpm = tempoLabel.getText().retainCharacters ("0123456789.").getDoubleValue(); bpm > 0.0)
                graph.setTempo (bpm);

            refresh();
        };
        tempoLabel.onLearnClick = [this] { return learn (MidiMappingTarget::Kind::tempo); };
        MidiLearnable::mark (tempoLabel);
        addAndMakeVisible (tempoLabel);

        signatureButton.setTooltip ("Preset time signature");
        signatureButton.onClick = [this] { showSignatureMenu(); };
        addAndMakeVisible (signatureButton);

        tapButton.setButtonText ("Tap");
        tapButton.setTooltip ("Tap tempo");
        tapButton.onClick = [this]
        {
            if (! learn (MidiMappingTarget::Kind::tapTempo))
                graph.tapTempo();

            refresh();
        };
        MidiLearnable::mark (tapButton);
        addAndMakeVisible (tapButton);

        refresh();
        startTimerHz (10);
    }

    /** On two rows, the tempo above Start/Stop, the time signature and Tap, e.g. in a narrow window */
    void setStacked (bool shouldStack)
    {
        if (std::exchange (stacked, shouldStack) != shouldStack)
            resized();
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto top = stacked ? r.removeFromTop ((r.getHeight() - 6) / 2) : r;

        // Taller than the usual row, e.g. in the Transport's own window, larger
        const auto rowHeight = top.getHeight();
        const auto scale = jlimit (1.0f, 2.0f, (float) rowHeight / 34.0f);

        if (stacked)
        {
            // The tempo across the top, the rest in thirds below it
            tapButton.setVisible (true);
            signatureButton.setVisible (true);
            r.removeFromTop (6);
            const auto third = (r.getWidth() - 12) / 3;
            playButton.setBounds (r.removeFromLeft (third));
            r.removeFromLeft (6);
            signatureButton.setBounds (r.removeFromLeft (third));
            r.removeFromLeft (6);
            tapButton.setBounds (r);
        }
        else
        {
            playButton.setBounds (top.removeFromLeft (rowHeight));
            top.removeFromLeft (6);

            // In a narrow row, the time signature goes, then Tap, before the tempo's too narrow to read
            const auto tapWidth = roundToInt (44.0f * scale) + 6, signatureRoom = roundToInt ((float) signatureWidth * scale) + 6;
            constexpr int minTempoWidth = 56;
            const bool showTap = top.getWidth() - tapWidth >= minTempoWidth;
            const bool showSignature = showTap && top.getWidth() - tapWidth - signatureRoom >= minTempoWidth;

            tapButton.setVisible (showTap);
            signatureButton.setVisible (showSignature);

            if (showTap)
                tapButton.setBounds (top.removeFromRight (tapWidth).withTrimmedLeft (6));

            if (showSignature)
                signatureButton.setBounds (top.removeFromRight (signatureRoom).withTrimmedLeft (6));
        }

        tempoLabel.setBounds (top);

        // As large as the row's height suits, and no larger than fits the widest tempo
        tempoLabel.setFont (fitting ("888.8 BPM", 15.0f * jmin (scale, 1.6f),
                                     (float) (top.getWidth() - tempoLabel.getBorderSize().getLeftAndRight() - 4)));
    }

    void paintOverChildren (Graphics& g) override
    {
        // The one picked in MIDI Learn
        if (auto* engine = getEngine(); engine != nullptr && engine->isLearning())
        {
            if (const auto& target = engine->getLearnTarget(); target.has_value() && target->isHostTarget())
            {
                auto* c = target->kind == MidiMappingTarget::Kind::transport ? (Component*) &playButton
                        : target->kind == MidiMappingTarget::Kind::tempo     ? (Component*) &tempoLabel
                                                                             : (Component*) &tapButton;
                g.setColour (Curve::Colours::accent);
                g.drawRoundedRectangle (c->getBounds().toFloat().reduced (0.5f), 4.0f, 2.0f);
            }
        }
    }

    static constexpr int signatureWidth = 40;

private:
    struct PlayButton final : public Button
    {
        std::function<bool()> isPlaying;
        PlayButton() : Button ("Start/Stop") {}

        void paintButton (Graphics& g, bool highlighted, bool down) override
        {
            auto b = getLocalBounds().toFloat().reduced (1.0f);

            if (highlighted || down)
            {
                g.setColour (Colours::white.withAlpha (down ? 0.22f : 0.12f));
                g.fillRoundedRectangle (b, 4.0f);
            }

            const auto size = jlimit (10.0f, 18.0f, b.getHeight() * 0.3f);
            const auto glyph = b.withSizeKeepingCentre (size, size);
            const bool playing = isPlaying != nullptr && isPlaying();

            if (playing)
            {
                g.setColour (Curve::Colours::accent);
                g.fillRect (glyph.reduced (0.5f));
            }
            else
            {
                Path triangle;
                triangle.addTriangle (glyph.getX() + 1.0f, glyph.getY(), glyph.getX() + 1.0f, glyph.getBottom(),
                                      glyph.getRight() + 1.0f, glyph.getCentreY());
                g.setColour (Colours::white.withAlpha (highlighted ? 0.95f : 0.7f));
                g.fillPath (triangle);
            }
        }
    };

    // Clicking it in MIDI Learn picks the tempo instead of editing it
    struct TempoLabel final : public Label
    {
        std::function<bool()> onLearnClick;

        void mouseDown (const MouseEvent& e) override
        {
            if (onLearnClick == nullptr || ! onLearnClick())
                Label::mouseDown (e);
        }

        void mouseUp (const MouseEvent& e) override
        {
            if (panelIsLearning == nullptr || ! panelIsLearning())
                Label::mouseUp (e);
        }

        std::function<bool()> panelIsLearning;
    };

    HostTransport& transport()  { return graph.getTransport(); }

    void showSignatureMenu()
    {
        PopupMenu menu;
        const auto current = transport().getTimeSignature();

        int lastDenominator = 0;

        for (const auto& sig : HostTransport::getCommonTimeSignatures())
        {
            // A line between the halves, quarters and eighths
            if (lastDenominator != 0 && sig.denominator != lastDenominator)
                menu.addSeparator();

            lastDenominator = sig.denominator;

            menu.addItem (sig.describe(), true, sig == current, [safeThis = SafePointer<TransportStrip> (this), sig]
            {
                // The strip may have gone while the menu was open, e.g. its window closed
                if (safeThis != nullptr)
                {
                    safeThis->graph.setTimeSignature (sig);
                    safeThis->refresh();
                }
            });
        }

        menu.showMenuAsync (PopupMenu::Options().withTargetComponent (signatureButton).withDeletionCheck (*this));
    }

    bool learn (MidiMappingTarget::Kind kind)
    {
        auto* engine = getEngine();

        if (engine == nullptr || ! engine->isLearning())
            return false;

        engine->selectLearnTarget (MidiMappingTarget::forHost (kind));
        repaint();
        return true;
    }

    // Follows changes made elsewhere, e.g. from MIDI or a scene switch, repainting only what changed
    void refresh()
    {
        const auto bpm = transport().getTempo();
        const auto text = String (bpm, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " BPM";

        if (! tempoLabel.isBeingEdited() && tempoLabel.getText() != text)
            tempoLabel.setText (text, dontSendNotification);

        if (const auto sig = transport().getTimeSignature().describe(); signatureButton.getButtonText() != sig)
            signatureButton.setButtonText (sig);

        if (const bool playing = transport().isPlaying(); playing != shownPlaying)
        {
            shownPlaying = playing;
            playButton.repaint();
        }

        // MIDI Learn's highlight, which the editor repaints as it changes, but a window of its own,
        // e.g. the Transport tool's, has to look for
        auto* engine = getEngine();
        const auto target = engine != nullptr && engine->isLearning() && engine->getLearnTarget().has_value()
                                && engine->getLearnTarget()->isHostTarget()
                              ? (int) engine->getLearnTarget()->kind : -1;

        if (target != shownLearnTarget)
        {
            shownLearnTarget = target;
            repaint();
        }
    }

    void timerCallback() override
    {
        if (isShowing())
            refresh();
    }

    bool shownPlaying = false;
    int shownLearnTarget = -1; // the host target MIDI Learn has picked, or -1

    PluginGraph& graph;
    std::function<MidiControlEngine*()> getEngine;
    PlayButton playButton;
    TempoLabel tempoLabel;
    TextButton signatureButton, tapButton;
    bool stacked = false;
};

} // namespace CurveControls
