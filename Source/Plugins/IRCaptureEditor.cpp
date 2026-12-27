// The IR Capture's window: the channels to capture and Capture (Cancel, meanwhile), a picture of
// the IR, whether the chain can be captured well by one, and Save and Open in IR Loader.

#include "IRCaptureNode.h"
#include "IRPicture.h"
#include "ScalingEditor.h"
#include "Faceplate.h"
#include "../UI/CurveColours.h"
#include "../UI/CurveFolders.h"

namespace
{
    const juce::Colour captureAccent { 0xff8fc27a };
}

//==============================================================================
class IRCaptureEditor final : public Curve::ScalingEditor,
                              private juce::ChangeListener,
                              private juce::Timer
{
public:
    explicit IRCaptureEditor (IRCaptureNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::none),
          node (owner)
    {
        titleLabel.setText ("IR Capture", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        static const char* const names[] = { "Mono", "Mono to Stereo", "Stereo" };
        static const char* const tips[] = { "Capture the left output, with the same sound at both inputs",
                                            "Capture both outputs, with the same sound at both inputs",
                                            "Capture what each input does at both outputs" };
        for (size_t i = 0; i < modes.size(); ++i)
        {
            auto& b = modes[i];
            b.setButtonText (names[i]);
            b.setTooltip (tips[i]);
            b.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i + 1 < modes.size() ? juce::Button::ConnectedOnRight : 0));
            b.setColour (juce::TextButton::buttonOnColourId, captureAccent.darker (0.6f));
            b.setWantsKeyboardFocus (false);
            b.onClick = [this, i] { node.getModeParameter().set ((float) i); };
            content.addAndMakeVisible (b);
        }

        captureButton.onClick = [this]
        {
            if (node.getStage() == IRCaptureNode::Stage::capturing)
                node.cancel();
            else
                node.capture();
        };
        saveButton.setTooltip ("Save the IR as a WAV file");
        saveButton.onClick = [this] { chooseFile (false); };
        loaderButton.setTooltip ("Add an IR Loader that plays the IR, once it's saved");
        loaderButton.onClick = [this]
        {
            // It plays a file, so there has to be one
            if (node.getSavedFile() == juce::File())
                chooseFile (true);
            else
                openInLoader();
        };
        for (auto* b : { &captureButton, &saveButton, &loaderButton })
        {
            b->setWantsKeyboardFocus (false);
            content.addAndMakeVisible (*b);
        }

        content.addAndMakeVisible (picture);
        for (auto* l : { &verdict, &details })
        {
            l->setJustificationType (juce::Justification::centredLeft);
            l->setMinimumHorizontalScale (0.85f);
            content.addAndMakeVisible (*l);
        }
        verdict.setFont (juce::FontOptions (12.0f));
        details.setFont (juce::FontOptions (11.0f));
        details.setColour (juce::Label::textColourId, Curve::Colours::dimText);

        node.addChangeListener (this);
        refresh();
        setAccent (captureAccent);
        openAtBaseSize();
    }

    ~IRCaptureEditor() override
    {
        node.removeChangeListener (this);
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        namespace L = Curve::Faceplate::Layout;
        const int width = content.getWidth();
        titleLabel.setBounds (L::title (width));

        int x = 14;
        for (size_t i = 0; i < modes.size(); ++i)
        {
            const int w = i == 1 ? 112 : 62;
            modes[i].setBounds (x, 44, w, 24);
            x += w;
        }
        captureButton.setBounds (width - 14 - 100, 44, 100, 24);
        picture.setBounds (L::well (width, 78, 110));
        verdict.setBounds (10, 192, width - 20, 34);
        details.setBounds (10, 226, width - 20, 18);
        loaderButton.setBounds (width - 14 - 140, 252, 140, 24);
        saveButton.setBounds (loaderButton.getX() - 8 - 76, 252, 76, 24);
    }

private:
    static constexpr int baseWidth = 440, baseHeight = 288;
    using Stage = IRCaptureNode::Stage;

    void openInLoader()
    {
        if (node.openInLoader != nullptr)
            node.openInLoader (node.getSavedFile());
    }

    void chooseFile (bool thenOpenInLoader)
    {
        const auto folder = CurveFolders::get (CurveFolders::Kind::impulseResponses);
        const auto name = juce::File::createLegalFileName (node.getChainName());
        chooser = std::make_unique<juce::FileChooser> ("Save IR", folder.getNonexistentChildFile (name, ".wav"), "*.wav");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safeThis = SafePointer<IRCaptureEditor> (this), version = node.getResultVersion(), thenOpenInLoader] (const juce::FileChooser& fc)
                              {
                                  if (safeThis == nullptr || fc.getResult() == juce::File() || safeThis->node.getResultVersion() != version)
                                      return;
                                  safeThis->saveError = safeThis->node.save (fc.getResult().withFileExtension ("wav"));
                                  safeThis->refresh();
                                  if (thenOpenInLoader && safeThis->saveError.isEmpty())
                                      safeThis->openInLoader();
                              });
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }

    void timerCallback() override
    {
        const auto text = "Capturing... " + juce::String (juce::roundToInt (node.getProgress() * 100.0)) + "%";
        if (text != picture.emptyText)
        {
            picture.emptyText = text;
            picture.repaint();
        }
    }

    void refresh()
    {
        const auto stage = node.getStage();
        const bool capturing = stage == Stage::capturing, done = stage == Stage::done;

        for (size_t i = 0; i < modes.size(); ++i)
        {
            modes[i].setToggleState (node.getModeParameter().getIndex() == (int) i, juce::dontSendNotification);
            modes[i].setEnabled (! capturing);
        }
        captureButton.setButtonText (capturing ? "Cancel" : "Capture");
        captureButton.setTooltip (capturing ? "Stop capturing" : "Make an IR of the plug-ins between the output and input");
        saveButton.setEnabled (done);
        loaderButton.setEnabled (done);

        if (capturing)
        {
            saveError.clear();
            timerCallback();
            startTimerHz (10);
        }
        else
        {
            stopTimer();
            picture.emptyText = stage == Stage::failed ? node.getError()
                                                       : juce::String ("Connect IR Capture's outputs to the first plug-in,\nand the last plug-in's outputs back to it");
        }

        if (! done)
            shownVersion = -1;
        if (! done || shownVersion != node.getResultVersion())
        {
            picture.setInfo (done ? describe() : IRLoaderNode::Info(), {});
            if (done)
                shownVersion = node.getResultVersion();
        }

        showVerdict (done);
    }

    /** As the IR Loader would show it. */
    IRLoaderNode::Info describe() const
    {
        const auto& ir = node.getResult().ir;
        IRLoaderNode::Info info;
        info.status = IRLoaderNode::Info::Status::loaded;
        info.numChannels = (int) ir.size();
        info.fileSampleRate = node.getResultRate();
        info.seconds = (double) ir[0].size() / info.fileSampleRate;
        info.envelopeDb = ConvolutionDsp::envelopeDb (ir, 400);
        if (ConvolutionDsp::ringSeconds (ir, info.fileSampleRate) < IRLoaderNode::cabinetSeconds)
            info.responseDb = ConvolutionDsp::responseDb (ir, info.fileSampleRate, 1.0, 160, IRLoaderNode::responseLowHz, IRLoaderNode::responseHighHz);
        return info;
    }

    void showVerdict (bool done)
    {
        juce::String text, more;
        bool warns = false;

        if (done)
        {
            const auto& r = node.getResult();
            const auto level = juce::String (juce::roundToInt (r.levelDb)) + " dBFS";
            warns = r.changesOverTime() || r.distorts() || r.changesWithLevel() || r.isQuieterOnly() || r.cut;
            text = r.changesOverTime()  ? juce::String ("This chain changes over time, as a chorus does. The IR holds only one moment of it.")
                 : r.distorts()         ? juce::String ("This chain distorts. The IR has only its tone, not its distortion.")
                 : r.changesWithLevel() ? "This chain changes with level, as a compressor does. The IR is how it sounds at " + level + "."
                 : r.isQuieterOnly()    ? juce::String ("The IR is accurate for quieter sound. This chain limits, compresses or distorts louder sound, which an IR can't do.")
                 : r.cut                ? juce::String ("Still ringing after 30 s. The IR ends there.")
                                        : juce::String ("An IR can reproduce this chain accurately.");

            const auto dot = juce::String::fromUTF8 ("  \xc2\xb7  ");
            more << "Measured at " << level << dot;
            // The distortion at that level would seem to say the opposite of a warning about louder sound
            if (r.isQuieterOnly() && ! r.changesOverTime() && ! r.distorts() && ! r.changesWithLevel())
                more << "Differs by " << juce::String (100.0 * IRCaptureDsp::toGain (juce::jmax (r.loudDistortionDb, r.loudLevelChangeDb)), 1)
                     << "% at " << juce::roundToInt (IRCaptureDsp::loudestDb) << " dBFS";
            else
                more << "Distortion " << juce::roundToInt (juce::jmax (-99.0, r.distortionDb)) << " dB";
            if (r.earlySeconds >= 0.001)
                more << dot << "Adds " << juce::String (r.earlySeconds * 1000.0, 1) << " ms of latency";
            if (saveError.isNotEmpty())
            {
                text = saveError;
                warns = true;
            }
            else if (node.getSavedFile() != juce::File())
                more = "Saved as " + node.getSavedFile().getFileName();
        }

        verdict.setText (text, juce::dontSendNotification);
        verdict.setColour (juce::Label::textColourId, warns ? juce::Colours::orange : Curve::Colours::text);
        details.setText (more, juce::dontSendNotification);
    }

    IRCaptureNode& node;
    juce::Label titleLabel, verdict, details;
    std::array<juce::TextButton, 3> modes;
    juce::TextButton captureButton, saveButton { "Save..." }, loaderButton { "Open in IR Loader" };
    IRPicture picture { captureAccent };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String saveError;
    int shownVersion = -1;
};

juce::AudioProcessorEditor* IRCaptureNode::createEditor()
{
    return new IRCaptureEditor (*this);
}
