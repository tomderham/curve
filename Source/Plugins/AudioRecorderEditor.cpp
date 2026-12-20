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

#include "AudioRecorderNode.h"
#include "DrawnState.h"
#include "../UI/CurveFolders.h"
#include "../UI/CurveColours.h"
#include "../UI/ZoomableEditor.h"
#include <tuple>

namespace
{
    juce::String formatTime (double seconds)
    {
        const auto total = juce::jmax (0.0, seconds);
        const auto mins = (int) (total / 60.0);
        const auto secs = total - mins * 60.0;
        return juce::String::formatted ("%02d:%04.1f", mins, secs);
    }
}

//==============================================================================
/*  The recorder's window: a record button, what it's doing and for how long, a scrolling waveform of
    what it hears, its options as a form, and the last recording, to open, drag out, rename, show or
    move to the Trash.
*/
class AudioRecorderEditor final : public juce::AudioProcessorEditor,
                                  public Curve::ZoomableEditor,
                                  public juce::DragAndDropContainer,
                                  private juce::Timer
{
public:
    explicit AudioRecorderEditor (AudioRecorderNode& owner)
        : AudioProcessorEditor (owner), recorder (owner)
    {
        recordButton.onClick = [this]
        {
            // Through the parameter, so the button can be MIDI learned
            auto& record = recorder.getRecordParameter();
            record.beginChangeGesture();
            record.set (recorder.isRecording() ? 0.0f : 1.0f);
            record.endChangeGesture();
        };
        recordButton.isRecording = [this] { return recorder.isRecording(); };
        addAndMakeVisible (recordButton);

        statusLabel.setFont (juce::FontOptions (16.0f, juce::Font::bold));
        detailLabel.setFont (juce::FontOptions (12.5f));
        detailLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);

        // In figures of one width, so it doesn't jitter as it counts
        timeLabel.setFont (juce::FontOptions (30.0f).withStyle ("Light").withFeatureEnabled ("tnum"));
        timeLabel.setJustificationType (juce::Justification::centredRight);

        for (auto* l : { &statusLabel, &timeLabel, &detailLabel })
        {
            l->setBorderSize ({});
            addAndMakeVisible (l);
        }

        // The form: a label down the left of each row
        for (auto [label, text] : { std::pair { &nameLabel, "Name" }, { &formatLabel, "Format" },
                                    { &includeLabel, "Pre-roll" }, { &autoLabel, "Auto" } })
        {
            label->setText (text, juce::dontSendNotification);
            label->setFont (juce::FontOptions (13.0f));
            label->setColour (juce::Label::textColourId, Curve::Colours::dimText);
            label->setJustificationType (juce::Justification::centredRight);
            addAndMakeVisible (label);
        }

        nameEditor.setTextToShowWhenEmpty ("Curve Recording YYYY-MM-DD HH.MM.SS", Curve::Colours::dimText.withAlpha (0.7f));
        nameEditor.setFont (juce::FontOptions (13.5f));
        nameEditor.setIndents (8, 5);
        nameEditor.setTooltip ("Recordings are named this, numbered: Verse 1, Verse 2... Left empty, they're named Curve Recording and the date and time");
        nameEditor.setText (recorder.getFileName(), juce::dontSendNotification);
        nameEditor.onTextChange = [this] { recorder.setFileName (nameEditor.getText()); };
        nameEditor.onReturnKey = [] { juce::Component::unfocusAllComponents(); };
        addAndMakeVisible (nameEditor);

        formatBox.addItemList (AudioRecorderNode::getFormatNames(), 1);
        formatBox.setTooltip ("Audio file format. WAV and AIFF are uncompressed; FLAC is lossless at about half the size");
        formatBox.onChange = [this]
        {
            recorder.setFormat ((AudioRecorderNode::Format) formatBox.getSelectedItemIndex());
        };
        addAndMakeVisible (formatBox);

        normalizeSwitch.setButtonText ("Normalize");
        normalizeSwitch.setTooltip ("Save each recording with its loudest peak at -1 dBFS, once it stops");
        normalizeSwitch.onClick = [this] { recorder.setNormalize (normalizeSwitch.getToggleState()); };
        addAndMakeVisible (normalizeSwitch);

        includeBox.addItemList ({ "Off", "10 Seconds", "30 Seconds", "60 Seconds" }, 1);
        includeBox.setTooltip ("Keeps the last minute of audio, so a recording can start up to 60 seconds before you press Record");
        includeBox.onChange = [this]
        {
            static const int seconds[] = { 0, 10, 30, 60 };
            recorder.setHistorySeconds (seconds[juce::jlimit (0, 3, includeBox.getSelectedItemIndex())]);
        };
        addAndMakeVisible (includeBox);

        autoSwitch.setButtonText ("Start on sound, stop after");
        autoSwitch.setClickingTogglesState (false);
        autoSwitch.setTooltip ("Start recording when sound begins, including any pre-roll, and stop after the chosen length of silence (MIDI-learnable)");
        autoSwitch.onClick = [this]
        {
            auto& p = recorder.getAutoParameter();
            p.beginChangeGesture();
            p.set (p.isOn() ? 0.0f : 1.0f);
            p.endChangeGesture();
        };
        addAndMakeVisible (autoSwitch);

        silenceBox.addItemList ({ "2 s", "5 s", "10 s", "30 s", "60 s" }, 1);
        silenceBox.setTooltip ("Length of silence before an automatic recording stops");
        silenceBox.onChange = [this]
        {
            static const int seconds[] = { 2, 5, 10, 30, 60 };
            recorder.setSilenceSeconds (seconds[juce::jlimit (0, 4, silenceBox.getSelectedItemIndex())]);
        };
        addAndMakeVisible (silenceBox);

        silenceLabel.setText ("of silence", juce::dontSendNotification);
        silenceLabel.setFont (juce::FontOptions (13.0f));
        addAndMakeVisible (silenceLabel);

        recentHeader.setText ("LAST RECORDING", juce::dontSendNotification);
        recentHeader.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        recentHeader.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        recentHeader.setBorderSize ({});
        addAndMakeVisible (recentHeader);

        revealFolder.setButtonText ("Show in Finder");
        revealFolder.setTooltip ("Show the last recording, or the recordings folder (set in Preferences > Files), in Finder");
        revealFolder.onClick = [this]
        {
            if (lastRow.file.existsAsFile())
                lastRow.file.revealToUser();
            else
                CurveFolders::get (CurveFolders::Kind::recordings).revealToUser();
        };
        addAndMakeVisible (revealFolder);

        lastRow.setTooltip ("Double-click to open, drag to another app, or right-click for options");
        addAndMakeVisible (lastRow);

        refreshOptions();
        refreshRecent();
        update();

        setResizable (true, false);
        setResizeLimits (260, 90, 1200, 900);
        setSize (getZoomSize().x, getZoomSize().y);
        startTimerHz (30);
    }

    ~AudioRecorderEditor() override
    {
        stopTimer();
        recorder.editorBeingDeleted (this);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Curve::Colours::canvas);

        // The waveform: what it's heard lately, newest at the right, red while recording
        const auto area = waveformArea.toFloat();

        if (waveformArea.getHeight() < 12 || peaks.empty())
            return;

        g.setColour (Curve::Colours::surface);
        g.fillRoundedRectangle (area, 8.0f);

        const auto inner = area.reduced (6.0f, 6.0f);
        const auto mid = inner.getCentreY();
        const auto columnWidth = inner.getWidth() / (float) peaks.size();

        g.setColour (Curve::Colours::edge.withAlpha (0.6f));
        g.fillRect (inner.getX(), mid - 0.5f, inner.getWidth(), 1.0f);

        for (size_t i = 0; i < peaks.size(); ++i)
        {
            const auto& column = peaks[(peakIndex + i) % peaks.size()];

            if (column.level <= 0.0f)
                continue;

            const auto height = columnHeight (column.level, inner.getHeight());

            g.setColour (column.recorded ? Curve::Colours::danger.withAlpha (0.9f) : Curve::Colours::dimText.withAlpha (0.5f));
            g.fillRoundedRectangle (inner.getX() + (float) i * columnWidth, mid - height,
                                    juce::jmax (1.0f, columnWidth - 1.0f), height * 2.0f, 0.75f);
        }

        // The options, as a card
        if (! isCompact)
        {
            g.setColour (Curve::Colours::surface);
            g.fillRoundedRectangle (formArea.toFloat(), 8.0f);
        }
    }

    // Zoomed, and as it first opens: every control showing, at its normal size
    juce::Point<int> getZoomSize() const override   { return { 500, 440 }; }

    void resized() override
    {
        isCompact = getWidth() < fullWidth || getHeight() < fullHeight;

        for (auto* c : std::initializer_list<juce::Component*> { &nameLabel, &formatLabel, &includeLabel, &autoLabel, &silenceLabel,
                                                                &nameEditor, &includeBox, &silenceBox, &formatBox, &autoSwitch, &normalizeSwitch,
                                                                &revealFolder, &recentHeader, &lastRow })
            c->setVisible (! isCompact);

        if (isCompact)
        {
            layOutCompact();
            return;
        }

        timeLabel.setFont (juce::FontOptions (30.0f).withStyle ("Light").withFeatureEnabled ("tnum"));
        detailLabel.setVisible (true);
        auto r = getLocalBounds().reduced (18, 16);

        auto top = r.removeFromTop (60);
        recordButton.setBounds (top.removeFromLeft (60));
        top.removeFromLeft (14);
        timeLabel.setBounds (top.removeFromRight (150));
        top.removeFromRight (8);
        statusLabel.setBounds (top.removeFromTop (30).withTrimmedTop (6));
        detailLabel.setBounds (top.removeFromTop (22));

        r.removeFromTop (14);
        // Taller, the waveform takes the extra height, so there's no empty space under the rest
        constexpr int formHeight = 4 * rowHeight + 20, belowWaveform = 14 + formHeight + 16 + 26 + 6 + 40;
        waveformArea = r.removeFromTop (juce::jmax (60, r.getHeight() - belowWaveform));

        r.removeFromTop (14);
        formArea = r.removeFromTop (formHeight);
        auto form = formArea.reduced (14, 10);

        const auto row = [&form] (juce::Label& label)
        {
            auto line = form.removeFromTop (rowHeight);
            label.setBounds (line.removeFromLeft (labelWidth));
            line.removeFromLeft (10);
            return line.withSizeKeepingCentre (line.getWidth(), 26);
        };

        nameEditor.setBounds (row (nameLabel));
        // The format, then whether it's normalized, on one line
        auto formatRow = row (formatLabel);
        normalizeSwitch.setBounds (formatRow.withWidth (200));
        getLookAndFeel().changeToggleButtonWidthToFitText (normalizeSwitch);
        const auto switchWidth = normalizeSwitch.getWidth();
        formatBox.setBounds (formatRow.removeFromLeft (juce::jmin (180, formatRow.getWidth() - switchWidth - 12)));
        formatRow.removeFromLeft (12);
        normalizeSwitch.setBounds (formatRow.removeFromLeft (switchWidth));
        includeBox.setBounds (row (includeLabel).withWidth (250));

        auto autoRow = row (autoLabel);
        // Only as wide as its words, so they stay on one line and run straight on into the
        // silence box and "of silence", as one sentence
        autoSwitch.setBounds (autoRow.withWidth (250));
        getLookAndFeel().changeToggleButtonWidthToFitText (autoSwitch);
        autoSwitch.setBounds (autoRow.removeFromLeft (juce::jmin (autoSwitch.getWidth(), autoRow.getWidth() - 150)));
        autoRow.removeFromLeft (6);
        silenceBox.setBounds (autoRow.removeFromLeft (70));
        autoRow.removeFromLeft (6);
        silenceLabel.setBounds (autoRow);

        r.removeFromTop (16);
        auto header = r.removeFromTop (26);
        revealFolder.setBounds (header.removeFromRight (116));
        recentHeader.setBounds (header);
        r.removeFromTop (6);
        lastRow.setBounds (r.removeFromTop (40));
    }

private:
    static constexpr int rowHeight = 34, labelWidth = 58;

    // Below this, only the record button, what it's doing, the time and, with room, the waveform.
    // The options are back as soon as there's room for them
    static constexpr int fullWidth = 440, fullHeight = 440;
    bool isCompact = false;

    void layOutCompact()
    {
        auto r = getLocalBounds().reduced (12, 10);

        // With room under the top row, what it's heard lately
        auto top = r.removeFromTop (juce::jmin (r.getHeight(), 64));
        r.removeFromTop (8);
        waveformArea = r.getHeight() >= 24 ? r : juce::Rectangle<int>();
        formArea = {};

        recordButton.setBounds (top.removeFromLeft (top.getHeight()));
        top.removeFromLeft (12);

        timeLabel.setFont (juce::FontOptions (juce::jmin (30.0f, (float) top.getHeight() * 0.45f)).withStyle ("Light").withFeatureEnabled ("tnum"));
        timeLabel.setBounds (top.removeFromRight (juce::jmin (120, top.getWidth() / 2)));
        top.removeFromRight (6);

        const auto withDetail = top.getHeight() >= 44;
        detailLabel.setVisible (withDetail);
        statusLabel.setBounds (withDetail ? top.removeFromTop (top.getHeight() / 2).withTrimmedTop (2) : top);
        detailLabel.setBounds (top);
    }

    //==============================================================================
    struct RecordButton final : public juce::Button
    {
        RecordButton() : Button ("Record") { setTooltip ("Start or stop recording (MIDI-learnable)"); }
        std::function<bool()> isRecording;
        float pulse = 0.0f;

        void paintButton (juce::Graphics& g, bool highlighted, bool down) override
        {
            const auto bounds = getLocalBounds().toFloat().reduced (2.0f);
            const bool recording = isRecording != nullptr && isRecording();

            // A ring, then a red dot to record, or a square to stop, that pulses while recording
            g.setColour (juce::Colours::white.withAlpha (highlighted ? 0.35f : 0.22f));
            g.drawEllipse (bounds.reduced (1.5f), 3.0f);

            auto red = Curve::Colours::danger.withMultipliedBrightness (down ? 0.8f : 1.0f);

            if (recording)
            {
                g.setColour (red.withAlpha (0.25f + 0.25f * pulse));
                g.fillEllipse (bounds.reduced (6.0f));
                g.setColour (red);
                g.fillRoundedRectangle (bounds.withSizeKeepingCentre (bounds.getWidth() * 0.36f, bounds.getHeight() * 0.36f), 4.0f);
            }
            else
            {
                g.setColour (red);
                g.fillEllipse (bounds.reduced (bounds.getWidth() * 0.22f));
            }
        }
    };

    struct Peak { float level = 0.0f; bool recorded = false; };

    // Half a column's height. Louder is taller, over the top 30 dB: quiet playing still shows, and
    // a few dB below full scale looks it, rather than nearly full as on a meter's 60 dB scale.
    // -6 dB is four fifths of the height, -15 dB half
    static float columnHeight (float level, float innerHeight)
    {
        if (level <= 0.0f)
            return 0.0f;

        const auto db = juce::jmin (0.0f, juce::Decibels::gainToDecibels (level, -waveformRangeDb));
        return juce::jmax (1.0f, (db + waveformRangeDb) / waveformRangeDb * innerHeight * 0.5f);
    }

    void timerCallback() override
    {
        // One column of the waveform per tick
        peaks[peakIndex] = { recorder.readPeak(), recorder.isRecording() };
        peakIndex = (peakIndex + 1) % peaks.size();

        // The button pulses only while recording
        if (const bool rec = recorder.isRecording(); rec || rec != buttonShowedRecording)
        {
            buttonShowedRecording = rec;
            recordButton.pulse = 0.5f + 0.5f * std::sin ((float) juce::Time::getMillisecondCounter() * 0.006f);
            recordButton.repaint();
        }

        update();

        // The waveform scrolls, but only when that shows: not while it's silent, or columns too quiet
        // to be more than a line are all it has
        if (waveformArea.getHeight() >= 12)
        {
            const auto inner = waveformArea.toFloat().reduced (6.0f, 6.0f);

            for (size_t i = 0; i < peaks.size(); ++i)
            {
                const auto& column = peaks[(peakIndex + i) % peaks.size()];
                waveDrawn.add (columnHeight (column.level, inner.getHeight()), 0.25);
                waveDrawn.add (column.recorded && column.level > 0.0f);
            }

            if (waveDrawn.changed())
                repaint (waveformArea);
        }

        // A scene switch sets the node's options in place, with its window open: shown as it has
        // them. The name isn't while it's being typed
        if (const auto options = std::tuple (recorder.getHistorySeconds(), recorder.getSilenceSeconds(), (int) recorder.getFormat(), recorder.getNormalize());
            options != shownOptions)
        {
            shownOptions = options;
            refreshOptions();
        }

        if (! nameEditor.hasKeyboardFocus (true) && nameEditor.getText() != recorder.getFileName())
            nameEditor.setText (recorder.getFileName(), juce::dontSendNotification);

        // A recording just finished, or finished being normalized: it's the last one
        const auto normalizing = recorder.getNormalizeProgress() >= 0.0f;

        if (wasRecording != recorder.isRecording() || wasNormalizing != normalizing)
            refreshRecent();

        wasRecording = recorder.isRecording();
        wasNormalizing = normalizing;
    }

    void update()
    {
        const auto sampleRate = recorder.getRecorderSampleRate();
        const bool rec = recorder.isRecording();
        const bool autoOn = recorder.getAutoParameter().isOn();

        const auto error = rec ? juce::String() : recorder.getWriteError();
        const auto progress = rec ? -1.0f : recorder.getNormalizeProgress();
        const bool normalizing = progress >= 0.0f;

        statusLabel.setText (rec ? "Recording" : normalizing ? "Normalizing"
                                 : error.isNotEmpty() ? recorder.getWriteErrorTitle() : autoOn ? "Waiting for sound" : "Ready to record",
                             juce::dontSendNotification);
        statusLabel.setColour (juce::Label::textColourId, rec || (error.isNotEmpty() && ! normalizing) ? Curve::Colours::danger
                                                          : autoOn && ! normalizing ? Curve::Colours::warning : Curve::Colours::text);
        statusLabel.setTooltip (error);
        detailLabel.setTooltip (normalizing ? juce::String() : error); // It may not fit

        timeLabel.setText (formatTime (rec ? (double) recorder.getRecordedSampleCount() / sampleRate : 0.0), juce::dontSendNotification);
        timeLabel.setColour (juce::Label::textColourId, rec ? Curve::Colours::text : Curve::Colours::dimText);

        const auto numChannels = recorder.getMainBusNumInputChannels();
        const auto channels = numChannels == 1 ? juce::String ("Mono") : numChannels == 2 ? juce::String ("Stereo") : juce::String (numChannels) + " channels";
        const auto dot = "  " + juce::String::fromUTF8 ("\xc2\xb7") + "  ";
        detailLabel.setText (rec ? recorder.getLastRecordedFile().getFileName()
                                 : normalizing ? recorder.getNormalizingFile().getFileName() + dot + juce::String (juce::roundToInt (progress * 100.0f)) + "%"
                                 : error.isNotEmpty() ? error
                                 : channels + dot + juce::String (sampleRate / 1000.0, 1) + " kHz",
                             juce::dontSendNotification);

        autoSwitch.setToggleState (autoOn, juce::dontSendNotification);

        // Not while recording: the file's name and format are set, and what's kept is being written
        for (auto* c : std::initializer_list<juce::Component*> { &nameEditor, &formatBox, &normalizeSwitch, &includeBox })
            c->setEnabled (! rec);
    }

    std::tuple<int, int, int, bool> shownOptions { -1, -1, -1, false };

    void refreshOptions()
    {
        static const int historyChoices[] = { 0, 10, 30, 60 };
        static const int silenceChoices[] = { 2, 5, 10, 30, 60 };

        for (int i = 0; i < 4; ++i)
            if (historyChoices[i] == recorder.getHistorySeconds())
                includeBox.setSelectedItemIndex (i, juce::dontSendNotification);

        for (int i = 0; i < 5; ++i)
            if (silenceChoices[i] == recorder.getSilenceSeconds())
                silenceBox.setSelectedItemIndex (i, juce::dontSendNotification);

        formatBox.setSelectedItemIndex ((int) recorder.getFormat(), juce::dontSendNotification);
        normalizeSwitch.setToggleState (recorder.getNormalize(), juce::dontSendNotification);
    }

    // The last recording made, by any recorder, even before Curve was last opened
    void refreshRecent()
    {
        lastRow.file = AudioRecorderNode::getRecentRecordings()[0];
        lastRow.repaint();
    }

    //==============================================================================
    // The last recording, to open, drag into another app, rename, show, or move to the Trash
    struct RecordingRow final : public juce::Component,
                                public juce::SettableTooltipClient
    {
        explicit RecordingRow (AudioRecorderEditor& e) : editor (e) {}

        AudioRecorderEditor& editor;
        juce::File file;

        void paint (juce::Graphics& g) override
        {
            g.setColour (Curve::Colours::surface);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);

            auto r = getLocalBounds().reduced (12, 0);

            if (! file.existsAsFile())
            {
                g.setFont (juce::FontOptions (13.0f));
                g.setColour (Curve::Colours::dimText);
                g.drawText ("No recordings yet", r, juce::Justification::centredLeft);
                return;
            }

            const auto modified = file.getLastModificationTime();
            const auto isToday = modified.toString (true, false) == juce::Time::getCurrentTime().toString (true, false);

            g.setFont (juce::FontOptions (12.0f).withFeatureEnabled ("tnum"));
            g.setColour (Curve::Colours::dimText);
            g.drawText (modified.formatted (isToday ? "Today %H:%M" : "%d %b %H:%M"), r.removeFromRight (90), juce::Justification::centredRight);
            g.drawText (juce::File::descriptionOfSizeInBytes (file.getSize()), r.removeFromRight (70), juce::Justification::centredRight);
            r.removeFromRight (10);

            g.setFont (juce::FontOptions (13.5f));
            g.setColour (file.existsAsFile() ? Curve::Colours::text : Curve::Colours::dimText);
            g.drawText (file.getFileName(), r, juce::Justification::centredLeft, true);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu() && file.existsAsFile())
                editor.showRecordingMenu (file);
        }

        void mouseDoubleClick (const juce::MouseEvent&) override
        {
            if (file.existsAsFile())
                file.startAsProcess();
        }

        // Into a DAW, the Finder, or the Player
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! dragging && e.getDistanceFromDragStart() > 4 && file.existsAsFile())
            {
                dragging = true;
                // The row may be gone when the drag ends, e.g. the window closed meanwhile
                juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this,
                                                                            [safeThis = SafePointer<RecordingRow> (this)]
                                                                            {
                                                                                if (safeThis != nullptr)
                                                                                    safeThis->dragging = false;
                                                                            });
            }
        }

        void mouseUp (const juce::MouseEvent&) override { dragging = false; }

        bool dragging = false;
    };

    void showRecordingMenu (const juce::File& file)
    {
        juce::PopupMenu menu;
        menu.addItem ("Open", file.existsAsFile(), false, [file] { file.startAsProcess(); });
        menu.addItem ("Show in Finder", file.existsAsFile(), false, [file] { file.revealToUser(); });
        menu.addItem ("Rename...", file.existsAsFile(), false, [this, file] { rename (file); });
        menu.addSeparator();
        menu.addItem ("Move to Trash", file.existsAsFile(), false, [this, file]
        {
            file.moveToTrash();
            AudioRecorderNode::forgetRecording (file);
            refreshRecent();
        });

        menu.showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (*this));
    }

    void rename (const juce::File& file)
    {
        renameWindow = std::make_unique<juce::AlertWindow> ("Rename Recording", juce::String(), juce::MessageBoxIconType::NoIcon, this);
        renameWindow->addTextEditor ("name", file.getFileNameWithoutExtension());
        renameWindow->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
        renameWindow->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

        renameWindow->enterModalState (true, juce::ModalCallbackFunction::create ([safeThis = SafePointer<AudioRecorderEditor> (this), file] (int result)
        {
            if (safeThis == nullptr || safeThis->renameWindow == nullptr)
                return;

            const auto name = safeThis->renameWindow->getTextEditorContents ("name");
            safeThis->renameWindow.reset();

            if (result != 1)
                return;

            if (AudioRecorderNode::renameRecording (file, name))
                safeThis->refreshRecent();
            else
            {
                juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't Rename the Recording",
                                                             "A file with that name may already be in its folder.");
            }
        }), false);

        // JUCE gives a dialog's buttons the focus first; the field takes it, and its text selected, so typing replaces it
        renameWindow->getTextEditor ("name")->grabKeyboardFocus();
    }

    AudioRecorderNode& recorder;
    RecordButton recordButton;
    juce::Label statusLabel, timeLabel, detailLabel, recentHeader;
    juce::Label nameLabel, formatLabel, includeLabel, autoLabel, silenceLabel;
    juce::TextEditor nameEditor;
    juce::ComboBox includeBox, silenceBox, formatBox;
    juce::ToggleButton autoSwitch, normalizeSwitch;
    juce::TextButton revealFolder;
    RecordingRow lastRow { *this };
    std::unique_ptr<juce::AlertWindow> renameWindow;

    juce::Rectangle<int> waveformArea, formArea;
    static constexpr float waveformRangeDb = 30.0f;
    std::array<Peak, 240> peaks {}; // 8 seconds at 30 a second
    DrawnState waveDrawn;
    bool buttonShowedRecording = false;
    size_t peakIndex = 0;
    bool wasRecording = false, wasNormalizing = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioRecorderEditor)
};

//==============================================================================
juce::AudioProcessorEditor* AudioRecorderNode::createEditor()
{
    return new AudioRecorderEditor (*this);
}
