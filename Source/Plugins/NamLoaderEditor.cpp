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

// The NAM Loader's window: the file (◀ ▶ through its folder, its name a list of the folder's
// models, Open...), what the model is, then Input, Bass, Middle, Treble, Output and Slim (for
// slimmable models) on the panel; Output Mode and the input calibration below it. Reduced: ◀ ▶ and the name, beside the
// bypass switch. A file dropped anywhere on it is opened.

#include "NamLoaderNode.h"
#include "ScalingEditor.h"
#include "Faceplate.h"
#include "../UI/CurveColours.h"
#include "../UI/CurveFolders.h"
#include "FilePicker.h"

namespace
{
    const juce::Colour namAccent { 0xffc9a227 };   // a valve's glow

    juce::String kiloHertz (double rate)
    {
        return juce::String (rate / 1000.0, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " kHz";
    }

    juce::String decibels (double v, const char* unit)
    {
        return (v > 0.05 ? "+" : "") + juce::String (v, 1) + " " + unit;
    }
}

//==============================================================================
/** What's loaded: the model's kind, rate and outputs, and the levels it knows. A drop target. */
class NamInfoPanel final : public juce::Component,
                           public juce::SettableTooltipClient
{
public:
    std::function<void()> onClick;

    void setInfo (const NamLoaderNode::Info& newInfo, const juce::File& newFile)
    {
        info = newInfo;
        file = newFile;
        setTooltip (isConverted() ? "Curve converts the audio to the model's sample rate and back" : "");
        repaint();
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

        using Status = NamLoaderNode::Info::Status;
        if (info.status == Status::loaded)
        {
            const auto dot = juce::String::fromUTF8 ("  \xc2\xb7  ");
            const auto& m = info.model;

            juce::String first = m.architecture.empty() ? juce::String ("Model") : juce::String (m.architecture);
            first << dot << (m.outputs == 2 ? "Stereo" : "Mono");
            if (m.anyRate)
                first << dot << "Any rate";
            else if (! isConverted())
                first << dot << kiloHertz (m.sampleRate);
            else
                first << dot << kiloHertz (m.sampleRate) << " model in " << kiloHertz (info.hostRate) << " audio" << dot
                      << juce::String (juce::jmax (0.1, 1000.0 * info.latency / info.hostRate), 1) << " ms latency";
            if (m.slimmable)
                first << dot << "Slimmable";

            juce::String second;
            second << "Loudness " << (m.loudness.has_value() ? decibels (*m.loudness, "dB") : juce::String ("not given"));
            second << dot << "Input level " << (m.inputLevel.has_value() ? decibels (*m.inputLevel, "dBu") : juce::String ("not given"));
            second << dot << "Output level " << (m.outputLevel.has_value() ? decibels (*m.outputLevel, "dBu") : juce::String ("not given"));

            auto text = r.reduced (10.0f, 8.0f);
            g.setColour (Curve::Colours::text);
            g.setFont (juce::FontOptions (12.0f));
            g.drawText (first, text.removeFromTop (text.getHeight() / 2), juce::Justification::centredLeft, true);
            g.setColour (Curve::Colours::dimText);
            g.setFont (juce::FontOptions (11.0f));
            g.drawText (second, text, juce::Justification::centredLeft, true);
        }
        else
        {
            juce::String text;
            switch (info.status)
            {
                case Status::none:       text = "Drop a NAM model (.nam) here, or click to open one"; break;
                case Status::loading:    text = "Loading..."; break;
                case Status::missing:    text = "File not found: " + file.getFullPathName(); break;
                case Status::unreadable: text = "Can't play this model: " + info.error; break;
                case Status::loaded:     break;
            }
            g.setColour (Curve::Colours::dimText);
            g.setFont (juce::FontOptions (12.0f));
            g.drawFittedText (text, getLocalBounds().reduced (10), juce::Justification::centred, 2);
        }

        if (dragging)
        {
            g.setColour (namAccent);
            g.drawRoundedRectangle (r.reduced (1.0f), 4.0f, 2.0f);
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mouseWasClicked() && onClick != nullptr)
            onClick();
    }

private:
    /** Whether the model runs at another sample rate than the audio's. */
    bool isConverted() const
    {
        return info.status == NamLoaderNode::Info::Status::loaded && ! info.model.anyRate
               && ! juce::exactlyEqual (info.model.sampleRate, info.hostRate);
    }

    NamLoaderNode::Info info;
    juce::File file;
    bool dragging = false;
};

//==============================================================================
class NamLoaderEditor final : public Curve::ScalingEditor,
                              public juce::FileDragAndDropTarget,
                              private juce::ChangeListener
{
public:
    explicit NamLoaderEditor (NamLoaderNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::withSwitch),
          node (owner)
    {
        titleLabel.setText ("NAM Loader", juce::dontSendNotification);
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
        previousButton.setTooltip ("Previous model in the folder");
        MidiLearnable::mark (previousButton);
        previousButton.onClick = [this, press] { press (node.getPreviousParameter()); };
        previousButton.setConnectedEdges (juce::Button::ConnectedOnRight);
        nextButton.setButtonText (juce::String::fromUTF8 ("\xe2\x96\xb6")); // ▶
        nextButton.setTooltip ("Next model in the folder");
        MidiLearnable::mark (nextButton);
        nextButton.onClick = [this, press] { press (node.getNextParameter()); };
        nextButton.setConnectedEdges (juce::Button::ConnectedOnLeft);

        fileButton.setTooltip ("Choose another model from this folder");
        fileButton.onClick = [this] { showFileList(); };

        openButton.setButtonText ("Open...");
        openButton.setTooltip ("Open a NAM model (.nam)");
        openButton.onClick = [this] { chooseFile(); };

        for (auto* b : { &previousButton, &nextButton, &fileButton, &openButton })
            content.addAndMakeVisible (*b);

        infoPanel.onClick = [this] { chooseFile(); };
        content.addAndMakeVisible (infoPanel);
        content.addAndMakeVisible (panel);
        panel.toBack();

        setUpKnob (inputSlider, inputLabel, "Input", 0.0, "Level into the model; higher drives it harder");
        setUpKnob (bassSlider, bassLabel, "Bass", 5.0, "Bass after the model (flat at 5)");
        setUpKnob (middleSlider, middleLabel, "Middle", 5.0, "Mids after the model (flat at 5)");
        setUpKnob (trebleSlider, trebleLabel, "Treble", 5.0, "Treble after the model (flat at 5)");
        setUpKnob (outputSlider, outputLabel, "Output", 0.0, "Output level");
        setUpKnob (slimSlider, slimLabel, "Slim", 1.0, "How much of the model runs: 100% is all of it, 0% uses the least CPU");

        // On the panel, so as on a studio unit
        for (auto* slider : { &inputSlider, &bassSlider, &middleSlider, &trebleSlider, &outputSlider, &slimSlider })
            slider->setLookAndFeel (&studioLook);

        outputModeLabel.setText ("Output Mode", juce::dontSendNotification);
        outputModeLabel.setFont (juce::FontOptions (11.0f));
        outputModeLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (outputModeLabel);
        outputModeBox.addItemList ({ "Raw", "Normalized", "Calibrated" }, 1);
        outputModeBox.setTooltip ("How loud the model plays");
        outputModeBinding = std::make_unique<InternalComboBoxBinding> (node.getOutputModeParameter(), outputModeBox);   // once it has its items
        content.addAndMakeVisible (outputModeBox);

        calibrateButton.setColour (juce::ToggleButton::tickColourId, namAccent);
        calibrateButton.setTooltip ("Drive every model at the level its real gear had");
        calibrateButton.onClick = [this] { NamCalibration::set (calibrateButton.getToggleState(), levelSlider.getValue()); };
        content.addAndMakeVisible (calibrateButton);

        levelSlider.setSliderStyle (juce::Slider::LinearBar);
        levelSlider.setRange (NamCalibration::minLevel, NamCalibration::maxLevel, 0.1);
        levelSlider.setTextValueSuffix (" dBu");
        levelSlider.setDoubleClickReturnValue (true, NamCalibration::defaultLevel);
        levelSlider.setColour (juce::Slider::trackColourId, namAccent.withAlpha (0.5f));
        levelSlider.setTooltip ("Your interface's input level at 0 dBFS, from its specifications");
        levelSlider.onValueChange = [this] { NamCalibration::set (calibrateButton.getToggleState(), levelSlider.getValue()); };
        content.addAndMakeVisible (levelSlider);

        node.addChangeListener (this);
        NamCalibration::changes().addChangeListener (this);
        refresh();

        setBaseSizes ({ baseWidth, baseHeight }, {}, { reducedWidth, reducedHeight });
        setAccent (namAccent);
        setCompactName ("NAM Loader");
        openAtBaseSize();
    }

    ~NamLoaderEditor() override
    {
        if (fileList != nullptr)
            fileList->dismiss();
        NamCalibration::changes().removeChangeListener (this);
        node.removeChangeListener (this);
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        const int width = content.getWidth();
        const bool full = ! isReduced();

        for (juce::Component* c : { (juce::Component*) &titleLabel, (juce::Component*) &openButton, (juce::Component*) &infoPanel, (juce::Component*) &panel,
                                    (juce::Component*) &inputSlider, (juce::Component*) &inputLabel, (juce::Component*) &bassSlider,
                                    (juce::Component*) &bassLabel, (juce::Component*) &middleSlider, (juce::Component*) &middleLabel,
                                    (juce::Component*) &trebleSlider, (juce::Component*) &trebleLabel, (juce::Component*) &outputSlider,
                                    (juce::Component*) &outputLabel, (juce::Component*) &outputModeLabel, (juce::Component*) &outputModeBox,
                                    (juce::Component*) &calibrateButton, (juce::Component*) &levelSlider })
            c->setVisible (full);
        updateSlimVisibility();

        if (! full)
        {
            previousButton.setBounds (12, 12, 30, 26);
            nextButton.setBounds (42, 12, 30, 26);
            fileButton.setBounds (78, 12, width - 12 - 78, 26);
            return;
        }

        namespace L = Curve::Faceplate::Layout;
        titleLabel.setBounds (L::title (width));

        // The panel: the file, what it is, and what shapes the sound, in the middle without Slim
        panel.setBounds (L::panel (width, panelBottom));
        const int rowTop = L::tabsTop;
        previousButton.setBounds (14, rowTop, 30, 24);
        nextButton.setBounds (44, rowTop, 30, 24);
        openButton.setBounds (width - 14 - 76, rowTop, 76, 24);
        fileButton.setBounds (80, rowTop, openButton.getX() - 6 - 80, 24);
        infoPanel.setBounds (L::well (width, 78, 50));

        const float first = slimShown ? 0.0f : 0.5f;
        L::placeKnobInSlot (inputSlider, inputLabel, first, slotWidth, knobsTop);
        L::placeKnobInSlot (bassSlider, bassLabel, first + 1.0f, slotWidth, knobsTop);
        L::placeKnobInSlot (middleSlider, middleLabel, first + 2.0f, slotWidth, knobsTop);
        L::placeKnobInSlot (trebleSlider, trebleLabel, first + 3.0f, slotWidth, knobsTop);
        L::placeKnobInSlot (outputSlider, outputLabel, first + 4.0f, slotWidth, knobsTop);
        L::placeKnobInSlot (slimSlider, slimLabel, 5.0f, slotWidth, knobsTop);

        // Below it, the levels: the model's out, and the interface's in
        const int top = panelBottom + 16, columnWidth = 172;
        outputModeLabel.setBounds (12, top + 3, columnWidth, 16);
        outputModeBox.setBounds (14, top + 28, columnWidth, 24);
        calibrateButton.setBounds (14 + columnWidth + 16, top, columnWidth, 22);
        levelSlider.setBounds (14 + columnWidth + 16, top + 28, columnWidth, 24);
    }

    //==============================================================================
    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        return files.size() == 1 && NamLoaderNode::canOpen (juce::File (files[0]));
    }

    void fileDragEnter (const juce::StringArray&, int, int) override   { infoPanel.setDragHighlight (true); }
    void fileDragExit (const juce::StringArray&) override               { infoPanel.setDragHighlight (false); }

    void filesDropped (const juce::StringArray& files, int, int) override
    {
        infoPanel.setDragHighlight (false);
        node.setFile (juce::File (files[0]));
    }

private:
    static constexpr int slotWidth = 78;   // six slots across the base width
    static constexpr int baseWidth = 20 + 6 * slotWidth;
    static constexpr int knobsTop = 134, panelBottom = 234;
    static constexpr int baseHeight = panelBottom + Curve::Faceplate::Layout::belowHeight;
    static constexpr int reducedWidth = 300, reducedHeight = 150;

    juce::Rectangle<int> getBypassArea() const override
    {
        if (isReduced())
            return { 10, 46, reducedWidth - 20, reducedHeight - 54 };
        return Curve::Faceplate::Layout::footswitch (content.getWidth(), panelBottom);
    }

    void setUpKnob (juce::Slider& slider, juce::Label& label, const juce::String& name, double defaultValue, const juce::String& tooltip)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 68, 18);
        slider.setDoubleClickReturnValue (true, defaultValue);
        slider.setTooltip (tooltip);
        slider.setColour (juce::Slider::rotarySliderFillColourId, namAccent);
        slider.setColour (juce::Slider::thumbColourId, namAccent.brighter (0.3f));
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
                                                                         : CurveFolders::get (CurveFolders::Kind::namModels);
    }

    void chooseFile()
    {
        chooser = std::make_unique<juce::FileChooser> ("Open NAM Model", folderToBrowse(), NamLoaderNode::fileWildcard);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safeThis = SafePointer<NamLoaderEditor> (this)] (const juce::FileChooser& fc)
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
            { node.getFile(), FileTree::root (node.getFile(), CurveFolders::get (CurveFolders::Kind::namModels)),
              NamLoaderNode::fileWildcard, "models", namAccent,
              [safeThis = SafePointer<NamLoaderEditor> (this)] (const juce::File& chosen)
              {
                  if (safeThis != nullptr)
                      safeThis->node.setFile (chosen);
              } });
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override   { refresh(); }

    /** Slim only for a slimmable model, and only in the full layout. */
    void updateSlimVisibility()
    {
        const auto info = node.getInfo();
        slimShown = info.status == NamLoaderNode::Info::Status::loaded && info.model.slimmable;
        const bool show = ! isReduced() && slimShown;
        slimSlider.setVisible (show);
        slimLabel.setVisible (show);
    }

    void refresh()
    {
        const auto f = node.getFile();
        const auto info = node.getInfo();
        fileButton.setButtonText (f == juce::File() ? juce::String ("No model") : f.getFileNameWithoutExtension());
        fileButton.setTooltip (f == juce::File() ? juce::String ("Choose a model from the NAM folder") : f.getFullPathName());
        infoPanel.setInfo (info, f);
        if (const bool wasShown = slimShown; (updateSlimVisibility(), slimShown) != wasShown)
            layoutContent();

        // The modes the model has what for, as Gateway shows them
        const bool loaded = info.status == NamLoaderNode::Info::Status::loaded;
        outputModeBox.setItemEnabled (2, ! loaded || info.model.loudness.has_value());
        outputModeBox.setItemEnabled (3, ! loaded || info.model.outputLevel.has_value());

        calibrateButton.setToggleState (NamCalibration::isOn(), juce::dontSendNotification);
        levelSlider.setValue (NamCalibration::levelDbu(), juce::dontSendNotification);
    }

    NamLoaderNode& node;
    juce::Label titleLabel;
    juce::TextButton previousButton, nextButton, fileButton, openButton;
    Curve::Faceplate::Backdrop panel;   // charcoal: a gold one would be brown
    NamInfoPanel infoPanel;
    bool slimShown = false;
    Curve::Faceplate::KnobLook studioLook { Curve::Faceplate::KnobLook::Kind::studio };   // before the sliders, so it outlives them
    juce::Slider inputSlider, bassSlider, middleSlider, trebleSlider, outputSlider, slimSlider;
    juce::Label inputLabel, bassLabel, middleLabel, trebleLabel, outputLabel, slimLabel;
    juce::Label outputModeLabel;
    juce::ComboBox outputModeBox;
    juce::ToggleButton calibrateButton { "Calibrate Input" };
    juce::Slider levelSlider;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Component::SafePointer<juce::CallOutBox> fileList;    // while it's open

    InternalSliderBinding inputBinding       { node.getInputParameter(), inputSlider };
    InternalSliderBinding bassBinding        { node.getBassParameter(), bassSlider };
    InternalSliderBinding middleBinding      { node.getMiddleParameter(), middleSlider };
    InternalSliderBinding trebleBinding      { node.getTrebleParameter(), trebleSlider };
    InternalSliderBinding outputBinding      { node.getOutputParameter(), outputSlider };
    InternalSliderBinding slimBinding        { node.getSlimParameter(), slimSlider };
    std::unique_ptr<InternalComboBoxBinding> outputModeBinding;
    InternalButtonBinding bypassBinding      { node.getBypassParam(), bypassSwitch };
};

juce::AudioProcessorEditor* NamLoaderNode::createEditor()
{
    return new NamLoaderEditor (*this);
}
