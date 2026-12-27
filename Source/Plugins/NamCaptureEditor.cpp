// The NAM Capture's window: Capture (Cancel, meanwhile), how far it's got, how close the model came,
// and Open in NAM Loader. Every one shows the app's one capture, whichever it was started from.

#include "NamCaptureNode.h"
#include "ScalingEditor.h"
#include "Faceplate.h"
#include "../UI/CurveColours.h"
#include "../UI/CurveFolders.h"

namespace
{
    const juce::Colour captureAccent { 0xffc9a227 };   // as the NAM Loader

    /** What it's doing, with a bar for how much of it is done. */
    struct ProgressPicture final : public juce::Component
    {
        void show (const juce::String& newText, const juce::String& newMore, int newPercent)
        {
            if (newText == text && newMore == more && newPercent == percent)
                return;
            text = newText;
            more = newMore;
            percent = newPercent;
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            auto area = getLocalBounds().toFloat();
            Curve::Faceplate::drawWell (g, area);
            area = area.reduced (14.0f, 10.0f);

            if (percent >= 0)
            {
                auto bar = area.removeFromBottom (14.0f).removeFromTop (6.0f);
                g.setColour (juce::Colours::white.withAlpha (0.12f));
                g.fillRoundedRectangle (bar, 3.0f);
                g.setColour (captureAccent);
                g.fillRoundedRectangle (bar.withWidth (juce::jmax (6.0f, bar.getWidth() * (float) percent / 100.0f)), 3.0f);
            }
            if (more.isNotEmpty())
            {
                g.setColour (Curve::Colours::dimText);
                g.setFont (juce::FontOptions (12.0f));
                g.drawFittedText (more, area.removeFromBottom (area.getHeight() * 0.45f).toNearestInt(), juce::Justification::centredTop, 1);
                g.setColour (Curve::Colours::text);
                g.setFont (juce::FontOptions (15.0f));
                g.drawFittedText (text, area.toNearestInt(), juce::Justification::centred, 1);
            }
            else
            {
                g.setColour (Curve::Colours::dimText);
                g.setFont (juce::FontOptions (12.0f));
                g.drawFittedText (text, area.toNearestInt(), juce::Justification::centred, 3);
            }
        }

        juce::String text, more;
        int percent = -1;
    };
}

//==============================================================================
class NamCaptureEditor final : public Curve::ScalingEditor,
                               private juce::ChangeListener,
                               private juce::Timer
{
public:
    explicit NamCaptureEditor (NamCaptureNode& owner)
        : ScalingEditor (owner, baseWidth, baseHeight, Bypass::none),
          node (owner), capture (NamCapture::get())
    {
        titleLabel.setText ("NAM Capture", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
        titleLabel.setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (titleLabel);

        captureButton.onClick = [this]
        {
            if (capture.isBusy())
                capture.cancel();
            else
                chooseFile();
        };
        anywayButton.setTooltip ("Make a model even so");
        anywayButton.onClick = [this] { capture.trainAnyway(); };
        loaderButton.setTooltip ("Add a NAM Loader that plays the model");
        loaderButton.onClick = [this]
        {
            if (node.openInLoader != nullptr)
                node.openInLoader (capture.getFile());
        };
        for (auto* b : { &captureButton, &anywayButton, &loaderButton })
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

        capture.addChangeListener (this);
        refresh();
        startTimerHz (4);
        setAccent (captureAccent);
        openAtBaseSize();
    }

    ~NamCaptureEditor() override
    {
        // The capture's deleted with the app's other singletons, by when windows have closed
        capture.removeChangeListener (this);
        node.editorBeingDeleted (this);
    }

    void layoutContent() override
    {
        namespace L = Curve::Faceplate::Layout;
        const int width = content.getWidth();
        titleLabel.setBounds (L::title (width));
        picture.setBounds (L::well (width, 40, 92));
        verdict.setBounds (10, 138, width - 20, 34);
        details.setBounds (10, 172, width - 20, 18);
        loaderButton.setBounds (width - 14 - 150, 198, 150, 24);
        anywayButton.setBounds (loaderButton.getBounds());
        captureButton.setBounds (loaderButton.getX() - 8 - 100, 198, 100, 24);
    }

private:
    static constexpr int baseWidth = 440, baseHeight = 234;
    using Stage = NamCapture::Stage;

    /** First, as nobody has to wait for the end then. */
    void chooseFile()
    {
        if (node.getSource == nullptr)
            return;
        const auto source = node.getSource();
        if (source.error.isNotEmpty())
        {
            capture.fail (source.error);
            return;
        }

        auto name = juce::File::createLegalFileName (source.getChainName());
        if (name.isEmpty())
            name = "Model";
        const auto folder = CurveFolders::get (CurveFolders::Kind::namModels);
        chooser = std::make_unique<juce::FileChooser> ("Save Model As", folder.getNonexistentChildFile (name, ".nam"), "*.nam");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safeThis = SafePointer<NamCaptureEditor> (this)] (const juce::FileChooser& fc)
                              {
                                  // As the plug-ins are now, with the dialog closed
                                  if (safeThis != nullptr && fc.getResult() != juce::File() && safeThis->node.getSource != nullptr)
                                      safeThis->capture.start (safeThis->node.getSource(), fc.getResult().withFileExtension ("nam"));
                              });
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void timerCallback() override                                   { showStage(); }

    void refresh()
    {
        const auto stage = capture.getStage();
        const bool busy = capture.isBusy(), can = capture.whyNot().isEmpty();
        captureButton.setButtonText (busy ? "Cancel" : "Capture...");
        captureButton.setTooltip (busy ? "Stop capturing" : "Make a model of the plug-ins between the output and input");
        captureButton.setEnabled (busy || can);
        anywayButton.setVisible (stage == Stage::asking);
        loaderButton.setVisible (stage != Stage::asking);
        loaderButton.setEnabled (stage == Stage::done);
        showStage();
    }

    void showStage()
    {
        const int percent = juce::roundToInt (capture.getProgress() * 100.0);
        juce::String text, more;
        bool warns = false;

        switch (capture.getStage())
        {
            case Stage::idle:
            {
                const auto why = capture.whyNot();
                picture.show (why.isNotEmpty() ? why : juce::String ("Connect NAM Capture's output to the first plug-in,\nand the last plug-in's output back to it"), {}, -1);
                if (why.isEmpty())
                {
                    warns = NamCapture::hasDroppedOutLately();
                    text = warns ? "The audio has dropped out lately. Training can make that worse." : "Takes some minutes. You can close the window meanwhile.";
                }
                break;
            }
            case Stage::playing:
                picture.show ("Playing the test sound", "Step 1 of 2", percent);
                text = "You don't hear it, as it plays through copies of the plug-ins.";
                break;
            case Stage::asking:
                warns = true;
                picture.show ("A model can't hold all of this chain", "Train it anyway?", -1);
                text = capture.changesOverTime() && capture.ringsOn() ? "It changes over time, and rings on as a reverb or delay does. The model leaves both out."
                     : capture.changesOverTime()                      ? "It changes over time, as a tremolo or chorus does. The model leaves that out."
                                                                      : "It rings on, as a reverb or delay does. The model leaves that out.";
                break;
            case Stage::training:
                picture.show ("Training", "Step 2 of 2" + describeTimeLeft(), percent);
                text = "You can close the window, or load another preset, meanwhile.";
                break;
            case Stage::failed:
                picture.show (capture.getError(), {}, -1);
                break;
            case Stage::done:
            {
                const double db = capture.getErrorDb();
                picture.show ("Model ready", capture.getFile().getFileName(), -1);
                warns = db > -10.0 || capture.wasSavedElsewhere();
                text = db < -20.0 ? "Very close to the plug-ins."
                     : db < -14.5 ? "Close to the plug-ins."
                     : db < -10.0 ? "Like the plug-ins, but you may hear a difference."
                                  : "Not close to the plug-ins. A model may not suit them.";
                text << "\nDifference: " << juce::roundToInt (db) << " dB (lower is better).";
                more = capture.wasSavedElsewhere() ? "The folder you chose couldn't be written to. Saved in Documents instead."
                                                   : "Saved in " + capture.getFile().getParentDirectory().getFileName();
                break;
            }
        }

        verdict.setText (text, juce::dontSendNotification);
        verdict.setColour (juce::Label::textColourId, warns ? juce::Colours::orange : Curve::Colours::text);
        details.setText (more, juce::dontSendNotification);
    }

    juce::String describeTimeLeft() const
    {
        const double seconds = capture.getSecondsLeft();
        if (seconds < 0.0)
            return {};
        const int minutes = (int) std::ceil (seconds / 60.0);
        return juce::String::fromUTF8 ("  \xc2\xb7  ") + (minutes <= 1 ? juce::String ("Less than a minute left") : "About " + juce::String (minutes) + " minutes left");
    }

    NamCaptureNode& node;
    NamCapture& capture;
    juce::Label titleLabel, verdict, details;
    juce::TextButton captureButton, anywayButton { "Train Anyway" }, loaderButton { "Open in NAM Loader" };
    ProgressPicture picture;
    std::unique_ptr<juce::FileChooser> chooser;
};

juce::AudioProcessorEditor* NamCaptureNode::createEditor()
{
    return new NamCaptureEditor (*this);
}
