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

// The Matrix Convolver's window: the set's file (its name a list of the folder's, Open..., Reload),
// and a list of its IRs, or what's wrong with it. A file dropped anywhere on it is opened.

#include "MatrixConvolverNode.h"
#include "ScalingEditor.h"
#include "Faceplate.h"
#include "../UI/CurveColours.h"
#include "../UI/CurveFolders.h"
#include "FilePicker.h"

namespace
{
    const juce::Colour matrixAccent { 0xff7fb0c9 };
}

//==============================================================================
class MatrixConvolverEditor final : public Curve::ScalingEditor,
                                    public juce::FileDragAndDropTarget,
                                    private juce::ListBoxModel,
                                    private juce::ChangeListener
{
public:
    explicit MatrixConvolverEditor (MatrixConvolverNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::inTitleRow),
          node (owner)
    {
        titleLabel.setText ("Matrix Convolver", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        fileButton.onClick = [this] { showFileList(); };
        openButton.setTooltip ("Open a list of IRs (.conf)");
        openButton.onClick = [this] { chooseFile(); };
        reloadButton.setTooltip ("Read the list and its IRs again");
        reloadButton.onClick = [this] { node.reload(); };
        channelsButton.setTooltip ("Add the inputs and outputs this list needs");
        channelsButton.onClick = [this] { node.addChannels(); };
        for (auto* b : { &fileButton, &openButton, &reloadButton, &channelsButton })
            content.addAndMakeVisible (*b);

        list.setModel (this);
        list.setRowHeight (19);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        content.addAndMakeVisible (well);
        content.addAndMakeVisible (list);

        for (auto* l : { &message, &status })
        {
            l->setColour (juce::Label::textColourId, Curve::Colours::dimText);
            l->setMinimumHorizontalScale (0.8f);
            content.addAndMakeVisible (*l);
        }
        message.setFont (juce::FontOptions (12.0f));
        message.setJustificationType (juce::Justification::centred);
        message.setInterceptsMouseClicks (false, false);
        status.setFont (juce::FontOptions (11.0f));

        node.addChangeListener (this);
        refresh();
        setAccent (matrixAccent);
        setStretch ({ 2.0f, 2.5f });
        openAtBaseSize();
    }

    ~MatrixConvolverEditor() override
    {
        if (fileList != nullptr)
            fileList->dismiss();
        node.removeChangeListener (this);
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        const int width = content.getWidth(), height = content.getHeight();
        titleLabel.setBounds (Curve::Faceplate::Layout::title (width));
        reloadButton.setBounds (width - 12 - 66, 42, 66, 24);
        openButton.setBounds (reloadButton.getX() - 6 - 66, 42, 66, 24);
        fileButton.setBounds (12, 42, openButton.getX() - 6 - 12, 24);
        well.setBounds (12, 74, width - 24, height - 74 - 36);
        list.setBounds (well.getBounds().reduced (6));
        message.setBounds (well.getBounds().reduced (14));
        channelsButton.setBounds (width - 12 - 110, height - 30, 110, 22);
        status.setBounds (10, height - 30, width - 20 - (channelsButton.isVisible() ? 116 : 0), 22);
    }

    //==============================================================================
    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        return files.size() == 1 && MatrixConvolverNode::canOpen (juce::File (files[0]));
    }

    void fileDragEnter (const juce::StringArray&, int, int) override   { well.setHighlighted (true); }
    void fileDragExit (const juce::StringArray&) override               { well.setHighlighted (false); }

    void filesDropped (const juce::StringArray& files, int, int) override
    {
        well.setHighlighted (false);
        node.setFile (juce::File (files[0]));
    }

private:
    static constexpr int baseWidth = 440, baseHeight = 300;

    struct Well final : public juce::Component
    {
        void setHighlighted (bool on) { highlighted = on; repaint(); }
        void paint (juce::Graphics& g) override
        {
            Curve::Faceplate::drawWell (g, getLocalBounds().toFloat());
            if (highlighted)
            {
                g.setColour (matrixAccent);
                g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 4.0f, 2.0f);
            }
        }
        bool highlighted = false;
    };

    int getNumRows() override { return (int) info.rows.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool) override
    {
        if (! juce::isPositiveAndBelow (row, getNumRows()))
            return;
        const auto& r = info.rows[(size_t) row];
        g.setFont (juce::FontOptions (12.0f));
        g.setColour (matrixAccent);
        g.drawText (juce::String (r.in + 1) + juce::String::fromUTF8 (" \xe2\x86\x92 ") + juce::String (r.out + 1),
                    4, 0, 62, height, juce::Justification::centredLeft, false);
        g.setColour (Curve::Colours::text);
        g.drawText (r.text, 70, 0, width - 74, height, juce::Justification::centredLeft, true);
    }

    juce::String getTooltipForRow (int row) override
    {
        return juce::isPositiveAndBelow (row, getNumRows()) ? info.rows[(size_t) row].text : juce::String();
    }

    void chooseFile()
    {
        const auto f = node.getFile();
        const auto folder = f != juce::File() && f.getParentDirectory().isDirectory() ? f.getParentDirectory()
                                                                                       : CurveFolders::get (CurveFolders::Kind::impulseResponses);
        chooser = std::make_unique<juce::FileChooser> ("Open a List of IRs", folder, MatrixConvolverNode::fileWildcard);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safeThis = SafePointer<MatrixConvolverEditor> (this)] (const juce::FileChooser& fc)
                              {
                                  if (safeThis != nullptr && fc.getResult() != juce::File())
                                      safeThis->node.setFile (fc.getResult());
                              });
    }

    void showFileList()
    {
        fileList = Curve::FilePicker::show (fileButton,
            { node.getFile(), FileTree::root (node.getFile(), CurveFolders::get (CurveFolders::Kind::impulseResponses)),
              MatrixConvolverNode::fileWildcard, "lists", matrixAccent,
              [safeThis = SafePointer<MatrixConvolverEditor> (this)] (const juce::File& chosen)
              {
                  if (safeThis != nullptr)
                      safeThis->node.setFile (chosen);
              } });
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }

    void refresh()
    {
        using Status = MatrixConvolverNode::Info::Status;
        info = node.getInfo();
        const auto f = node.getFile();
        const bool none = f == juce::File(), loaded = info.status == Status::loaded, tooFew = node.needsMoreChannels();

        fileButton.setButtonText (none ? juce::String ("No File") : f.getFileNameWithoutExtension());
        fileButton.setTooltip (none ? juce::String ("Choose a list of IRs") : f.getFullPathName());
        reloadButton.setEnabled (! none);

        list.updateContent();
        list.repaint();
        list.setVisible (loaded);
        message.setVisible (! loaded);
        message.setText (info.status == Status::none    ? "Drop a .conf file here, or click Open...\nSilent until one is open"
                       : info.status == Status::loading ? juce::String ("Loading...")
                                                        : info.error + "\nNothing plays until this is fixed", juce::dontSendNotification);

        const auto dot = juce::String::fromUTF8 ("  \xc2\xb7  ");
        const auto channels = juce::String (info.numInputs) + " in, " + juce::String (info.numOutputs) + " out";
        juce::String text;
        if (tooFew)
            text = "Silent: needs " + channels;
        else if (loaded)
        {
            text = channels + dot + juce::String ((int) info.rows.size()) + (info.rows.size() == 1 ? " IR" : " IRs") + dot
                 + (info.seconds < 1.0 ? juce::String (juce::roundToInt (info.seconds * 1000.0)) + " ms" : juce::String (info.seconds, 2) + " s");
            if (info.convertedFrom > 0.0)
                text << dot << "converted from " << juce::String (info.convertedFrom / 1000.0, 1).replace (".0", "") << " kHz";
        }
        status.setText (text, juce::dontSendNotification);
        status.setColour (juce::Label::textColourId, tooFew ? juce::Colours::orange : Curve::Colours::dimText);
        channelsButton.setVisible (tooFew);
        layoutContent();
    }

    MatrixConvolverNode& node;
    MatrixConvolverNode::Info info;
    juce::Label titleLabel, message, status;
    juce::TextButton fileButton, openButton { "Open..." }, reloadButton { "Reload" }, channelsButton { "Add Channels" };
    Well well;
    juce::ListBox list;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Component::SafePointer<juce::CallOutBox> fileList;    // while it's open

    InternalButtonBinding bypassBinding { node.getBypassParam(), bypassSwitch };
};

juce::AudioProcessorEditor* MatrixConvolverNode::createEditor()
{
    return new MatrixConvolverEditor (*this);
}
