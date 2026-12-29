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
// Open...), a picture of the IR with what Length leaves off shaded, and Overload, Length, Pre-delay,
// Low Cut, High Cut and Width on the panel; Level, Mix and Auto Level below it. A file dropped anywhere on it
// is opened.

#include "IRLoaderNode.h"
#include "ScalingEditor.h"
#include "Faceplate.h"
#include "../UI/CurveColours.h"
#include "../UI/CurveFolders.h"
#include "FilePicker.h"
#include "IRPicture.h"

namespace
{
    const juce::Colour irAccent { 0xffd9825b };   // a copper
}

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

        setUpKnob (overloadSlider, overloadLabel, "Overload", 0.0, "Distorts the lows, as a guitar speaker pushed hard does");
        setUpKnob (lengthSlider, lengthLabel, "Length", 100.0, "How much of the IR plays; lower shortens the tail");
        setUpKnob (preDelaySlider, preDelayLabel, "Pre-delay", 0.0, "Gap before the IR's sound starts");
        setUpKnob (lowCutSlider, lowCutLabel, "Low Cut", 20.0, "Cuts lows from the IR's sound");
        setUpKnob (highCutSlider, highCutLabel, "High Cut", 20000.0, "Cuts highs from the IR's sound");
        setUpKnob (widthSlider, widthLabel, "Width", 100.0, "0% is mono, 100% unchanged, 200% twice as wide");
        setUpKnob (levelSlider, levelLabel, "Level", 0.0, "Level of the IR's sound");
        setUpKnob (mixSlider, mixLabel, "Mix", 100.0, "Balance of dry input and IR");

        // The panel's knobs as on a studio unit; those below it keep Curve's
        for (auto* slider : { &overloadSlider, &lengthSlider, &preDelaySlider, &lowCutSlider, &highCutSlider, &widthSlider })
            slider->setLookAndFeel (&studioLook);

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

        const int slot = (width - 20) / 6;
        L::placeKnobInSlot (overloadSlider, overloadLabel, 0, slot, knobsTop);
        L::placeKnobInSlot (lengthSlider, lengthLabel, 1, slot, knobsTop);
        L::placeKnobInSlot (preDelaySlider, preDelayLabel, 2, slot, knobsTop);
        L::placeKnobInSlot (lowCutSlider, lowCutLabel, 3, slot, knobsTop);
        L::placeKnobInSlot (highCutSlider, highCutLabel, 4, slot, knobsTop);
        L::placeKnobInSlot (widthSlider, widthLabel, 5, slot, knobsTop);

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
    IRPicture picture { irAccent };
    Curve::Faceplate::KnobLook studioLook { Curve::Faceplate::KnobLook::Kind::studio };   // before the sliders, so it outlives them
    juce::Slider overloadSlider, lengthSlider, preDelaySlider, lowCutSlider, highCutSlider, widthSlider, levelSlider, mixSlider;
    juce::Label overloadLabel, lengthLabel, preDelayLabel, lowCutLabel, highCutLabel, widthLabel, levelLabel, mixLabel;
    juce::ToggleButton autoLevelButton { "Auto Level" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Component::SafePointer<juce::CallOutBox> fileList;    // while it's open

    InternalSliderBinding overloadBinding   { node.getOverloadParameter(), overloadSlider };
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
