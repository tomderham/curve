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

// The NAM Loader's window: the file (◀ ▶ through its folder, its name a menu of the folder's
// models, Open...), what the model is, then Input, Bass, Middle, Treble, Output and Slim (for
// slimmable models), Output Mode and the input calibration. Reduced: ◀ ▶ and the name, beside the
// bypass switch. A file dropped anywhere on it is opened.

#include "NamLoaderNode.h"
#include "ScalingEditor.h"
#include "Faceplate.h"
#include "../UI/CurveColours.h"
#include "../UI/CurveFolders.h"
#include "FileTree.h"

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
class NamInfoPanel final : public juce::Component
{
public:
    std::function<void()> onClick;

    void setInfo (const NamLoaderNode::Info& newInfo, const juce::File& newFile)
    {
        info = newInfo;
        file = newFile;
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
        g.setColour (Curve::Colours::surface);
        g.fillRoundedRectangle (r, 4.0f);

        using Status = NamLoaderNode::Info::Status;
        if (info.status == Status::loaded)
        {
            const auto dot = juce::String::fromUTF8 ("  \xc2\xb7  ");
            const auto& m = info.model;

            juce::String first = m.architecture.empty() ? juce::String ("Model") : juce::String (m.architecture);
            first << dot << (m.outputs == 2 ? "Stereo" : "Mono");
            if (m.anyRate)
                first << dot << "Any rate";
            else if (juce::exactlyEqual (m.sampleRate, info.hostRate))
                first << dot << kiloHertz (m.sampleRate);
            else
                first << dot << kiloHertz (m.sampleRate) << ", resampled from " << kiloHertz (info.hostRate)
                      << " (" << info.latency << " samples)";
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
        previousButton.setTooltip ("The previous model in the folder (MIDI-learnable)");
        previousButton.onClick = [this, press] { press (node.getPreviousParameter()); };
        previousButton.setConnectedEdges (juce::Button::ConnectedOnRight);
        nextButton.setButtonText (juce::String::fromUTF8 ("\xe2\x96\xb6")); // ▶
        nextButton.setTooltip ("The next model in the folder (MIDI-learnable)");
        nextButton.onClick = [this, press] { press (node.getNextParameter()); };
        nextButton.setConnectedEdges (juce::Button::ConnectedOnLeft);

        fileButton.setTooltip ("Choose another model from this folder");
        fileButton.onClick = [this] { showFolderMenu(); };

        openButton.setButtonText ("Open...");
        openButton.setTooltip ("Open a Neural Amp Modeler model (.nam)");
        openButton.onClick = [this] { chooseFile(); };

        for (auto* b : { &previousButton, &nextButton, &fileButton, &openButton })
            content.addAndMakeVisible (*b);

        infoPanel.onClick = [this] { chooseFile(); };
        content.addAndMakeVisible (infoPanel);

        setUpKnob (inputSlider, inputLabel, "Input", 0.0, "The level into the model: more drives it harder, as a louder guitar would");
        setUpKnob (bassSlider, bassLabel, "Bass", 5.0, "The lows after the model: flat at 5");
        setUpKnob (middleSlider, middleLabel, "Middle", 5.0, "The mids after the model: flat at 5");
        setUpKnob (trebleSlider, trebleLabel, "Treble", 5.0, "The highs after the model: flat at 5");
        setUpKnob (outputSlider, outputLabel, "Output", 0.0, "The level out, after Output Mode's");
        setUpKnob (slimSlider, slimLabel, "Slim", 0.0, "For a slimmable model: how much of it plays, from its smallest network (0%, the least CPU) to all of it (100%)");

        outputModeLabel.setText ("Output Mode", juce::dontSendNotification);
        outputModeLabel.setFont (juce::FontOptions (11.0f));
        outputModeLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        content.addAndMakeVisible (outputModeLabel);
        outputModeBox.addItemList ({ "Raw", "Normalized", "Calibrated" }, 1);
        outputModeBox.setTooltip ("Raw: as loud as the model makes it. Normalized: each model brought to the same loudness, from what the model says it is. "
                                  "Calibrated: as loud as the captured gear was, from the model's output level and your interface's (below)");
        content.addAndMakeVisible (outputModeBox);

        calibrateButton.setColour (juce::ToggleButton::tickColourId, namAccent);
        calibrateButton.setTooltip ("For a model that says the level it was captured at: brings your input to that level, so the model is driven as the gear was. "
                                    "One setting for every NAM Loader");
        calibrateButton.onClick = [this] { NamCalibration::set (calibrateButton.getToggleState(), levelSlider.getValue()); };
        content.addAndMakeVisible (calibrateButton);

        levelSlider.setSliderStyle (juce::Slider::LinearBar);
        levelSlider.setRange (NamCalibration::minLevel, NamCalibration::maxLevel, 0.1);
        levelSlider.setTextValueSuffix (" dBu");
        levelSlider.setDoubleClickReturnValue (true, NamCalibration::defaultLevel);
        levelSlider.setColour (juce::Slider::trackColourId, namAccent.withAlpha (0.5f));
        levelSlider.setTooltip ("Your interface's input level at 0 dBFS, in dBu, from its specifications: for Calibrate Input and Calibrated. "
                                "One setting for every NAM Loader");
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
        NamCalibration::changes().removeChangeListener (this);
        node.removeChangeListener (this);
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        const int width = content.getWidth();
        const bool full = ! isReduced();

        for (juce::Component* c : { (juce::Component*) &titleLabel, (juce::Component*) &openButton, (juce::Component*) &infoPanel,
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

        titleLabel.setBounds (Curve::Faceplate::Layout::title (width));

        // The file's row as far under the title row as other effects' tabs
        const int rowTop = Curve::Faceplate::Layout::tabsTop;
        previousButton.setBounds (14, rowTop, 30, 24);
        nextButton.setBounds (44, rowTop, 30, 24);
        openButton.setBounds (width - 14 - 76, rowTop, 76, 24);
        fileButton.setBounds (80, rowTop, openButton.getX() - 6 - 80, 24);

        infoPanel.setBounds (14, rowTop + 32, width - 28, 50);

        const auto place = [&] (juce::Slider& slider, juce::Label& label, int slot, int top)
        {
            const int left = 10 + slot * slotWidth;
            Curve::Faceplate::Layout::placeKnob (slider, label, left, top, slotWidth);
        };
        place (inputSlider, inputLabel, 0, 138);
        place (bassSlider, bassLabel, 1, 138);
        place (middleSlider, middleLabel, 2, 138);
        place (trebleSlider, trebleLabel, 3, 138);
        place (outputSlider, outputLabel, 4, 138);
        place (slimSlider, slimLabel, 5, 138);

        const int groupWidth = 3 * slotWidth - 16;
        outputModeLabel.setBounds (14, 248, groupWidth, 16);
        outputModeBox.setBounds (14, 266, groupWidth, 24);
        calibrateButton.setBounds (14, 300, groupWidth, 22);
        levelSlider.setBounds (14, 326, groupWidth, 22);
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
    static constexpr int baseHeight = 360;
    static constexpr int reducedWidth = 300, reducedHeight = 150;

    juce::Rectangle<int> getBypassArea() const override
    {
        if (isReduced())
            return { 10, 46, reducedWidth - 20, reducedHeight - 54 };
        return { 10 + 3 * slotWidth, 244, 3 * slotWidth, 108 };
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

    /** The chosen folder's tree, if the file is in it (or none is open), otherwise the file's
        folder's: a submenu for each subfolder. */
    void showFolderMenu()
    {
        const auto root = FileTree::menuRoot (node.getFile(), CurveFolders::get (CurveFolders::Kind::namModels));
        const auto tree = FileTree::scan (root, NamLoaderNode::listModels);
        juce::PopupMenu menu;
        juce::Array<juce::File> list;
        if (tree.isEmpty())
            menu.addItem (-1, "No models in " + root.getFileName(), false);
        else
            tree.addToMenu (menu, node.getFile(), list);

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (fileButton),
                            [safeThis = SafePointer<NamLoaderEditor> (this), list] (int chosen)
                            {
                                if (safeThis != nullptr && chosen > 0 && chosen <= list.size())
                                    safeThis->node.setFile (list[chosen - 1]);
                            });
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override   { refresh(); }

    /** Slim only for a slimmable model, and only in the full layout. */
    void updateSlimVisibility()
    {
        const auto info = node.getInfo();
        const bool show = ! isReduced() && info.status == NamLoaderNode::Info::Status::loaded && info.model.slimmable;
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
        updateSlimVisibility();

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
    NamInfoPanel infoPanel;
    juce::Slider inputSlider, bassSlider, middleSlider, trebleSlider, outputSlider, slimSlider;
    juce::Label inputLabel, bassLabel, middleLabel, trebleLabel, outputLabel, slimLabel;
    juce::Label outputModeLabel;
    juce::ComboBox outputModeBox;
    juce::ToggleButton calibrateButton { "Calibrate Input" };
    juce::Slider levelSlider;
    std::unique_ptr<juce::FileChooser> chooser;

    InternalSliderBinding inputBinding       { node.getInputParameter(), inputSlider };
    InternalSliderBinding bassBinding        { node.getBassParameter(), bassSlider };
    InternalSliderBinding middleBinding      { node.getMiddleParameter(), middleSlider };
    InternalSliderBinding trebleBinding      { node.getTrebleParameter(), trebleSlider };
    InternalSliderBinding outputBinding      { node.getOutputParameter(), outputSlider };
    InternalSliderBinding slimBinding        { node.getSlimParameter(), slimSlider };
    InternalComboBoxBinding outputModeBinding { node.getOutputModeParameter(), outputModeBox };
    InternalButtonBinding bypassBinding      { node.getBypassParam(), bypassSwitch };
};

juce::AudioProcessorEditor* NamLoaderNode::createEditor()
{
    return new NamLoaderEditor (*this);
}
