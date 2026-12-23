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

// The IR Loader's window: the file (◀ ▶ through its folder, its name a list of the folder's IRs,
// Open...), a picture of the IR with what Length leaves off shaded, and Length, Pre-delay, Low Cut,
// High Cut and Width on the panel; Level, Mix and Auto Level below it. A file dropped anywhere on it
// is opened.

#include "IRLoaderNode.h"
#include "ScalingEditor.h"
#include "Faceplate.h"
#include "../UI/CurveColours.h"
#include "../UI/CurveFolders.h"
#include "FilePicker.h"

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
/** A space's IR: its level over time, in dB, with the part Length leaves off shaded and the fade drawn. A
    cabinet's, too short for that to say much: its frequency response, with Length, Low Cut and High Cut. */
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

    /** What Low Cut and High Cut do in each of the response's bands, in dB. */
    void setCuts (std::vector<float> newCutsDb)
    {
        if (newCutsDb != cutsDb)
        {
            cutsDb = std::move (newCutsDb);
            if (! info.responseDb.empty())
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
        Curve::Faceplate::drawWell (g, r);

        using Status = IRLoaderNode::Info::Status;
        if (info.status == Status::loaded && ! info.responseDb.empty())
        {
            drawResponse (g, r.reduced (8.0f, 4.0f).withTrimmedTop (15.0f).withTrimmedBottom (11.0f));
            drawDescription (g, r);
        }
        else if (info.status == Status::loaded && ! info.envelopeDb.empty())
        {
            const auto plot = r.reduced (8.0f, 4.0f).withTrimmedTop (15.0f).withTrimmedBottom (11.0f);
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

            // The time, in quarters of the whole
            g.setFont (juce::FontOptions (9.0f));
            for (int quarter = 0; quarter < 4; ++quarter)
            {
                const float x = plot.getX() + plot.getWidth() * 0.25f * (float) quarter;
                g.setColour (juce::Colours::white.withAlpha (0.08f));
                if (quarter > 0)
                    g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
                g.setColour (Curve::Colours::dimText.withAlpha (0.8f));
                g.drawText (quarter == 0 ? juce::String ("0") : describeSeconds (0.25 * quarter * info.seconds),
                            juce::Rectangle<float> (x - 24.0f, plot.getBottom() + 1.0f, 48.0f, 11.0f).withX (quarter == 0 ? plot.getX() : x - 24.0f),
                            quarter == 0 ? juce::Justification::centredLeft : juce::Justification::centred);
            }

            if (length < 1.0f)
            {
                g.setColour (Curve::Colours::text.withAlpha (0.6f));
                g.drawVerticalLine (juce::roundToInt (keptX), plot.getY(), plot.getBottom());
            }

            drawDescription (g, r);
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
    /** Its channels, length and sample rate, along the top. */
    void drawDescription (juce::Graphics& g, juce::Rectangle<float> r) const
    {
        const auto dot = juce::String::fromUTF8 ("  \xc2\xb7  ");
        auto text = describeChannels (info.numChannels) + dot + describeSeconds (info.seconds) + dot
                  + juce::String (info.fileSampleRate / 1000.0, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " kHz";
        if (info.cut)
            text << dot << "first " << juce::roundToInt (IRLoaderNode::maxSeconds) << " s";
        g.setColour (Curve::Colours::dimText);
        g.setFont (juce::FontOptions (10.0f));
        g.drawText (text, r.reduced (8.0f, 4.0f).removeFromTop (13.0f), juce::Justification::centredLeft, true);
    }

    void drawResponse (juce::Graphics& g, juce::Rectangle<float> area) const
    {
        const auto plot = area.withTrimmedLeft (32.0f);
        constexpr float topDb = 3.0f, floorDb = -36.0f;
        const auto yFor = [&] (float db) { return juce::jmap (juce::jlimit (-90.0f, topDb, db), floorDb, topDb, plot.getBottom(), plot.getY()); };   // out of view below the floor
        const auto count = info.responseDb.size();

        g.setFont (juce::FontOptions (9.0f));
        for (int db : { 0, -12, -24 })
        {
            g.setColour (juce::Colours::white.withAlpha (0.06f));
            g.drawHorizontalLine (juce::roundToInt (yFor ((float) db)), plot.getX(), plot.getRight());
            g.setColour (Curve::Colours::dimText.withAlpha (0.8f));
            g.drawText (juce::String (db) + " dB", juce::Rectangle<float> (area.getX(), yFor ((float) db) - 6.0f, 28.0f, 12.0f),
                        juce::Justification::centredRight, false);
        }
        for (double hz : { 100.0, 1000.0, 10000.0 })
        {
            const float x = plot.getX() + plot.getWidth() * (float) (std::log (hz / IRLoaderNode::responseLowHz)
                                                                     / std::log (IRLoaderNode::responseHighHz / IRLoaderNode::responseLowHz));
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
            g.setColour (Curve::Colours::dimText.withAlpha (0.8f));
            g.drawText (hz >= 1000.0 ? juce::String ((int) (hz / 1000.0)) + " kHz" : juce::String ((int) hz) + " Hz",
                        juce::Rectangle<float> (x - 24.0f, plot.getBottom() + 1.0f, 48.0f, 11.0f), juce::Justification::centred, false);
        }

        juce::Path line;
        bool drawing = false;
        for (size_t i = 0; i < count; ++i)
        {
            if (info.responseDb[i] <= -120.0f)   // past what the file's rate holds
                break;
            const juce::Point<float> p { plot.getX() + plot.getWidth() * ((float) i + 0.5f) / (float) count,
                                         yFor (info.responseDb[i] + (i < cutsDb.size() ? cutsDb[i] : 0.0f)) };
            if (drawing)
                line.lineTo (p);
            else
                line.startNewSubPath (p);
            drawing = true;
        }
        const juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (plot.withTrimmedTop (-1.0f).getSmallestIntegerContainer());
        g.setColour (irAccent.withAlpha (0.25f));
        g.strokePath (line, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (irAccent.brighter (0.25f));
        g.strokePath (line, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    IRLoaderNode::Info info;
    std::vector<float> cutsDb;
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
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::withSwitch),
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
        previousButton.setTooltip ("Previous IR in the folder");
        MidiLearnable::mark (previousButton);
        previousButton.onClick = [this, press] { press (node.getPreviousParameter()); };
        previousButton.setConnectedEdges (juce::Button::ConnectedOnRight);
        nextButton.setButtonText (juce::String::fromUTF8 ("\xe2\x96\xb6")); // ▶
        nextButton.setTooltip ("Next IR in the folder");
        MidiLearnable::mark (nextButton);
        nextButton.onClick = [this, press] { press (node.getNextParameter()); };
        nextButton.setConnectedEdges (juce::Button::ConnectedOnLeft);

        fileButton.setTooltip ("Choose another IR from this folder");
        fileButton.onClick = [this] { showFileList(); };

        openButton.setButtonText ("Open...");
        openButton.setTooltip ("Open an IR file (WAV, AIFF, FLAC or CAF)");
        openButton.onClick = [this] { chooseFile(); };

        for (auto* b : { &previousButton, &nextButton, &fileButton, &openButton })
            content.addAndMakeVisible (*b);

        picture.onClick = [this] { chooseFile(); };
        content.addAndMakeVisible (picture);
        content.addAndMakeVisible (panel);
        panel.toBack();

        setUpKnob (lengthSlider, lengthLabel, "Length", 100.0, "How much of the IR plays; lower shortens the tail");
        setUpKnob (preDelaySlider, preDelayLabel, "Pre-delay", 0.0, "Gap before the IR's sound starts");
        setUpKnob (lowCutSlider, lowCutLabel, "Low Cut", 20.0, "Cuts lows from the IR's sound");
        setUpKnob (highCutSlider, highCutLabel, "High Cut", 20000.0, "Cuts highs from the IR's sound");
        setUpKnob (widthSlider, widthLabel, "Width", 100.0, "0% is mono, 100% unchanged, 200% twice as wide");
        setUpKnob (levelSlider, levelLabel, "Level", 0.0, "Level of the IR's sound");
        setUpKnob (mixSlider, mixLabel, "Mix", 100.0, "Balance of dry input and IR");

        autoLevelButton.setColour (juce::ToggleButton::tickColourId, irAccent);
        autoLevelButton.setTooltip ("Match each IR's level to the input, to compare IRs fairly");
        content.addAndMakeVisible (autoLevelButton);

        lowCutBinding.onParameterChanged = highCutBinding.onParameterChanged = [this] { showCuts(); };
        node.addChangeListener (this);
        refresh();

        setAccent (irAccent);
        setCompactName ("IR Loader");
        openAtBaseSize();
    }

    ~IRLoaderEditor() override
    {
        if (fileList != nullptr)
            fileList->dismiss();
        node.removeChangeListener (this);
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        namespace L = Curve::Faceplate::Layout;
        const int width = content.getWidth();
        titleLabel.setBounds (L::title (width));

        // The panel: the file, its picture, and what shapes the IR
        panel.setBounds (L::panel (width, panelBottom));
        const int rowTop = L::tabsTop;
        previousButton.setBounds (14, rowTop, 30, 24);
        nextButton.setBounds (44, rowTop, 30, 24);
        openButton.setBounds (width - 14 - 76, rowTop, 76, 24);
        fileButton.setBounds (80, rowTop, openButton.getX() - 6 - 80, 24);
        picture.setBounds (L::well (width, 78, 90));

        const int slot = (width - 20) / 5;
        L::placeKnobInSlot (lengthSlider, lengthLabel, 0, slot, knobsTop);
        L::placeKnobInSlot (preDelaySlider, preDelayLabel, 1, slot, knobsTop);
        L::placeKnobInSlot (lowCutSlider, lowCutLabel, 2, slot, knobsTop);
        L::placeKnobInSlot (highCutSlider, highCutLabel, 3, slot, knobsTop);
        L::placeKnobInSlot (widthSlider, widthLabel, 4, slot, knobsTop);

        // Below it, how the IR's sound sits against the input
        L::placeKnobInSlot (levelSlider, levelLabel, 0, slot, panelBottom + L::belowGap, L::ownKnobHeight);
        L::placeKnobInSlot (mixSlider, mixLabel, 1, slot, panelBottom + L::belowGap, L::ownKnobHeight);
        autoLevelButton.setBounds (18 + 2 * slot, panelBottom + 38, 110, 22);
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
    static constexpr int knobsTop = 174, panelBottom = 274;
    static constexpr int baseWidth = 488, baseHeight = panelBottom + Curve::Faceplate::Layout::belowHeight;

    juce::Rectangle<int> getBypassArea() const override
    {
        return Curve::Faceplate::Layout::footswitch (content.getWidth(), panelBottom);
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

    /** The chosen folder's files, if the open one is among them (or none is open), otherwise
        those in its own folder. */
    void showFileList()
    {
        fileList = Curve::FilePicker::show (fileButton,
            { node.getFile(), FileTree::root (node.getFile(), CurveFolders::get (CurveFolders::Kind::impulseResponses)),
              IRLoaderNode::fileWildcard, "IRs", irAccent,
              [safeThis = SafePointer<IRLoaderEditor> (this)] (const juce::File& chosen)
              {
                  if (safeThis != nullptr)
                      safeThis->node.setFile (chosen);
              } });
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override   { refresh(); }

    void refresh()
    {
        const auto f = node.getFile();
        fileButton.setButtonText (f == juce::File() ? juce::String ("No IR") : f.getFileNameWithoutExtension());
        fileButton.setTooltip (f == juce::File() ? juce::String ("Choose an IR from the IR folder") : f.getFullPathName());
        picture.setInfo (node.getInfo(), f);
        picture.setLength (node.getLengthParameter().get() / 100.0f);
        showCuts();
    }

    void showCuts()
    {
        std::vector<float> cuts (node.getInfo().responseDb.size());
        for (size_t i = 0; i < cuts.size(); ++i)
            cuts[i] = (float) node.cutsDb (IRLoaderNode::responseLowHz * std::pow (IRLoaderNode::responseHighHz / IRLoaderNode::responseLowHz,
                                                                                  ((double) i + 0.5) / (double) cuts.size()),
                                           lowCutSlider.getValue(), highCutSlider.getValue());
        picture.setCuts (std::move (cuts));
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
    Curve::Faceplate::Backdrop panel;   // charcoal: a copper one would be brown
    IRPicture picture;
    juce::Slider lengthSlider, preDelaySlider, lowCutSlider, highCutSlider, widthSlider, levelSlider, mixSlider;
    juce::Label lengthLabel, preDelayLabel, lowCutLabel, highCutLabel, widthLabel, levelLabel, mixLabel;
    juce::ToggleButton autoLevelButton { "Auto Level" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Component::SafePointer<juce::CallOutBox> fileList;    // while it's open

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
