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

// The IR Loader's window: the file (◀ ▶ through its folder, its name a menu of the folder's IRs,
// Open...), a picture of the IR with what Length leaves off shaded, then Length, Pre-delay, Low Cut,
// High Cut, Width, Level, Mix and Auto Level. A file dropped anywhere on it is opened.

#include "IRLoaderNode.h"
#include "ScalingEditor.h"
#include "Faceplate.h"
#include "../UI/CurveColours.h"
#include "../UI/CurveFolders.h"
#include "FileTree.h"

namespace
{
    const juce::Colour irAccent { 0xffd9825b };   // a copper

    juce::String describeChannels (int n)
    {
        switch (n)
        {
            case 1:  return "Mono";
            case 2:  return "Stereo";
            case 3:  return "Stereo (first 2 of 3 channels)";
            case 4:  return "True stereo";
            default: return "True stereo (first 4 of " + juce::String (n) + " channels)";
        }
    }

    juce::String describeSeconds (double s)
    {
        return s < 1.0 ? juce::String (juce::roundToInt (s * 1000.0)) + " ms" : juce::String (s, 2) + " s";
    }
}

//==============================================================================
/** The IR's level over time, in dB, with the part Length leaves off shaded and the fade drawn. */
class IRPicture final : public juce::Component
{
public:
    std::function<void()> onClick;

    void setInfo (const IRLoaderNode::Info& newInfo, const juce::File& newFile)
    {
        info = newInfo;
        file = newFile;
        repaint();
    }

    void setLength (float share)
    {
        if (! juce::exactlyEqual (share, length))
        {
            length = share;
            repaint();
        }
    }

    void setDragHighlight (bool on)
    {
        if (on != dragging)
        {
            dragging = on;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (Curve::Colours::surface);
        g.fillRoundedRectangle (r, 4.0f);

        using Status = IRLoaderNode::Info::Status;
        if (info.status == Status::loaded && ! info.envelopeDb.empty())
        {
            const auto plot = r.reduced (6.0f, 4.0f).withTrimmedTop (16.0f);
            const float floorDb = -72.0f;
            const auto points = info.envelopeDb.size();

            juce::Path p;
            p.startNewSubPath (plot.getX(), plot.getBottom());
            for (size_t i = 0; i < points; ++i)
            {
                const float x = plot.getX() + plot.getWidth() * ((float) i + 0.5f) / (float) points;
                const float y = juce::jmap (juce::jlimit (floorDb, 0.0f, info.envelopeDb[i]), floorDb, 0.0f, plot.getBottom(), plot.getY());
                p.lineTo (x, y);
            }
            p.lineTo (plot.getRight(), plot.getBottom());
            p.closeSubPath();

            // The kept part in the accent, fading over its last fifth; what's left off dim
            const float keptX = plot.getX() + plot.getWidth() * length;
            const float fadeX = length < 1.0f ? plot.getX() + plot.getWidth() * length * 0.8f : keptX;
            {
                juce::Graphics::ScopedSaveState s (g);
                g.reduceClipRegion (plot.withRight (keptX).getSmallestIntegerContainer());
                if (keptX > fadeX + 1.0f)
                    g.setGradientFill (juce::ColourGradient (irAccent.withAlpha (0.75f), fadeX, 0.0f, irAccent.withAlpha (0.15f), keptX, 0.0f, false));
                else
                    g.setColour (irAccent.withAlpha (0.75f));
                g.fillPath (p);
            }
            {
                juce::Graphics::ScopedSaveState s (g);
                g.reduceClipRegion (plot.withLeft (keptX).getSmallestIntegerContainer());
                g.setColour (Curve::Colours::dimText.withAlpha (0.25f));
                g.fillPath (p);
            }

            if (length < 1.0f)
            {
                g.setColour (Curve::Colours::text.withAlpha (0.6f));
                g.drawVerticalLine (juce::roundToInt (keptX), plot.getY(), plot.getBottom());
            }

            const auto dot = juce::String::fromUTF8 ("  \xc2\xb7  ");
            auto text = describeChannels (info.numChannels) + dot + describeSeconds (info.seconds) + dot
                      + juce::String (info.fileSampleRate / 1000.0, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " kHz";
            if (info.cut)
                text << dot << "first " << juce::roundToInt (IRLoaderNode::maxSeconds) << " s";
            g.setColour (Curve::Colours::dimText);
            g.setFont (juce::FontOptions (11.0f));
            g.drawText (text, r.reduced (8.0f, 3.0f).removeFromTop (14.0f), juce::Justification::centredLeft, true);
        }
        else
        {
            juce::String text;
            switch (info.status)
            {
                case Status::none:       text = "Drop an IR file here, or click to open one"; break;
                case Status::loading:    text = "Loading..."; break;
                case Status::missing:    text = "File not found: " + file.getFullPathName(); break;
                case Status::unreadable: text = "Can't read this file as audio"; break;
                case Status::loaded:     text = "The file is silent"; break;
            }
            g.setColour (Curve::Colours::dimText);
            g.setFont (juce::FontOptions (12.0f));
            g.drawFittedText (text, getLocalBounds().reduced (10), juce::Justification::centred, 2);
        }

        if (dragging)
        {
            g.setColour (irAccent);
            g.drawRoundedRectangle (r.reduced (1.0f), 4.0f, 2.0f);
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mouseWasClicked() && onClick != nullptr)
            onClick();
    }

private:
    IRLoaderNode::Info info;
    juce::File file;
    float length = 1.0f;
    bool dragging = false;
};

//==============================================================================
class IRLoaderEditor final : public Curve::ScalingEditor,
                             public juce::FileDragAndDropTarget,
                             private juce::ChangeListener
{
public:
    explicit IRLoaderEditor (IRLoaderNode& owner)
        : ScalingEditor (owner, baseWidth, 384, Bypass::withSwitch),
          node (owner)
    {
        titleLabel.setText ("IR Loader", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        // As parameters, with a gesture, so MIDI Learn picks them up when they're clicked
        const auto press = [] (InternalParameter& p)
        {
            p.beginChangeGesture();
            p.setValueNotifyingHost (1.0f);
            p.endChangeGesture();
        };
        previousButton.setButtonText (juce::String::fromUTF8 ("\xe2\x97\x80")); // ◀
        previousButton.setTooltip ("The previous IR in the folder (MIDI-learnable)");
        previousButton.onClick = [this, press] { press (node.getPreviousParameter()); };
        previousButton.setConnectedEdges (juce::Button::ConnectedOnRight);
        nextButton.setButtonText (juce::String::fromUTF8 ("\xe2\x96\xb6")); // ▶
        nextButton.setTooltip ("The next IR in the folder (MIDI-learnable)");
        nextButton.onClick = [this, press] { press (node.getNextParameter()); };
        nextButton.setConnectedEdges (juce::Button::ConnectedOnLeft);

        fileButton.setTooltip ("Choose another IR from this folder");
        fileButton.onClick = [this] { showFolderMenu(); };

        openButton.setButtonText ("Open...");
        openButton.setTooltip ("Open an IR: a WAV, AIFF, FLAC or CAF file, mono, stereo or true stereo (four channels)");
        openButton.onClick = [this] { chooseFile(); };

        for (auto* b : { &previousButton, &nextButton, &fileButton, &openButton })
            content.addAndMakeVisible (*b);

        picture.onClick = [this] { chooseFile(); };
        content.addAndMakeVisible (picture);

        setUpKnob (lengthSlider, lengthLabel, "Length", 100.0, "How much of the IR plays, from its start: below 100% the rest is left off, and what's kept fades out over its last fifth. Shortens a reverb, or a cabinet's ring");
        setUpKnob (preDelaySlider, preDelayLabel, "Pre-delay", 0.0, "Delays the IR's sound, from 0 to 250 ms: for a reverb, space between the note and the room");
        setUpKnob (lowCutSlider, lowCutLabel, "Low Cut", 20.0, "Takes the lows off the IR's sound: Off at the bottom");
        setUpKnob (highCutSlider, highCutLabel, "High Cut", 20000.0, "Takes the highs off the IR's sound: Off at the top");
        setUpKnob (widthSlider, widthLabel, "Width", 100.0, "The IR's sound from mono (0%), as the IR has it (100%), to twice as wide (200%)");
        setUpKnob (levelSlider, levelLabel, "Level", 0.0, "The level of the IR's sound");
        setUpKnob (mixSlider, mixLabel, "Mix", 100.0, "The input against the IR's sound, from the input alone to the IR's sound alone. Between them, for example, a direct guitar blended with its cabinet");

        autoLevelButton.setColour (juce::ToggleButton::tickColourId, irAccent);
        autoLevelButton.setTooltip ("Brings each IR to about the level of its input, so IRs can be compared, and switched, at the same level. Off: as loud as the file makes it");
        content.addAndMakeVisible (autoLevelButton);

        node.addChangeListener (this);
        refresh();

        setAccent (irAccent);
        setCompactName ("IR Loader");
        openAtBaseSize();
    }

    ~IRLoaderEditor() override
    {
        node.removeChangeListener (this);
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        const int width = content.getWidth();
        titleLabel.setBounds (Curve::Faceplate::Layout::title (width));

        // The file's row as far under the title row as other effects' tabs
        const int rowTop = Curve::Faceplate::Layout::tabsTop;
        previousButton.setBounds (14, rowTop, 30, 24);
        nextButton.setBounds (44, rowTop, 30, 24);
        openButton.setBounds (width - 14 - 76, rowTop, 76, 24);
        fileButton.setBounds (80, rowTop, openButton.getX() - 6 - 80, 24);

        picture.setBounds (14, rowTop + 32, width - 28, 86);

        const auto place = [&] (juce::Slider& slider, juce::Label& label, int slot, int top)
        {
            const int left = 10 + slot * slotWidth;
            Curve::Faceplate::Layout::placeKnob (slider, label, left, top, slotWidth);
        };
        place (lengthSlider, lengthLabel, 0, 174);
        place (preDelaySlider, preDelayLabel, 1, 174);
        place (lowCutSlider, lowCutLabel, 2, 174);
        place (highCutSlider, highCutLabel, 3, 174);
        place (widthSlider, widthLabel, 4, 174);
        place (levelSlider, levelLabel, 5, 174);
        place (mixSlider, mixLabel, 0, 278);
        autoLevelButton.setBounds (14 + slotWidth, 314, 2 * slotWidth - 8, 22);
    }

    //==============================================================================
    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        return files.size() == 1 && IRLoaderNode::canOpen (juce::File (files[0]));
    }

    void fileDragEnter (const juce::StringArray&, int, int) override   { picture.setDragHighlight (true); }
    void fileDragExit (const juce::StringArray&) override               { picture.setDragHighlight (false); }

    void filesDropped (const juce::StringArray& files, int, int) override
    {
        picture.setDragHighlight (false);
        node.setFile (juce::File (files[0]));
    }

private:
    static constexpr int slotWidth = 78;   // six slots across the base width
    static constexpr int baseWidth = 20 + 6 * slotWidth;

    juce::Rectangle<int> getBypassArea() const override
    {
        return { 10 + 3 * slotWidth, 270, 3 * slotWidth, 108 };
    }

    void setUpKnob (juce::Slider& slider, juce::Label& label, const juce::String& name, double defaultValue, const juce::String& tooltip)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 68, 18);
        slider.setDoubleClickReturnValue (true, defaultValue);
        slider.setTooltip (tooltip);
        slider.setColour (juce::Slider::rotarySliderFillColourId, irAccent);
        slider.setColour (juce::Slider::thumbColourId, irAccent.brighter (0.3f));
        content.addAndMakeVisible (slider);

        label.setText (name, juce::dontSendNotification);
        label.setFont (juce::FontOptions (11.0f));
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (label);
    }

    juce::File folderToBrowse() const
    {
        const auto f = node.getFile();
        return f != juce::File() && f.getParentDirectory().isDirectory() ? f.getParentDirectory()
                                                                         : CurveFolders::get (CurveFolders::Kind::impulseResponses);
    }

    void chooseFile()
    {
        chooser = std::make_unique<juce::FileChooser> ("Open IR", folderToBrowse(), IRLoaderNode::fileWildcard);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safeThis = SafePointer<IRLoaderEditor> (this)] (const juce::FileChooser& fc)
                              {
                                  if (safeThis != nullptr && fc.getResult() != juce::File())
                                      safeThis->node.setFile (fc.getResult());
                              });
    }

    /** The chosen folder's tree, if the file is in it (or none is open), otherwise the file's
        folder's: a submenu for each subfolder. */
    void showFolderMenu()
    {
        const auto root = FileTree::menuRoot (node.getFile(), CurveFolders::get (CurveFolders::Kind::impulseResponses));
        const auto tree = FileTree::scan (root, IRLoaderNode::listIrs);
        juce::PopupMenu menu;
        juce::Array<juce::File> list;
        if (tree.isEmpty())
            menu.addItem (-1, "No IRs in " + root.getFileName(), false);
        else
            tree.addToMenu (menu, node.getFile(), list);

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (fileButton),
                            [safeThis = SafePointer<IRLoaderEditor> (this), list] (int chosen)
                            {
                                if (safeThis != nullptr && chosen > 0 && chosen <= list.size())
                                    safeThis->node.setFile (list[chosen - 1]);
                            });
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override   { refresh(); }

    void refresh()
    {
        const auto f = node.getFile();
        fileButton.setButtonText (f == juce::File() ? juce::String ("No IR") : f.getFileNameWithoutExtension());
        fileButton.setTooltip (f == juce::File() ? juce::String ("Choose an IR from the IR folder") : f.getFullPathName());
        picture.setInfo (node.getInfo(), f);
        picture.setLength (node.getLengthParameter().get() / 100.0f);
    }

    /** Length's picture follows the knob. */
    struct LengthWatcher final : private juce::Slider::Listener
    {
        LengthWatcher (juce::Slider& s, IRPicture& p) : slider (s), picture (p) { slider.addListener (this); }
        ~LengthWatcher() override { slider.removeListener (this); }
        void sliderValueChanged (juce::Slider*) override { picture.setLength ((float) slider.getValue() / 100.0f); }
        juce::Slider& slider;
        IRPicture& picture;
    };

    IRLoaderNode& node;
    juce::Label titleLabel;
    juce::TextButton previousButton, nextButton, fileButton, openButton;
    IRPicture picture;
    juce::Slider lengthSlider, preDelaySlider, lowCutSlider, highCutSlider, widthSlider, levelSlider, mixSlider;
    juce::Label lengthLabel, preDelayLabel, lowCutLabel, highCutLabel, widthLabel, levelLabel, mixLabel;
    juce::ToggleButton autoLevelButton { "Auto Level" };
    std::unique_ptr<juce::FileChooser> chooser;

    InternalSliderBinding lengthBinding     { node.getLengthParameter(), lengthSlider };
    InternalSliderBinding preDelayBinding   { node.getPreDelayParameter(), preDelaySlider };
    InternalSliderBinding lowCutBinding     { node.getLowCutParameter(), lowCutSlider };
    InternalSliderBinding highCutBinding    { node.getHighCutParameter(), highCutSlider };
    InternalSliderBinding widthBinding      { node.getWidthParameter(), widthSlider };
    InternalSliderBinding levelBinding      { node.getLevelParameter(), levelSlider };
    InternalSliderBinding mixBinding        { node.getMixParameter(), mixSlider };
    InternalButtonBinding autoLevelBinding  { node.getAutoLevelParameter(), autoLevelButton };
    InternalButtonBinding bypassBinding     { node.getBypassParam(), bypassSwitch };
    LengthWatcher lengthWatcher             { lengthSlider, picture };
};

juce::AudioProcessorEditor* IRLoaderNode::createEditor()
{
    return new IRLoaderEditor (*this);
}
