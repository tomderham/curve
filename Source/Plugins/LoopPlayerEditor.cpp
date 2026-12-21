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


// The Loop Player's window: a browser of the loops in the user's loop folders, the pitch and tempo
// of what plays, and eight slots (shown when wanted). Filters (search, kind, tempo, key, pack, loops
// or one-shots) over a list sorted by how near each loop is to the Transport's tempo; a click plays a
// loop, round and round until it's stopped or another is chosen. Under the top bar, the pitch and
// tempo of what plays: synced to the Transport (whose tempo is set there too), or at the loop's own
// tempo, faster or slower. A loop goes into a slot by dragging it there, or from its menu; a click
// on a slot plays it, on the launch setting. The folders, and the analysis used, are in a panel
// opened from Folders.

#include "LoopPlayerNode.h"
#include "DrawnState.h"
#include "../Loops/LoopLibrary.h"
#include "../UI/CurveColours.h"
#include "../UI/TransportControls.h"
#include "../UI/ZoomableEditor.h"

PluginGraph* getCurrentPluginGraph();
MidiControlEngine* getCurrentMidiEngine();

namespace
{
    using Loops::Kind;
    using Loops::Source;
    using Entry = Loops::LoopIndex::Entry;

    // Columns
    enum Column { nameColumn = 1, packColumn, kindColumn, tempoColumn, fitColumn, keyColumn, barsColumn, typeColumn };

    // The browser's state, as kept with the preset (see LoopPlayerNode::getBrowserState())
    const juce::Identifier searchId ("search"), kindId ("kind"), packId ("pack"), keyId ("key"), showId ("show"),
                           tempoId ("tempo"), tempoLowId ("tempoLow"), tempoHighId ("tempoHigh"), showSlotsId ("showSlots"),
                           sortId ("sort"), sortForwardsId ("sortForwards"), rootId ("root"), pathId ("path"), foldersId ("folders");

    // What's shown
    enum class Show { loops, all, oneShots, oneShotsByDawOnly };

    // The tempo filter: any, within a share of the Transport's tempo, or a range
    enum class TempoFilter { any, near5, near10, near20, range };

    constexpr Kind kinds[] { Kind::fullKit, Kind::kickAndSnare, Kind::kick, Kind::snare, Kind::hats, Kind::cymbals,
                             Kind::percussion, Kind::top, Kind::fill, Kind::pitched, Kind::effects, Kind::unknown };

    // A kind filter: -1 any, -2 any drums, otherwise a Kind
    constexpr int anyKind = -1, anyDrums = -2;

    juce::String capitalized (const juce::String& s)
    {
        return s.substring (0, 1).toUpperCase() + s.substring (1);
    }

    juce::String sourceShortName (Source s)
    {
        switch (s)
        {
            case Source::fileName:       return "name";
            case Source::folderName:     return "folder";
            case Source::acidChunk:      return "acid";
            case Source::appleLoopChunk: return "Apple Loop";
            case Source::length:         return "length";
            case Source::dawFile:        return "Logic grid";
            case Source::dawDatabase:    return "Logic";
            case Source::systemAnalysis: return "system";
            case Source::detected:       return "detected";
            case Source::none:           break;
        }

        return {};
    }

    juce::String noteName (double midi)
    {
        static const char* names[] { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        const auto n = juce::roundToInt (midi);
        auto text = juce::String (names[((n % 12) + 12) % 12]) + juce::String (n / 12 - 1);
        const auto cents = juce::roundToInt ((midi - n) * 100.0);

        if (std::abs (cents) >= 5)
            text << (cents > 0 ? " +" : " ") << cents << " cents";

        return text;
    }

    juce::String formatSemitones (double st)
    {
        if (std::abs (st) < 0.005)
            return "0 st";

        return (st > 0 ? "+" : "") + juce::String (st, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " st";
    }

    juce::String formatTempo (double bpm)
    {
        return std::abs (bpm - std::round (bpm)) < 0.05 ? juce::String (juce::roundToInt (bpm)) : juce::String (bpm, 1);
    }

    juce::String formatBars (double bars)
    {
        if (bars <= 0.0)
            return {};

        const auto quarters = std::round (bars * 4.0) / 4.0;
        return std::abs (quarters - std::round (quarters)) < 0.01 ? juce::String (juce::roundToInt (quarters)) : juce::String (quarters, 2);
    }

    juce::String fileNameOf (const std::string& relativePath)
    {
        const auto path = juce::String::fromUTF8 (relativePath.c_str());
        return path.fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false);
    }
}

//==============================================================================
/** The library's folders: each with its state, Rescan and Remove; Add Folder...; and whether to
    use a DAW's analysis, with what it gave. */
class LoopFoldersPanel final : public juce::Component,
                               private juce::ListBoxModel
{
public:
    explicit LoopFoldersPanel (Loops::LoopLibrary& l) : library (l)
    {
        addButton.setButtonText ("Add Folder...");
        addButton.setTooltip ("Add a folder of loops; its files aren't changed");
        addButton.onClick = [this] { chooseFolder(); };
        addAndMakeVisible (addButton);

        rescanButton.setButtonText ("Rescan All");
        rescanButton.setTooltip ("Check the folders for new, changed or removed loops");
        rescanButton.onClick = [this] { library.rescanAll(); };
        addAndMakeVisible (rescanButton);

        dawToggle.setButtonText ("Use Logic Pro's loop analysis where it has one");
        dawToggle.setTooltip ("Fill in missing tempos, keys and labels from Logic Pro's analysis of these folders");
        dawToggle.onClick = [this] { library.setUseDawAnalysis (dawToggle.getToggleState()); };
        addAndMakeVisible (dawToggle);

        systemToggle.setButtonText ("Use the system's music analysis for tempos and keys names don't give");
        systemToggle.setTooltip ("Check detected tempos and keys with the system's analysis (slower)");
        systemToggle.onClick = [this] { library.setUseSystemAnalysis (systemToggle.getToggleState()); };
        addChildComponent (systemToggle);
        systemToggle.setVisible (Loops::LoopLibrary::isSystemAnalysisAvailable());

        list.setModel (this);
        list.setRowHeight (34);
        list.setOutlineThickness (0);
        addAndMakeVisible (list);

        update();
    }

    ~LoopFoldersPanel() override { list.setModel (nullptr); }

    void update()
    {
        dawToggle.setToggleState (library.getUseDawAnalysis(), juce::dontSendNotification);
        systemToggle.setToggleState (library.getUseSystemAnalysis(), juce::dontSendNotification);
        rescanButton.setEnabled (! library.getRoots().empty());
        list.updateContent();
        list.repaint();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (Curve::Colours::surface);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);

        g.setColour (Curve::Colours::dimText);
        g.setFont (juce::FontOptions (12.0f));
        g.drawFittedText (dawSummary(), dawSummaryArea, juce::Justification::centredLeft, 2);

        if (library.getRoots().empty())
            g.drawText ("No loop folders yet: add one to start", list.getBounds(), juce::Justification::centred);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 8);
        auto top = r.removeFromTop (26);
        addButton.setBounds (top.removeFromLeft (110));
        top.removeFromLeft (8);
        rescanButton.setBounds (top.removeFromLeft (96));

        if (systemToggle.isVisible())
            systemToggle.setBounds (r.removeFromBottom (22));

        auto bottom = r.removeFromBottom (40);
        dawToggle.setBounds (bottom.removeFromTop (22));
        dawSummaryArea = bottom.withTrimmedLeft (26);

        r.removeFromTop (6);
        r.removeFromBottom (4);
        list.setBounds (r);
    }

private:
    juce::String dawSummary() const
    {
        if (! library.getUseDawAnalysis())
            return "Not used";

        int registered = 0, analyzed = 0, current = 0, inLibrary = 0, scanned = 0;
        juce::String problem;

        for (const auto& r : library.getRoots())
        {
            if (! r->scanned || r->summary.offline)
                continue;

            ++scanned;
            registered += r->summary.dawCoverage.files;
            analyzed += r->summary.dawCoverage.analyzed;
            current += r->summary.dawCurrent;
            inLibrary += r->summary.dawCoverage.inLibrary ? 1 : 0;

            if (problem.isEmpty())
                problem = r->summary.dawProblem;
        }

        if (scanned == 0)
            return {};

        if (problem.isNotEmpty())
            return "Not available: " + problem;

        if (inLibrary == 0)
            return "These folders aren't in Logic Pro's loop library";

        return "Logic Pro knows " + juce::String (registered) + " of these files and has analyzed " + juce::String (analyzed)
             + "; " + juce::String (current) + " are unchanged since, and used";
    }

    int getNumRows() override { return (int) library.getRoots().size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool) override
    {
        const auto& roots = library.getRoots();

        if (! juce::isPositiveAndBelow (row, (int) roots.size()))
            return;

        const auto& root = *roots[(size_t) row];
        const bool online = root.isOnline();
        auto r = juce::Rectangle<int> (0, 0, width, height).reduced (8, 2);
        r.removeFromRight (150);   // the buttons

        juce::String state;

        if (! online)
            state = "Offline: not connected";
        else if (root.scanning)
            state = "Scanning... " + juce::String (root.filesSeen) + " files";
        else if (root.index != nullptr)
            state = juce::String ((int) root.index->getEntries().size()) + " audio files";

        g.setColour (online ? Curve::Colours::text : Curve::Colours::dimText);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText (root.folder.getFileName(), r.removeFromTop (17), juce::Justification::centredLeft, true);
        g.setColour (Curve::Colours::dimText);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (root.folder.getParentDirectory().getFullPathName() + "  \xc2\xb7  " + state, r, juce::Justification::centredLeft, true);
    }

    juce::Component* refreshComponentForRow (int row, bool, juce::Component* existing) override
    {
        std::unique_ptr<juce::Component> old (existing);
        const auto& roots = library.getRoots();

        if (! juce::isPositiveAndBelow (row, (int) roots.size()))
            return nullptr;

        auto* buttons = dynamic_cast<RowButtons*> (old.get());

        if (buttons == nullptr)
            buttons = new RowButtons();
        else
            old.release();

        const auto folder = roots[(size_t) row]->folder;
        buttons->rescan.onClick = [this, folder] { library.rescan (folder); };
        buttons->remove.onClick = [this, folder] { confirmRemove (folder); };
        buttons->rescan.setEnabled (roots[(size_t) row]->isOnline() && ! roots[(size_t) row]->scanning);
        return buttons;
    }

    // The buttons at a folder's right; clicks elsewhere in the row go to the list
    struct RowButtons final : public juce::Component
    {
        RowButtons()
        {
            rescan.setButtonText ("Rescan");
            remove.setButtonText ("Remove");
            remove.setTooltip ("Remove this folder from the library; its files are kept");
            addAndMakeVisible (rescan);
            addAndMakeVisible (remove);
            setInterceptsMouseClicks (false, true);
        }

        void resized() override
        {
            auto r = getLocalBounds().removeFromRight (148).reduced (0, 5);
            remove.setBounds (r.removeFromRight (70));
            r.removeFromRight (6);
            rescan.setBounds (r.removeFromRight (70));
        }

        juce::TextButton rescan, remove;
    };

    void confirmRemove (const juce::File& folder)
    {
        auto options = juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::QuestionIcon, "Remove Loop Folder",
                                                                     "Remove \"" + folder.getFileName() + "\" from the library? "
                                                                     "Its files aren't touched, and it can be added again.",
                                                                     "Remove", "Cancel", this);
        juce::AlertWindow::showAsync (options, [safe = SafePointer<LoopFoldersPanel> (this), folder] (int result)
        {
            if (safe != nullptr && result == 1)
                safe->library.removeRoot (folder);
        });
    }

    void chooseFolder()
    {
        chooser = std::make_unique<juce::FileChooser> ("Add a Folder of Loops", juce::File::getSpecialLocation (juce::File::userMusicDirectory));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [safe = SafePointer<LoopFoldersPanel> (this)] (const juce::FileChooser& fc)
                              {
                                  if (safe == nullptr || fc.getResult() == juce::File())
                                      return;

                                  if (! safe->library.addRoot (fc.getResult()))
                                      juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOk (
                                                                        juce::MessageBoxIconType::InfoIcon, "Loop Folders",
                                                                        "That folder is already in the library, or inside or holding one that is."),
                                                                    nullptr);
                              });
    }

    Loops::LoopLibrary& library;
    juce::TextButton addButton, rescanButton;
    juce::ToggleButton dawToggle, systemToggle;
    juce::ListBox list;
    juce::Rectangle<int> dawSummaryArea;
    std::unique_ptr<juce::FileChooser> chooser;
};

//==============================================================================
// Through a parameter, with a gesture, so MIDI Learn picks it up when it's clicked
static void press (InternalParameter& p)
{
    p.beginChangeGesture();
    p.setValueNotifyingHost (1.0f);
    p.endChangeGesture();
}

/** A slot: its number and loop, whether it's playing, waiting or missing, and its level. A click
    plays it (or stops it, if it's playing); a loop dragged from the list goes in it; its menu puts
    the loop chosen in the list in it, or empties it. */
class LoopSlotView final : public juce::Component,
                           public juce::DragAndDropTarget,
                           public juce::SettableTooltipClient
{
public:
    LoopSlotView (LoopPlayerNode& n, int i) : node (n), index (i)
    {
        levelSlider.setSliderStyle (juce::Slider::LinearBar);
        levelSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        levelSlider.setRange (0.0, 1.0);
        levelSlider.setColour (juce::Slider::trackColourId, Curve::Colours::accent.withAlpha (0.55f));
        levelSlider.setColour (juce::Slider::backgroundColourId, Curve::Colours::canvas);
        levelSlider.setPopupDisplayEnabled (true, true, nullptr);
        levelSlider.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + "%"; };
        levelSlider.onValueChange = [this] { node.setSlotLevel (index, (float) levelSlider.getValue()); };
        levelSlider.setTooltip ("This slot's level");
        MidiLearnable::mark (*this);
        MidiLearnable::unmark (levelSlider);   // not a parameter
        addAndMakeVisible (levelSlider);
        update();
    }

    /** The loop chosen in the list, for the menu's Put Chosen Loop Here; none if none. */
    std::function<LoopPlayerNode::Loop()> getChosenLoop;

    /** A loop dropped on it, from the list: its root and path. */
    std::function<void (int, const juce::String&, const juce::String&)> onDropped;

    /** Its menu's Pitch... item: opens the pitch settings for this slot. */
    std::function<void (int)> onEditPitch;

    void update()
    {
        if (! levelSlider.isMouseButtonDown())
            levelSlider.setValue (node.getSlot (index).level, juce::dontSendNotification);

        const auto& slot = node.getSlot (index);
        const auto status = node.getSlotStatus (index);
        juce::String tip;

        if (slot.loop.isEmpty())
            tip = "Empty: drag a loop here from the list";
        else
            tip = slot.loop.path + "\n" + (status.problem.isNotEmpty() ? status.problem : juce::String ("Click to play or stop"));

        setTooltip (tip);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto& slot = node.getSlot (index);
        const auto status = node.getSlotStatus (index);
        const bool playing = node.getPlayingSlot() == index;
        const bool queued = node.getQueuedSlot() == index;
        const bool selected = node.getSelectedSlot() == index;
        auto r = getLocalBounds().toFloat().reduced (1.0f);

        g.setColour (playing ? Curve::Colours::accent.withAlpha (0.28f) : dropping ? Curve::Colours::accent.withAlpha (0.18f) : Curve::Colours::control);
        g.fillRoundedRectangle (r, 5.0f);

        // Waiting to start: an outline that pulses
        if (queued)
        {
            const auto pulse = 0.5f + 0.5f * std::sin ((float) juce::Time::getMillisecondCounter() * 0.008f);
            g.setColour (Curve::Colours::link.withAlpha (0.35f + 0.5f * pulse));
            g.drawRoundedRectangle (r, 5.0f, 2.0f);
        }
        else if (playing)
        {
            g.setColour (Curve::Colours::link);
            g.drawRoundedRectangle (r, 5.0f, 2.0f);
        }
        else
        {
            g.setColour (selected ? Curve::Colours::dimText : Curve::Colours::edge);
            g.drawRoundedRectangle (r, 5.0f, 1.0f);
        }

        auto area = getLocalBounds().reduced (7, 4);
        area.removeFromBottom (12);   // the level

        auto top = area.removeFromTop (17);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.setColour (playing ? Curve::Colours::link : Curve::Colours::dimText);
        g.drawText (juce::String (index + 1), top.removeFromLeft (12), juce::Justification::centredLeft);

        g.setFont (juce::FontOptions (12.5f));
        g.setColour (slot.loop.isEmpty() ? Curve::Colours::dimText : Curve::Colours::text);
        g.drawText (slot.loop.isEmpty() ? juce::String ("Empty") : slot.loop.getName(), top, juce::Justification::centredLeft, true);

        g.setFont (juce::FontOptions (11.0f));
        g.setColour (status.state == LoopPlayerNode::SlotState::missing || status.state == LoopPlayerNode::SlotState::failed
                         ? Curve::Colours::danger : Curve::Colours::dimText);
        g.drawText (stateText (slot, status, playing, queued), area, juce::Justification::centredLeft, true);
    }

    void resized() override
    {
        levelSlider.setBounds (getLocalBounds().reduced (7, 4).removeFromBottom (9));
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            showMenu();
            return;
        }

        if (! getLocalBounds().contains (e.getPosition()) || e.mouseWasDraggedSinceMouseDown())
            return;

        press (node.getPlaySlotParameter (index));
    }

    bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("loop\n"); }
    void itemDragEnter (const SourceDetails&) override              { dropping = true; repaint(); }
    void itemDragExit (const SourceDetails&) override               { dropping = false; repaint(); }

    void itemDropped (const SourceDetails& d) override
    {
        dropping = false;
        const auto lines = juce::StringArray::fromLines (d.description.toString());

        if (lines.size() >= 3 && onDropped != nullptr)
            onDropped (index, lines[1], lines[2]);

        repaint();
    }

private:
    static juce::String stateText (const LoopPlayerNode::Slot& slot, const LoopPlayerNode::SlotStatus& status, bool playing, bool queued)
    {
        using State = LoopPlayerNode::SlotState;

        if (slot.loop.isEmpty())
            return {};

        switch (status.state)
        {
            case State::loading:  return "Loading...";
            case State::missing:  return "Missing";
            case State::failed:   return "Can't play";
            case State::empty:
            case State::ready:    break;
        }

        juce::String text = playing ? "Playing" : queued ? "Waiting" : juce::String();

        auto add = [&text] (const juce::String& more) { text = text.isEmpty() ? more : text + ", " + more; };

        if (! status.synced)
            add (std::abs (status.speed - 1.0) < 1.0e-4 ? juce::String ("own speed") : juce::String (juce::roundToInt (status.speed * 100.0)) + "%");
        else if (status.beats > 0.0)
        {
            const auto bars = status.beats / juce::jmax (1, slot.loop.beatsPerBar);
            add (std::abs (bars - std::round (bars)) < 0.01 ? juce::String (juce::roundToInt (bars)) + (juce::roundToInt (bars) == 1 ? " bar" : " bars")
                                                            : juce::String (juce::roundToInt (status.beats)) + " beats");
        }

        if (std::abs (status.semitones) >= 0.005)
            add ((status.semitones > 0 ? "+" : "") + juce::String (status.semitones, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " st");

        return text;
    }

    void showMenu()
    {
        const auto& slot = node.getSlot (index);
        const auto chosen = getChosenLoop != nullptr ? getChosenLoop() : LoopPlayerNode::Loop();
        const auto file = slot.loop.getFile();

        juce::PopupMenu menu;
        menu.addItem ("Put Chosen Loop Here", ! chosen.isEmpty(), false, [this, chosen] { node.setSlot (index, chosen); });
        menu.addItem (node.getPlayingSlot() == index ? "Stop" : "Play", ! slot.loop.isEmpty(), false, [this]
        {
            if (node.getPlayingSlot() == index)
                node.stop();
            else
                node.launch (index);
        });
        menu.addItem ("Pitch...", ! slot.loop.isEmpty(), false, [this] { if (onEditPitch != nullptr) onEditPitch (index); });
        menu.addItem ("Show in Finder", file.existsAsFile(), false, [file] { file.revealToUser(); });
        menu.addSeparator();
        menu.addItem ("Empty Slot", ! slot.loop.isEmpty(), false, [this] { node.setSlot (index, {}); });
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withDeletionCheck (*this));
    }

    LoopPlayerNode& node;
    const int index;
    juce::Slider levelSlider;
    bool dropping = false;
};

//==============================================================================
/** A slot's pitch, in a callout: semitones and cents of its own, and whether it follows a target:
    the song's key for pitched loops, a note for the kick on drum loops (both the node's, shared by
    every slot). Shows what's known of the loop's key or kick, and the shift it plays at. */
class LoopPitchPanel final : public juce::Component,
                             private juce::Timer
{
public:
    LoopPitchPanel (LoopPlayerNode& n, int s) : node (n), slot (s)
    {
        const auto& loop = node.getSlot (slot).loop;
        drums = Loops::isDrumKind ((Kind) loop.kind);

        title.setText (slot == LoopPlayerNode::auditionSlot ? "Pitch: " + loop.getName()
                                                            : "Slot " + juce::String (slot + 1) + " Pitch: " + loop.getName(),
                       juce::dontSendNotification);
        title.setFont (juce::FontOptions (13.5f, juce::Font::bold));
        addAndMakeVisible (title);

        auto setUp = [this] (juce::Slider& slider, juce::Label& label, const juce::String& name, double low, double high)
        {
            slider.setSliderStyle (juce::Slider::LinearHorizontal);
            slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
            slider.setRange (low, high, 1.0);
            slider.setDoubleClickReturnValue (true, 0.0);
            slider.onValueChange = [this] { node.setSlotPitch (slot, (int) semitones.getValue(), (float) cents.getValue()); showShift(); };
            addAndMakeVisible (slider);
            label.setText (name, juce::dontSendNotification);
            label.setFont (juce::FontOptions (12.5f));
            addAndMakeVisible (label);
        };

        setUp (semitones, semitonesLabel, "Semitones", -12.0, 12.0);
        setUp (cents, centsLabel, "Cents", -50.0, 50.0);
        semitones.textFromValueFunction = [] (double v) { const auto whole = juce::roundToInt (v); return (whole > 0 ? "+" : "") + juce::String (whole); };
        cents.textFromValueFunction = semitones.textFromValueFunction;
        semitones.setValue (node.getSlot (slot).semitones, juce::dontSendNotification);
        cents.setValue (node.getSlot (slot).cents, juce::dontSendNotification);

        follow.setButtonText (drums ? "Tune the kick to" : "Move to the song's key");
        follow.setToggleState (node.getSlot (slot).follow, juce::dontSendNotification);
        follow.setTooltip (drums ? "Shift the loop, by up to six semitones, so its kick matches this note"
                                 : "Shift the loop to the song's key, by up to six semitones");
        follow.onClick = [this] { node.setSlotFollow (slot, follow.getToggleState()); showShift(); };
        addAndMakeVisible (follow);

        static const char* names[] { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        target.addItem ("None", 1);

        if (drums)
        {
            for (int i = 0; i < 12; ++i)
                target.addItem (names[i], 10 + i);

            target.setSelectedId (node.getKickTarget() < 0 ? 1 : 10 + node.getKickTarget(), juce::dontSendNotification);
            target.setTooltip ("Kick note for every drum loop that follows it");
        }
        else
        {
            for (int i = 0; i < 12; ++i)
                target.addItem (juce::String (names[i]) + " major", 10 + i * 2);
            for (int i = 0; i < 12; ++i)
                target.addItem (juce::String (names[i]) + " minor", 11 + i * 2);

            target.setSelectedId (node.getSongKeyRoot() < 0 ? 1 : 10 + node.getSongKeyRoot() * 2 + (node.isSongKeyMinor() ? 1 : 0),
                                  juce::dontSendNotification);
            target.setTooltip ("Song key for every pitched loop that follows it");
        }

        target.onChange = [this]
        {
            const auto id = target.getSelectedId();

            if (drums)
                node.setKickTarget (id < 10 ? -1 : id - 10);
            else
                node.setSongKey (id < 10 ? -1 : (id - 10) / 2, id >= 10 && (id - 10) % 2 == 1);

            showShift();
        };
        addAndMakeVisible (target);

        for (auto* l : { &known, &shift })
        {
            l->setFont (juce::FontOptions (12.0f));
            l->setColour (juce::Label::textColourId, Curve::Colours::dimText);
            addAndMakeVisible (*l);
        }

        if (drums)
            known.setText (loop.kickNote > 0 ? "Its kick: " + noteName (loop.kickNote)
                                             : "Its kick's note isn't known (yet: loops are analyzed in the background)",
                           juce::dontSendNotification);
        else
            known.setText (loop.keyRoot >= 0 ? "Its key: " + juce::String (Loops::Key { loop.keyRoot, loop.keyMinor ? Loops::Key::Mode::minor : Loops::Key::Mode::major }.name())
                                             : "Its key isn't known: it can't follow the song's key",
                           juce::dontSendNotification);

        showShift();
        setSize (380, 176);
        startTimerHz (4);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 10);
        title.setBounds (r.removeFromTop (20));
        r.removeFromTop (6);

        for (auto [slider, label] : { std::pair { &semitones, &semitonesLabel }, std::pair { &cents, &centsLabel } })
        {
            auto row = r.removeFromTop (24);
            label->setBounds (row.removeFromLeft (80));
            slider->setBounds (row);
        }

        r.removeFromTop (6);
        auto row = r.removeFromTop (24);
        follow.setBounds (row.removeFromLeft (190));
        target.setBounds (row.removeFromLeft (110).reduced (0, 1));
        r.removeFromTop (4);
        known.setBounds (r.removeFromTop (18));
        shift.setBounds (r.removeFromTop (18));
    }

private:
    void timerCallback() override { showShift(); }

    void showShift()
    {
        const auto status = node.getSlotStatus (slot);
        auto text = "Plays at " + formatSemitones (node.getEffectiveSemitones (slot));

        if (status.state == LoopPlayerNode::SlotState::loading || std::abs (status.semitones - node.getEffectiveSemitones (slot)) > 1.0e-6)
            text << " (rendering...)";

        shift.setText (text, juce::dontSendNotification);
        target.setEnabled (follow.getToggleState());
    }

    LoopPlayerNode& node;
    const int slot;
    bool drums = false;
    juce::Label title, semitonesLabel, centsLabel, known, shift;
    juce::Slider semitones, cents;
    juce::ToggleButton follow;
    juce::ComboBox target;
};

//==============================================================================
/** The pitch and tempo of what plays (or what played last: see LoopPlayerNode::getControlSlot()),
    on a row of their own under the top bar. Pitch: semitones, cents, whether it follows the song's
    key (pitched loops) or tunes its kick (drums), and a reset. Tempo: synced to the Transport, whose
    tempo, start and stop are here too; or not, at the loop's own tempo, faster or slower. */
class LoopControlRow final : public juce::Component
{
public:
    LoopControlRow (LoopPlayerNode& n, Loops::LoopLibrary& l) : node (n), library (l)
    {
        auto label = [this] (juce::Label& lab, const char* text)
        {
            lab.setText (text, juce::dontSendNotification);
            lab.setFont (juce::FontOptions (12.0f));
            lab.setColour (juce::Label::textColourId, Curve::Colours::dimText);
            lab.setJustificationType (juce::Justification::centredRight);
            addAndMakeVisible (lab);
        };

        label (pitchLabel, "Pitch");
        label (tempoLabel, "Tempo");

        semitones.setSliderStyle (juce::Slider::IncDecButtons);
        semitones.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 44, 22);
        semitones.setRange (-12.0, 12.0, 1.0);
        semitones.setIncDecButtonsMode (juce::Slider::incDecButtonsDraggable_Vertical);
        semitones.textFromValueFunction = [] (double v) { const auto st = juce::roundToInt (v); return (st > 0 ? "+" : "") + juce::String (st) + " st"; };
        semitones.valueFromTextFunction = [] (const juce::String& t) { return (double) t.retainCharacters ("-0123456789").getIntValue(); };
        semitones.setTooltip ("Pitch shift, in semitones");
        // With gestures, here and below, so MIDI Learn picks these up
        semitones.onDragStart = [this] { node.getPitchParameter().beginChangeGesture(); };
        semitones.onDragEnd = [this] { node.getPitchParameter().endChangeGesture(); };
        semitones.onValueChange = [this] { setPitch(); };
        MidiLearnable::mark (semitones);
        addAndMakeVisible (semitones);

        cents.setSliderStyle (juce::Slider::LinearBar);
        cents.setRange (-50.0, 50.0, 1.0);
        cents.setDoubleClickReturnValue (true, 0.0);
        cents.textFromValueFunction = [] (double v) { const auto c = juce::roundToInt (v); return (c > 0 ? "+" : "") + juce::String (c) + " cents"; };
        cents.valueFromTextFunction = [] (const juce::String& t) { return (double) t.retainCharacters ("-0123456789").getIntValue(); };
        cents.setColour (juce::Slider::trackColourId, Curve::Colours::accent.withAlpha (0.35f));
        cents.setTooltip ("Fine tuning, in cents");
        cents.onValueChange = [this] { setPitch(); };
        addAndMakeVisible (cents);

        follow.setButtonText ("Follow");
        follow.onClick = [this] { node.setSlotFollow (node.getControlSlot(), follow.getToggleState()); update(); };
        addAndMakeVisible (follow);

        target.onChange = [this] { setTarget(); };
        addAndMakeVisible (target);

        resetPitch.setButtonText ("Reset");
        resetPitch.setTooltip ("Reset the pitch shift");
        resetPitch.onClick = [this] { node.setSlotPitch (node.getControlSlot(), 0, 0.0f); update(); };
        addAndMakeVisible (resetPitch);

        sync.setButtonText ("Sync");
        sync.onClick = [this]
        {
            auto& p = node.getSyncParameter();
            p.beginChangeGesture();
            node.setSlotSync (node.getControlSlot(), sync.getToggleState());
            p.endChangeGesture();
            update();
        };
        MidiLearnable::mark (sync);
        addAndMakeVisible (sync);

        if (auto* graph = getCurrentPluginGraph())
        {
            transport = std::make_unique<CurveControls::TransportStrip> (*graph, [] { return getCurrentMidiEngine(); });
            addChildComponent (*transport);
        }

        speed.setSliderStyle (juce::Slider::LinearBar);
        speed.setRange (LoopPlayerNode::slowest, LoopPlayerNode::fastest, 0.01);
        speed.setSkewFactorFromMidPoint (1.0);
        speed.setDoubleClickReturnValue (true, 1.0);
        speed.textFromValueFunction = [this] (double v)
        {
            auto text = juce::String (juce::roundToInt (v * 100.0)) + "%";
            const auto& loop = node.getSlot (node.getControlSlot()).loop;

            if (loop.tempo > 0.0)
                text << "  \xc2\xb7  " << formatTempo (loop.tempo * v) << " BPM";

            return text;
        };
        speed.valueFromTextFunction = [] (const juce::String& t) { return t.retainCharacters ("0123456789.").getDoubleValue() / 100.0; };
        speed.setColour (juce::Slider::trackColourId, Curve::Colours::accent.withAlpha (0.35f));
        speed.setTooltip ("Playback speed; the pitch stays the same");
        speed.onDragStart = [this] { node.getSpeedParameter().beginChangeGesture(); };
        speed.onDragEnd = [this] { node.getSpeedParameter().endChangeGesture(); };
        speed.onValueChange = [this] { node.setSlotSpeed (node.getControlSlot(), (float) speed.getValue()); };
        MidiLearnable::mark (speed);
        addChildComponent (speed);

        resetSpeed.setButtonText ("Own");
        resetSpeed.setTooltip ("Reset to the loop's own tempo");
        resetSpeed.onClick = [this] { node.setSlotSpeed (node.getControlSlot(), 1.0f); update(); };
        addChildComponent (resetSpeed);

        halve.setButtonText (juce::String::fromUTF8 ("\xc2\xbd\xc3\x97"));
        halve.setTooltip ("Halve the loop's tempo, if it was detected as double");
        halve.onClick = [this] { fixTempo (0.5); };
        addAndMakeVisible (halve);

        twice.setButtonText (juce::String::fromUTF8 ("2\xc3\x97"));
        twice.setTooltip ("Double the loop's tempo, if it was detected as half");
        twice.onClick = [this] { fixTempo (2.0); };
        addAndMakeVisible (twice);

        update();
    }

    /** Which loop's root and path in the library, for the tempo fixes: the editor's to say. */
    std::function<const Loops::LoopIndex::Entry* (const LoopPlayerNode::Loop&)> findEntry;

    /** Follows the node: the slot it acts on, and its settings. */
    void update()
    {
        const auto index = node.getControlSlot();
        const auto& slot = node.getSlot (index);
        const auto drums = Loops::isDrumKind ((Kind) slot.loop.kind);
        const bool hasTempo = slot.loop.isEmpty() || slot.loop.tempo > 0.0;
        const bool synced = slot.sync && hasTempo;

        if (! semitones.isMouseButtonDown())
            semitones.setValue (slot.semitones, juce::dontSendNotification);

        if (! cents.isMouseButtonDown())
            cents.setValue (slot.cents, juce::dontSendNotification);

        if (! speed.isMouseButtonDown())
            speed.setValue (slot.speed, juce::dontSendNotification);

        speed.updateText();
        follow.setToggleState (slot.follow, juce::dontSendNotification);
        sync.setToggleState (synced, juce::dontSendNotification);
        sync.setEnabled (hasTempo);
        sync.setTooltip (hasTempo ? "Play at the Transport's tempo"
                                  : "Not available: this loop's tempo isn't known");

        if (drums != showingDrums || target.getNumItems() == 0)
            fillTargets (drums);

        const auto chosen = drums ? (node.getKickTarget() < 0 ? 1 : 10 + node.getKickTarget())
                                  : (node.getSongKeyRoot() < 0 ? 1 : 10 + node.getSongKeyRoot() * 2 + (node.isSongKeyMinor() ? 1 : 0));
        target.setSelectedId (chosen, juce::dontSendNotification);
        target.setEnabled (slot.follow);

        juce::String knownText;
        if (drums)
            knownText = slot.loop.kickNote > 0 ? "Its kick: " + noteName (slot.loop.kickNote) : "Its kick's note isn't known (yet)";
        else
            knownText = slot.loop.keyRoot >= 0 ? "Its key: " + juce::String (Loops::Key { slot.loop.keyRoot, slot.loop.keyMinor ? Loops::Key::Mode::minor
                                                                                                                               : Loops::Key::Mode::major }.name())
                                               : "Its key isn't known";

        follow.setTooltip ((drums ? "Tune the kick to the chosen note. "
                                  : "Move the loop to the song's key. ")
                           + knownText + ". It plays at " + formatSemitones (node.getEffectiveSemitones (index)));

        const bool canFix = findEntry != nullptr && ! slot.loop.isEmpty() && slot.loop.tempo > 0.0 && findEntry (slot.loop) != nullptr;
        halve.setVisible (canFix);
        twice.setVisible (canFix);

        if (transport != nullptr)
            transport->setVisible (synced);

        speed.setVisible (! synced);
        resetSpeed.setVisible (! synced);
        resetSpeed.setEnabled (std::abs (slot.speed - 1.0f) > 1.0e-4f);
        resetPitch.setEnabled (slot.semitones != 0 || std::abs (slot.cents) > 0.001f);

        resized();
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (Curve::Colours::surface);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);

        // What it acts on, if there's room
        if (! whatArea.isEmpty())
        {
            const auto index = node.getControlSlot();
            const auto& loop = node.getSlot (index).loop;
            g.setColour (Curve::Colours::dimText);
            g.setFont (juce::FontOptions (12.0f));
            g.drawText (loop.isEmpty() ? juce::String ("For the next loop played")
                                       : (index == LoopPlayerNode::auditionSlot ? juce::String() : "Slot " + juce::String (index + 1) + ": ") + loop.getName(),
                        whatArea, juce::Justification::centredLeft, true);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 3);

        pitchLabel.setBounds (r.removeFromLeft (38));
        r.removeFromLeft (6);
        semitones.setBounds (r.removeFromLeft (98));
        r.removeFromLeft (6);
        cents.setBounds (r.removeFromLeft (78).reduced (0, 2));
        r.removeFromLeft (8);
        follow.setBounds (r.removeFromLeft (64));
        target.setBounds (r.removeFromLeft (84).reduced (0, 1));
        r.removeFromLeft (6);
        resetPitch.setBounds (r.removeFromLeft (50).reduced (0, 1));

        r.removeFromLeft (14);
        tempoLabel.setBounds (r.removeFromLeft (44));
        r.removeFromLeft (6);
        sync.setBounds (r.removeFromLeft (56));

        if (halve.isVisible())
        {
            twice.setBounds (r.removeFromRight (32).reduced (0, 1));
            r.removeFromRight (4);
            halve.setBounds (r.removeFromRight (32).reduced (0, 1));
            r.removeFromRight (8);
        }

        // The rest: the Transport (synced) or the speed, and what it all acts on after, if there's room
        const auto tempoWidth = juce::jmin (r.getWidth(), 250);
        auto tempoArea = r.removeFromLeft (tempoWidth);

        if (transport != nullptr)
            transport->setBounds (tempoArea);

        resetSpeed.setBounds (tempoArea.removeFromRight (44).reduced (0, 1));
        tempoArea.removeFromRight (6);
        speed.setBounds (tempoArea.reduced (0, 2));

        r.removeFromLeft (10);
        whatArea = r.getWidth() > 60 ? r : juce::Rectangle<int>();
    }

    juce::Component& getPitchComponent()        { return semitones; }

private:
    void setPitch()
    {
        node.setSlotPitch (node.getControlSlot(), (int) semitones.getValue(), (float) cents.getValue());
        resetPitch.setEnabled (semitones.getValue() != 0.0 || cents.getValue() != 0.0);
    }

    void fillTargets (bool drums)
    {
        static const char* names[] { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        showingDrums = drums;
        target.clear (juce::dontSendNotification);

        if (drums)
        {
            target.addItem ("Kick: -", 1);

            for (int i = 0; i < 12; ++i)
                target.addItem ("Kick: " + juce::String (names[i]), 10 + i);

            target.setTooltip ("Kick note for every drum loop that follows it");
        }
        else
        {
            target.addItem ("Key: -", 1);

            for (int i = 0; i < 12; ++i)
                target.addItem ("Key: " + juce::String (names[i]), 10 + i * 2);

            for (int i = 0; i < 12; ++i)
                target.addItem ("Key: " + juce::String (names[i]) + "m", 11 + i * 2);

            target.setTooltip ("Song key for every pitched loop that follows it");
        }
    }

    void setTarget()
    {
        const auto id = target.getSelectedId();

        if (showingDrums)
            node.setKickTarget (id < 10 ? -1 : id - 10);
        else
            node.setSongKey (id < 10 ? -1 : (id - 10) / 2, id >= 10 && (id - 10) % 2 == 1);

        update();
    }

    // The loop's tempo was read wrong: halved or doubled, in the library
    void fixTempo (double by)
    {
        const auto& loop = node.getSlot (node.getControlSlot()).loop;
        const auto* entry = findEntry != nullptr ? findEntry (loop) : nullptr;

        if (entry == nullptr)
            return;

        const auto factor = entry->tempoFactor * by;

        if (factor < 0.49 || factor > 2.01)
            return;

        library.setTempoFactor (juce::File (loop.root), entry->facts.relativePath, factor);
    }

    LoopPlayerNode& node;
    Loops::LoopLibrary& library;
    juce::Label pitchLabel, tempoLabel;
    juce::Slider semitones, cents, speed;
    juce::ToggleButton follow, sync;
    juce::ComboBox target;
    juce::TextButton resetPitch, resetSpeed, halve, twice;
    std::unique_ptr<CurveControls::TransportStrip> transport;
    juce::Rectangle<int> whatArea;
    bool showingDrums = false;
};

//==============================================================================
class LoopPlayerEditor final : public juce::AudioProcessorEditor,
                               public Curve::ZoomableEditor,
                               public juce::DragAndDropContainer,
                               private juce::Timer,
                               private juce::ChangeListener,
                               private juce::TableListBoxModel
{
public:
    explicit LoopPlayerEditor (LoopPlayerNode& n)
        : AudioProcessorEditor (n), node (n), state (n.getBrowserState()), folders (*library)
    {
        titleLabel.setText ("Loop Player", juce::dontSendNotification);
        titleLabel.setFont (juce::FontOptions (17.0f, juce::Font::bold));
        addAndMakeVisible (titleLabel);

        playButton.onClick = [this]
        {
            updatePlayButton();   // the loop chosen, as the library has it now
            press (node.getStopPlayParameter());
        };
        MidiLearnable::mark (playButton);
        addAndMakeVisible (playButton);

        // The slots: shown if asked for, or, the first time, if any is filled
        if (! state.hasProperty (showSlotsId))
        {
            bool any = false;

            for (int i = 0; i < LoopPlayerNode::numSlots; ++i)
                any = any || ! node.getSlot (i).loop.isEmpty();

            state.setProperty (showSlotsId, any, nullptr);
        }

        slotsButton.setButtonText ("Slots");
        slotsButton.setClickingTogglesState (true);
        slotsButton.setToggleState (state[showSlotsId], juce::dontSendNotification);
        slotsButton.setTooltip ("Show eight slots, to keep loops in and switch between");
        slotsButton.onClick = [this]
        {
            state.setProperty (showSlotsId, slotsButton.getToggleState(), nullptr);

            for (auto& view : slotViews)
                view->setVisible (slotsButton.getToggleState());

            previousButton.setVisible (slotsButton.getToggleState());
            nextButton.setVisible (slotsButton.getToggleState());

            resized();
        };
        addAndMakeVisible (slotsButton);

        controls.findEntry = [this] (const LoopPlayerNode::Loop& loop) { return entryOf (loop); };
        addAndMakeVisible (controls);

        launchBox.addItem ("Bar", 1 + (int) LoopPlayerNode::Launch::bar);
        launchBox.addItem ("Beat", 1 + (int) LoopPlayerNode::Launch::beat);
        launchBox.addItem ("Immediately", 1 + (int) LoopPlayerNode::Launch::now);
        launchBox.setSelectedId (1 + (int) node.getLaunch(), juce::dontSendNotification);
        launchBox.onChange = [this] { node.setLaunch ((LoopPlayerNode::Launch) (launchBox.getSelectedId() - 1)); };
        launchBox.setTooltip ("When the next loop starts: on the bar, on the beat or at once");
        MidiLearnable::mark (launchBox);
        addAndMakeVisible (launchBox);
        launchLabel.setText ("Launch", juce::dontSendNotification);
        launchLabel.setFont (juce::FontOptions (12.0f));
        launchLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        launchLabel.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (launchLabel);

        previousButton.setButtonText (juce::String::fromUTF8 ("\xe2\x97\x80")); // ◀
        previousButton.setTooltip ("Play the previous slot");
        previousButton.onClick = [this] { press (node.getPreviousParameter()); };
        previousButton.setConnectedEdges (juce::Button::ConnectedOnRight);
        nextButton.setButtonText (juce::String::fromUTF8 ("\xe2\x96\xb6")); // ▶
        nextButton.setTooltip ("Play the next slot");
        nextButton.onClick = [this] { press (node.getNextParameter()); };
        nextButton.setConnectedEdges (juce::Button::ConnectedOnLeft);

        for (auto* b : { &previousButton, &nextButton })
        {
            MidiLearnable::mark (*b);
            addChildComponent (*b);
            b->setVisible (state[showSlotsId]);
        }

        for (int i = 0; i < LoopPlayerNode::numSlots; ++i)
        {
            auto view = std::make_unique<LoopSlotView> (node, i);
            view->getChosenLoop = [this] { return chosenLoop(); };
            view->onDropped = [this] (int slot, const juce::String& root, const juce::String& path)
            {
                node.setSlot (slot, loopAt (juce::File (root), path));
            };
            view->onEditPitch = [this] (int slot) { editPitch (slot); };
            addChildComponent (*view);
            view->setVisible (state[showSlotsId]);
            slotViews.push_back (std::move (view));
        }

        levelSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        levelSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        levelSlider.setRange (0.0, 1.0);
        levelSlider.setValue (node.getLevelParameter().get(), juce::dontSendNotification);
        levelSlider.onDragStart = [this] { node.getLevelParameter().beginChangeGesture(); };
        levelSlider.onValueChange = [this] { node.getLevelParameter().set ((float) levelSlider.getValue()); };
        levelSlider.onDragEnd = [this] { node.getLevelParameter().endChangeGesture(); };
        levelSlider.setTooltip ("Volume");
        MidiLearnable::mark (levelSlider);
        addAndMakeVisible (levelSlider);

        foldersButton.setButtonText ("Folders");
        foldersButton.setClickingTogglesState (true);
        foldersButton.setTooltip ("Show the library's folders and analysis options");
        foldersButton.onClick = [this]
        {
            state.setProperty (foldersId, foldersButton.getToggleState(), nullptr);
            folders.setVisible (foldersButton.getToggleState());
            resized();
        };
        addAndMakeVisible (foldersButton);
        addChildComponent (folders);

        // Filters
        search.setTextToShowWhenEmpty ("Search names and folders", Curve::Colours::dimText);
        search.setText (state[searchId].toString(), juce::dontSendNotification);
        search.onTextChange = [this] { state.setProperty (searchId, search.getText(), nullptr); refilter(); };
        search.onEscapeKey = [this] { search.clear(); state.setProperty (searchId, juce::String(), nullptr); refilter(); };
        addAndMakeVisible (search);

        kindBox.addItem ("All kinds", 1);
        kindBox.addItem ("Drums", 2);
        kindBox.addSeparator();
        for (auto k : kinds)
            kindBox.addItem (capitalized (Loops::kindName (k)), 10 + (int) k);
        kindBox.setTooltip ("Filter by kind");
        addAndMakeVisible (kindBox);

        tempoBox.addItem ("Any tempo", 1 + (int) TempoFilter::any);
        tempoBox.addItem (juce::String::fromUTF8 ("Tempo \xc2\xb1 5%"), 1 + (int) TempoFilter::near5);
        tempoBox.addItem (juce::String::fromUTF8 ("Tempo \xc2\xb1 10%"), 1 + (int) TempoFilter::near10);
        tempoBox.addItem (juce::String::fromUTF8 ("Tempo \xc2\xb1 20%"), 1 + (int) TempoFilter::near20);
        tempoBox.addItem ("Tempo range", 1 + (int) TempoFilter::range);
        tempoBox.setTooltip ("Filter by tempo");
        addAndMakeVisible (tempoBox);

        tempoRange.setSliderStyle (juce::Slider::TwoValueHorizontal);
        tempoRange.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        tempoRange.setRange (Loops::lowestTempo, Loops::highestTempo, 1.0);
        tempoRange.setMinAndMaxValues ((double) state.getProperty (tempoLowId, 80.0), (double) state.getProperty (tempoHighId, 130.0),
                                       juce::dontSendNotification);
        tempoRange.onValueChange = [this]
        {
            state.setProperty (tempoLowId, tempoRange.getMinValue(), nullptr);
            state.setProperty (tempoHighId, tempoRange.getMaxValue(), nullptr);
            refilter();
        };
        addChildComponent (tempoRange);
        addChildComponent (tempoRangeLabel);
        tempoRangeLabel.setFont (juce::FontOptions (12.0f).withFeatureEnabled ("tnum"));
        tempoRangeLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);

        keyBox.addItem ("Any key", 1);
        keyBox.addSeparator();
        for (int root = 0; root < 12; ++root)
        {
            keyBox.addItem (juce::String (Loops::Key { root, Loops::Key::Mode::major }.name()) + " major", 100 + root * 2);
            keyBox.addItem (juce::String (Loops::Key { root, Loops::Key::Mode::major }.name()) + " minor", 101 + root * 2);
        }
        keyBox.setTooltip ("Filter by key. Includes loops not marked major or minor");
        addAndMakeVisible (keyBox);

        packBox.setTooltip ("Filter by pack (top-level folder)");
        addAndMakeVisible (packBox);

        showBox.addItem ("Loops", 1 + (int) Show::loops);
        showBox.addItem ("Loops and one-shots", 1 + (int) Show::all);
        showBox.addItem ("One-shots", 1 + (int) Show::oneShots);
        showBox.addItem ("One-shots by Logic Pro's flag only", 1 + (int) Show::oneShotsByDawOnly);
        showBox.setTooltip ("Show loops, one-shots or both");
        addAndMakeVisible (showBox);

        // Each box's choice, from the state, then kept in it
        kindBox.setSelectedId (kindFilterToId ((int) state.getProperty (kindId, anyKind)), juce::dontSendNotification);
        tempoBox.setSelectedId (1 + (int) state.getProperty (tempoId, (int) TempoFilter::near10), juce::dontSendNotification);
        keyBox.setSelectedId (keyFilterToId ((int) state.getProperty (keyId, -1)), juce::dontSendNotification);
        showBox.setSelectedId (1 + (int) state.getProperty (showId, (int) Show::loops), juce::dontSendNotification);

        kindBox.onChange = [this] { state.setProperty (kindId, idToKindFilter (kindBox.getSelectedId()), nullptr); refilter(); };
        tempoBox.onChange = [this] { state.setProperty (tempoId, tempoBox.getSelectedId() - 1, nullptr); resized(); refilter(); };
        keyBox.onChange = [this] { state.setProperty (keyId, idToKeyFilter (keyBox.getSelectedId()), nullptr); refilter(); };
        showBox.onChange = [this] { state.setProperty (showId, showBox.getSelectedId() - 1, nullptr); refilter(); };
        packBox.onChange = [this]
        {
            state.setProperty (packId, packBox.getSelectedId() > 1 ? packBox.getText() : juce::String(), nullptr);
            refilter();
        };

        // The list
        auto& header = table.getHeader();
        const auto flags = juce::TableHeaderComponent::defaultFlags & ~juce::TableHeaderComponent::draggable;
        header.addColumn ("Name", nameColumn, 280, 120, -1, flags);
        header.addColumn ("Pack", packColumn, 170, 60, -1, flags);
        header.addColumn ("Kind", kindColumn, 130, 60, -1, flags);
        header.addColumn ("Tempo", tempoColumn, 110, 60, -1, flags);
        header.addColumn ("Stretch", fitColumn, 70, 50, -1, flags);
        header.addColumn ("Key", keyColumn, 100, 50, -1, flags);
        header.addColumn ("Bars", barsColumn, 50, 40, -1, flags);
        header.addColumn ("Type", typeColumn, 120, 60, -1, flags);
        header.setColour (juce::TableHeaderComponent::backgroundColourId, Curve::Colours::control);
        header.setColour (juce::TableHeaderComponent::textColourId, Curve::Colours::dimText);
        header.setColour (juce::TableHeaderComponent::outlineColourId, Curve::Colours::edge);
        header.setColour (juce::TableHeaderComponent::highlightColourId, Curve::Colours::accent.withAlpha (0.3f));
        header.setSortColumnId ((int) state.getProperty (sortId, (int) fitColumn), (bool) state.getProperty (sortForwardsId, true));
        table.setHeaderHeight (24);
        table.setRowHeight (24);
        table.setOutlineThickness (0);
        table.setModel (this);
        table.setColour (juce::ListBox::backgroundColourId, Curve::Colours::surface);
        addAndMakeVisible (table);

        // With no folders yet, the folders panel is open, to add one
        const bool showFolders = state.hasProperty (foldersId) ? (bool) state[foldersId] : library->getRoots().empty();
        foldersButton.setToggleState (showFolders, juce::dontSendNotification);
        folders.setVisible (showFolders);

        library->addChangeListener (this);
        node.addChangeListener (this);
        shownTempo = node.getTransportTempo();
        rebuild();

        updatePlayButton();
        setResizable (true, false);
        setResizeLimits (900, 440, 2400, 1600);
        setSize (getZoomSize().x, getZoomSize().y);
        startTimerHz (10);
    }

    ~LoopPlayerEditor() override
    {
        stopTimer();

        // The pitch panel's box is the editor's child, which the editor's going doesn't delete:
        // it would go on reading a node that may be going too
        delete pitchBox.getComponent();

        library->removeChangeListener (this);
        node.removeChangeListener (this);
        table.setModel (nullptr);
        node.editorBeingDeleted (this);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Curve::Colours::canvas);

        // What's playing
        g.setFont (juce::FontOptions (13.0f));
        g.setColour (node.isActive() ? Curve::Colours::link : Curve::Colours::dimText);
        g.drawText (nowPlayingText(), nowPlayingArea, juce::Justification::centredLeft, true);

        g.setColour (Curve::Colours::dimText);
        g.setFont (juce::FontOptions (12.0f).withFeatureEnabled ("tnum"));
        g.drawText (statusText(), statusArea, juce::Justification::centredLeft, true);
    }

    // Zoomed, and as it first opens: every control showing, at its normal size
    juce::Point<int> getZoomSize() const override   { return { 1060, 700 }; }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14, 10);

        auto top = r.removeFromTop (30);
        titleLabel.setBounds (top.removeFromLeft (130));
        foldersButton.setBounds (top.removeFromRight (80).reduced (0, 2));
        top.removeFromRight (6);
        slotsButton.setBounds (top.removeFromRight (64).reduced (0, 2));
        top.removeFromRight (16);
        levelSlider.setBounds (top.removeFromRight (110));
        top.removeFromRight (8);
        launchBox.setBounds (top.removeFromRight (112).reduced (0, 2));
        launchLabel.setBounds (top.removeFromRight (52));
        top.removeFromRight (10);
        playButton.setBounds (top.removeFromRight (60).reduced (0, 2));
        top.removeFromRight (12);
        nowPlayingArea = top;

        // The pitch and tempo of what plays
        r.removeFromTop (6);
        controls.setBounds (r.removeFromTop (32));

        // The slots
        auto strip = slotsButton.getToggleState() ? r.removeFromTop (62).withTrimmedTop (8) : juce::Rectangle<int>();
        const int gapBetween = 6;
        auto arrows = strip.removeFromLeft (52).withSizeKeepingCentre (52, juce::jmin (26, strip.getHeight()));
        previousButton.setBounds (arrows.removeFromLeft (26));
        nextButton.setBounds (arrows);
        strip.removeFromLeft (gapBetween);
        const int slotWidth = (strip.getWidth() - gapBetween * (LoopPlayerNode::numSlots - 1)) / LoopPlayerNode::numSlots;

        for (auto& view : slotViews)
        {
            view->setBounds (strip.removeFromLeft (slotWidth));
            strip.removeFromLeft (gapBetween);
        }

        if (folders.isVisible())
        {
            r.removeFromTop (8);
            const int extra = Loops::LoopLibrary::isSystemAnalysisAvailable() ? 22 : 0;
            folders.setBounds (r.removeFromTop (juce::jlimit (120 + extra, 220 + extra, 96 + extra + 34 * (int) library->getRoots().size())));
        }

        r.removeFromTop (10);
        auto filters = r.removeFromTop (26);
        search.setBounds (filters.removeFromLeft (juce::jmax (140, filters.getWidth() / 4)));

        const int gap = 8;
        const int boxes = 5;
        const int boxWidth = juce::jmax (90, (filters.getWidth() - gap * boxes) / boxes);

        for (auto* box : { &kindBox, &tempoBox, &keyBox, &packBox, &showBox })
        {
            filters.removeFromLeft (gap);
            box->setBounds (filters.removeFromLeft (boxWidth));
        }

        const bool range = tempoBox.getSelectedId() - 1 == (int) TempoFilter::range;
        tempoRange.setVisible (range);
        tempoRangeLabel.setVisible (range);

        if (range)
        {
            r.removeFromTop (6);
            auto row = r.removeFromTop (22);
            tempoRangeLabel.setBounds (row.removeFromLeft (110));
            tempoRange.setBounds (row.removeFromLeft (juce::jmin (360, row.getWidth())));
        }

        statusArea = r.removeFromBottom (22);
        r.removeFromBottom (4);
        r.removeFromTop (8);
        table.setBounds (r);
    }

private:
    struct Row
    {
        const Entry* entry = nullptr;
        size_t root = 0;               // in held and heldRoots
        juce::File file;
        bool online = true;
        double stretch = 0.0;          // the Transport's tempo over the loop's, less one; 0 with no tempo
        int versions = 0;              // copies and stems grouped with it
        juce::String name;             // the file's name, without its extension
    };

    LoopPlayerNode& node;
    juce::ValueTree state;
    juce::SharedResourcePointer<Loops::LoopLibrary> library;
    LoopFoldersPanel folders;
    LoopControlRow controls { node, *library };

    juce::Label titleLabel, tempoRangeLabel, launchLabel;
    juce::TextButton playButton, slotsButton, foldersButton, previousButton, nextButton;
    juce::ComboBox launchBox;
    std::vector<std::unique_ptr<LoopSlotView>> slotViews;
    juce::Slider levelSlider, tempoRange;
    juce::TextEditor search;
    juce::ComboBox kindBox, tempoBox, keyBox, packBox, showBox;
    juce::TableListBox table;
    juce::Rectangle<int> nowPlayingArea, statusArea;
    DrawnState nowPlayingDrawn;

    std::vector<std::shared_ptr<const Loops::LoopIndex>> held;   // the indexes the rows point into
    std::vector<juce::File> heldRoots;
    std::vector<std::vector<int>> versionCounts;                // a group's size, by leader, a root each
    std::vector<Row> rows;
    int totalLoops = 0;
    double shownTempo = 120.0;
    bool keepSelectionVisible = true;
    int controlledSlot = -1;

    //==============================================================================
    static int kindFilterToId (int filter)  { return filter == anyKind ? 1 : filter == anyDrums ? 2 : 10 + filter; }
    static int idToKindFilter (int id)      { return id <= 1 ? anyKind : id == 2 ? anyDrums : id - 10; }

    // A key filter: -1 any, otherwise root * 2, plus 1 for minor
    static int keyFilterToId (int filter)   { return filter < 0 ? 1 : 100 + filter; }
    static int idToKeyFilter (int id)       { return id < 100 ? -1 : id - 100; }

    double transportTempo() const           { return shownTempo; }

    juce::String statusText() const
    {
        juce::String text = juce::String ((int) rows.size()) + " shown of " + juce::String (totalLoops)
                          + "  \xc2\xb7  Transport " + formatTempo (transportTempo()) + " BPM";

        for (const auto& r : library->getRoots())
            if (r->scanning)
                text << "  \xc2\xb7  Scanning " << r->folder.getFileName() << ": " << r->filesSeen << " files";

        if (library->isDetectingBySystem())
            text << "  \xc2\xb7  Checking with the system's music analysis: " << library->getSystemDone() << " of " << library->getSystemTotal();
        else if (library->isDetecting())
            text << "  \xc2\xb7  Analyzing loops: " << library->getDetectionDone() << " of " << library->getDetectionTotal();

        return text;
    }

    // The library changed: the indexes taken again, the groups counted, the packs listed
    void rebuild()
    {
        held.clear();
        heldRoots.clear();
        versionCounts.clear();
        juce::StringArray packs;

        for (const auto& r : library->getRoots())
        {
            if (r->index == nullptr)
                continue;

            held.push_back (r->index);
            heldRoots.push_back (r->folder);

            const auto& entries = r->index->getEntries();
            std::vector<int> counts (entries.size(), 0);

            for (size_t i = 0; i < entries.size(); ++i)
            {
                if (entries[i].leader >= 0 && (size_t) entries[i].leader != i)
                    ++counts[(size_t) entries[i].leader];

                if (entries[i].info.role.value == Loops::Role::loop && ! entries[i].info.pack.empty())
                    packs.addIfNotAlreadyThere (juce::String::fromUTF8 (entries[i].info.pack.c_str()));
            }

            versionCounts.push_back (std::move (counts));
        }

        packs.sortNatural();
        const auto chosenPack = state[packId].toString();
        packBox.clear (juce::dontSendNotification);
        packBox.addItem ("All packs", 1);
        packBox.addSeparator();

        for (int i = 0; i < packs.size(); ++i)
            packBox.addItem (packs[i], 2 + i);

        packBox.setSelectedId (chosenPack.isEmpty() || ! packs.contains (chosenPack) ? 1 : 2 + packs.indexOf (chosenPack),
                               juce::dontSendNotification);

        // The slots take what's known of their loops now: a tempo detected makes one syncable
        for (int i = 0; i <= LoopPlayerNode::numSlots; ++i)
        {
            const auto& loop = node.getSlot (i).loop;

            if (! loop.isEmpty() && juce::File::isAbsolutePath (loop.root))
                if (const auto known = loopAt (juce::File (loop.root), loop.path); ! known.isEmpty())
                    node.refreshSlot (i, known);
        }

        refilter();
    }

    bool kindMatches (Kind k) const
    {
        const int filter = state.getProperty (kindId, anyKind);
        return filter == anyKind || (filter == anyDrums ? Loops::isDrumKind (k) : (int) k == filter);
    }

    bool showMatches (const Loops::LoopInfo& info) const
    {
        using Loops::Role;
        switch ((Show) (int) state.getProperty (showId, (int) Show::loops))
        {
            case Show::loops:              return info.role.value != Role::oneShot;
            case Show::all:                return true;
            case Show::oneShots:           return info.role.value == Role::oneShot;
            case Show::oneShotsByDawOnly:  return info.role.value == Role::oneShot && info.role.source == Source::dawDatabase;
        }

        return true;
    }

    bool tempoMatches (const Loops::LoopInfo& info) const
    {
        const auto filter = (TempoFilter) (int) state.getProperty (tempoId, (int) TempoFilter::near10);

        if (filter == TempoFilter::any)
            return true;

        if (! info.tempo.known())
            return false;

        if (filter == TempoFilter::range)
            return info.tempo.value >= (double) state.getProperty (tempoLowId, 80.0) - 0.05
                && info.tempo.value <= (double) state.getProperty (tempoHighId, 130.0) + 0.05;

        const double share = filter == TempoFilter::near5 ? 0.05 : filter == TempoFilter::near10 ? 0.10 : 0.20;
        return std::abs (transportTempo() / info.tempo.value - 1.0) <= share + 1.0e-9;
    }

    bool keyMatches (const Loops::LoopInfo& info) const
    {
        const int filter = state.getProperty (keyId, -1);

        if (filter < 0)
            return true;

        if (! info.key.known() || info.key.value.root != filter / 2)
            return false;

        const auto mode = filter % 2 == 1 ? Loops::Key::Mode::minor : Loops::Key::Mode::major;
        return info.key.value.mode == mode || info.key.value.mode == Loops::Key::Mode::unknown;
    }

    // The filters applied again, then sorted
    void refilter()
    {
        const auto words = juce::StringArray::fromTokens (state[searchId].toString().toLowerCase(), " ", "\"");
        const auto pack = state[packId].toString().toStdString();
        const auto tempo = transportTempo();

        rows.clear();
        totalLoops = 0;

        for (size_t r = 0; r < held.size(); ++r)
        {
            const bool online = heldRoots[r].isDirectory();
            const auto& entries = held[r]->getEntries();

            for (size_t i = 0; i < entries.size(); ++i)
            {
                const auto& e = entries[i];

                // A group shows as its leader: copies and stems are versions of it
                if (e.membership == Loops::Membership::copy || e.membership == Loops::Membership::stem)
                    continue;

                const auto& info = e.info;

                if (! showMatches (info))
                    continue;

                ++totalLoops;

                if (! kindMatches (info.kind.value) || ! tempoMatches (info) || ! keyMatches (info)
                    || (! pack.empty() && info.pack != pack))
                    continue;

                if (! words.isEmpty())
                {
                    const auto path = juce::String::fromUTF8 (e.facts.relativePath.c_str()).toLowerCase();
                    bool all = true;

                    for (const auto& w : words)
                        all = all && (w.isEmpty() || path.contains (w));

                    if (! all)
                        continue;
                }

                Row row;
                row.entry = &e;
                row.root = r;
                row.file = heldRoots[r].getChildFile (juce::String::fromUTF8 (e.facts.relativePath.c_str()));
                row.online = online;
                row.stretch = info.tempo.known() ? tempo / info.tempo.value - 1.0 : 0.0;
                row.versions = versionCounts[r][i];
                row.name = fileNameOf (e.facts.relativePath);
                rows.push_back (std::move (row));
            }
        }

        sortRows();

        // Detection looks at what's shown first, in the order it's shown
        std::vector<std::vector<std::string>> first (held.size());

        for (size_t i = 0; i < rows.size() && i < 400; ++i)
            first[rows[i].root].push_back (rows[i].entry->facts.relativePath);

        for (size_t r = 0; r < held.size(); ++r)
            library->prioritize (heldRoots[r], std::move (first[r]));

        tempoRangeLabel.setText (juce::String::fromUTF8 ("Tempo ") + formatTempo (tempoRange.getMinValue()) + " to "
                                 + formatTempo (tempoRange.getMaxValue()), juce::dontSendNotification);
        table.updateContent();
        selectChosen();
        repaint (statusArea);
    }

    void sortRows()
    {
        const int column = table.getHeader().getSortColumnId();
        const bool forwards = table.getHeader().isSortedForwards();

        auto compare = [] (auto p, auto q) { return p < q ? -1 : (q < p ? 1 : 0); };

        // Ordered by the column, then by name; loops with no tempo go last, whichever way
        auto less = [&] (const Row& a, const Row& b) -> bool
        {
            const auto& x = a.entry->info;
            const auto& y = b.entry->info;
            int c = 0;

            switch (column)
            {
                case packColumn:  c = compare (x.pack, y.pack); break;
                case kindColumn:  c = compare ((int) x.kind.value, (int) y.kind.value); break;
                case keyColumn:   c = compare (x.key.value.root * 3 + (int) x.key.value.mode, y.key.value.root * 3 + (int) y.key.value.mode); break;
                case barsColumn:  c = compare (bars (*a.entry), bars (*b.entry)); break;
                case typeColumn:  c = compare ((int) x.role.value, (int) y.role.value); break;
                case tempoColumn:
                case fitColumn:
                    if (x.tempo.known() != y.tempo.known())
                        return x.tempo.known();

                    c = column == tempoColumn ? compare (x.tempo.value, y.tempo.value)
                                              : compare (std::abs (a.stretch), std::abs (b.stretch));
                    break;
                default: break;
            }

            if (c == 0)
                c = a.name.compareNatural (b.name);

            return forwards ? c < 0 : c > 0;
        };

        std::stable_sort (rows.begin(), rows.end(), less);
    }

    static double bars (const Entry& e)
    {
        const auto& info = e.info;
        if (info.beats.known() && info.beatsPerBar > 0)
            return (double) info.beats.value / info.beatsPerBar;
        if (info.tempo.known() && info.beatsPerBar > 0)
            return info.seconds * info.tempo.value / 60.0 / info.beatsPerBar;
        return 0.0;
    }

    // The loop chosen before (in the preset), selected and shown
    void selectChosen()
    {
        const auto chosen = chosenFile();

        for (size_t i = 0; i < rows.size(); ++i)
        {
            if (rows[i].file == chosen)
            {
                table.selectRow ((int) i, ! keepSelectionVisible, true);
                keepSelectionVisible = false;
                return;
            }
        }

        table.deselectAllRows();
    }

    juce::File chosenFile() const
    {
        const auto root = state[rootId].toString();
        const auto path = state[pathId].toString();
        return juce::File::isAbsolutePath (root) && path.isNotEmpty() ? juce::File (root).getChildFile (path) : juce::File();
    }

    void choose (int row)
    {
        if (! juce::isPositiveAndBelow (row, (int) rows.size()))
            return;

        const auto& r = rows[(size_t) row];

        for (size_t i = 0; i < held.size(); ++i)
        {
            if (r.file.isAChildOf (heldRoots[i]))
            {
                state.setProperty (rootId, heldRoots[i].getFullPathName(), nullptr);
                state.setProperty (pathId, juce::String::fromUTF8 (r.entry->facts.relativePath.c_str()), nullptr);
                break;
            }
        }
    }

    // A click plays it, or stops it if it's the one playing
    void play (int row, bool toggle)
    {
        if (! juce::isPositiveAndBelow (row, (int) rows.size()))
            return;

        const auto& r = rows[(size_t) row];
        choose (row);

        if (! r.online)
            return;

        if (toggle && node.isAuditioning() && node.getAuditionFile() == r.file)
            node.stopAudition();
        else
            node.audition (loopOf (r));

        table.repaint();
        updatePlayButton();
    }

    //==============================================================================
    int getNumRows() override { return (int) rows.size(); }

    void paintRowBackground (juce::Graphics& g, int row, int, int, bool selected) override
    {
        if (selected)
            g.fillAll (Curve::Colours::accent.withAlpha (0.22f));
        else if (row % 2 == 1)
            g.fillAll (juce::Colours::white.withAlpha (0.02f));
    }

    void paintCell (juce::Graphics& g, int row, int column, int width, int height, bool) override
    {
        if (! juce::isPositiveAndBelow (row, (int) rows.size()))
            return;

        const auto& r = rows[(size_t) row];
        const auto& info = r.entry->info;
        const bool playing = node.getPlayingSlot() == LoopPlayerNode::auditionSlot && node.getAuditionFile() == r.file;
        const auto textColour = ! r.online ? Curve::Colours::dimText.withAlpha (0.6f) : playing ? Curve::Colours::link : Curve::Colours::text;
        auto area = juce::Rectangle<int> (0, 0, width, height).reduced (6, 0);

        // A value, and where it came from, dimmer, after it
        auto valueAndSource = [&] (const juce::String& value, Source source)
        {
            g.setFont (juce::FontOptions (13.0f).withFeatureEnabled ("tnum"));
            g.setColour (textColour);
            const auto valueWidth = juce::jmin (area.getWidth(), juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), value) + 6);
            g.drawText (value, area.removeFromLeft (valueWidth), juce::Justification::centredLeft, true);

            if (source != Source::none)
            {
                g.setFont (juce::FontOptions (11.0f));
                g.setColour (Curve::Colours::dimText.withAlpha (r.online ? 1.0f : 0.6f));
                g.drawText (sourceShortName (source), area, juce::Justification::centredLeft, true);
            }
        };

        switch (column)
        {
            case nameColumn:
            {
                g.setFont (juce::FontOptions (13.0f, playing ? juce::Font::bold : juce::Font::plain));
                g.setColour (textColour);
                const auto& name = r.name;

                if (r.versions > 0)
                {
                    g.setColour (Curve::Colours::dimText);
                    g.setFont (juce::FontOptions (11.0f));
                    const auto versions = "+" + juce::String (r.versions);
                    g.drawText (versions, area.removeFromRight (28), juce::Justification::centredRight);
                    g.setFont (juce::FontOptions (13.0f, playing ? juce::Font::bold : juce::Font::plain));
                    g.setColour (textColour);
                }

                g.drawText (name, area, juce::Justification::centredLeft, true);
                break;
            }

            case packColumn:
                g.setFont (juce::FontOptions (12.5f));
                g.setColour (r.online ? Curve::Colours::dimText : Curve::Colours::dimText.withAlpha (0.6f));
                g.drawText (juce::String::fromUTF8 (info.pack.c_str()), area, juce::Justification::centredLeft, true);
                break;

            case kindColumn:
                valueAndSource (info.kind.known() ? juce::String (Loops::kindName (info.kind.value)) : juce::String ("-"), info.kind.source);
                break;

            case tempoColumn:
                valueAndSource (info.tempo.known() ? formatTempo (info.tempo.value) : juce::String ("-"), info.tempo.source);
                break;

            case fitColumn:
                if (info.tempo.known())
                {
                    const auto percent = juce::roundToInt (r.stretch * 100.0);
                    g.setFont (juce::FontOptions (13.0f).withFeatureEnabled ("tnum"));
                    g.setColour (std::abs (r.stretch) > 0.15 ? Curve::Colours::dimText : textColour);
                    g.drawText (percent == 0 ? juce::String ("0%") : (percent > 0 ? "+" : "") + juce::String (percent) + "%",
                                area, juce::Justification::centredRight);
                }
                break;

            case keyColumn:
                if (! info.key.known() && info.kickNote.known())
                    valueAndSource ("kick " + noteName (info.kickNote.value).upToFirstOccurrenceOf (" ", false, false), info.kickNote.source);
                else
                    valueAndSource (info.key.known() ? juce::String (info.key.value.name()).replace ("?", "") : juce::String ("-"), info.key.source);
                break;

            case barsColumn:
                g.setFont (juce::FontOptions (13.0f).withFeatureEnabled ("tnum"));
                g.setColour (textColour);
                g.drawText (formatBars (bars (*r.entry)), area, juce::Justification::centredRight);
                break;

            case typeColumn:
                valueAndSource (info.role.value == Loops::Role::oneShot ? "one-shot" : info.role.value == Loops::Role::loop ? "loop" : "-",
                                info.role.source);
                break;

            default:
                break;
        }
    }

    juce::String getCellTooltip (int row, int column) override
    {
        if (! juce::isPositiveAndBelow (row, (int) rows.size()))
            return {};

        const auto& r = rows[(size_t) row];
        const auto& info = r.entry->info;

        switch (column)
        {
            case nameColumn:
            {
                auto tip = juce::String::fromUTF8 (r.entry->facts.relativePath.c_str());
                if (r.versions > 0)
                    tip << "\n" << r.versions << " other version" << (r.versions == 1 ? "" : "s") << " (copies in other formats, or a recording's mics)";
                if (! r.online)
                    tip << "\nIts folder is offline";
                return tip;
            }
            case tempoColumn:
            {
                juce::StringArray tip;
                if (info.tempoFolded)
                    tip.add ("Halved or doubled into 50 to 200 BPM");
                if (info.tempo.source == Source::systemAnalysis)
                    tip.add ("From the system's music analysis");
                else if (info.tempo.source == Source::detected)
                    tip.add ("Detected by Curve from the audio");
                if (std::abs (info.tempoFactor - 1.0) > 1.0e-9)
                    tip.add (info.tempoFactor > 1.0 ? "Doubled by you" : "Halved by you");
                if (info.swing >= 0.0)
                    tip.add ("Swing: " + juce::String (juce::roundToInt (info.swing * 100.0)) + "%");
                if (info.tempo.known())
                    tip.add ("Right-click to halve or double it");
                return tip.joinIntoString ("\n");
            }
            case keyColumn:
                if (info.kickNote.known())
                    return "The kick's note: " + noteName (info.kickNote.value) + " (detected)";
                if (info.key.source == Source::systemAnalysis)
                    return "From the system's music analysis";
                if (info.key.source == Source::detected)
                    return "Detected by Curve from the audio";
                break;
            case fitColumn:
                return "Stretch needed to match the Transport's tempo";
            case barsColumn:
                if (info.fit.trimmed)
                    return "A little short of a whole number of beats: probably trimmed";
                break;
            default:
                break;
        }

        if (! info.tags.empty() && column == kindColumn)
        {
            juce::StringArray tags;
            for (const auto& t : info.tags)
                tags.add (juce::String::fromUTF8 (t.c_str()));
            return "Logic Pro's labels: " + tags.joinIntoString (", ");
        }

        return {};
    }

    void sortOrderChanged (int column, bool forwards) override
    {
        state.setProperty (sortId, column, nullptr);
        state.setProperty (sortForwardsId, forwards, nullptr);
        sortRows();
        table.updateContent();
        table.repaint();
    }

    void cellClicked (int row, int, const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            showMenu (row);
            return;
        }

        play (row, true);
    }

    void returnKeyPressed (int row) override    { play (row, true); }

    // Moving through the list with the keys while a loop plays plays each in turn
    void selectedRowsChanged (int row) override
    {
        if (juce::isPositiveAndBelow (row, (int) rows.size()))
            choose (row);

        if (row >= 0 && node.isAuditioning() && juce::isPositiveAndBelow (row, (int) rows.size())
            && rows[(size_t) row].file != node.getAuditionFile() && ! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
            play (row, false);
    }

    void showMenu (int row)
    {
        if (! juce::isPositiveAndBelow (row, (int) rows.size()))
            return;

        const auto file = rows[(size_t) row].file;
        const auto loop = loopOf (rows[(size_t) row]);
        juce::PopupMenu menu, slotsMenu;

        for (int i = 0; i < LoopPlayerNode::numSlots; ++i)
        {
            const auto& inSlot = node.getSlot (i).loop;
            slotsMenu.addItem (juce::String (i + 1) + (inSlot.isEmpty() ? juce::String() : ": " + inSlot.getName()),
                               [this, i, loop] { node.setSlot (i, loop); });
        }

        menu.addItem ("Play", [this, row] { play (row, false); });
        menu.addSubMenu ("Put in Slot", slotsMenu);
        menu.addItem ("Show in Finder", file.exists(), false, [file] { file.revealToUser(); });

        // Tempo fixes, kept in the library's index (never in the file)
        const auto& r = rows[(size_t) row];
        const auto& info = r.entry->info;
        const auto root = heldRoots[r.root];
        const auto path = r.entry->facts.relativePath;
        const auto factor = info.tempoFactor;
        const auto shown = info.tempo.known() ? info.tempo.value : 0.0;

        menu.addSeparator();
        menu.addItem ("Double the Tempo" + (shown > 0 ? ": " + formatTempo (shown * 2.0) + " BPM" : juce::String()),
                      shown > 0 && factor < 1.5, false, [this, root, path, factor] { library->setTempoFactor (root, path, factor * 2.0); });
        menu.addItem ("Halve the Tempo" + (shown > 0 ? ": " + formatTempo (shown / 2.0) + " BPM" : juce::String()),
                      shown > 0 && factor > 0.75, false, [this, root, path, factor] { library->setTempoFactor (root, path, factor / 2.0); });
        menu.showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (*this));
    }

    //==============================================================================
    void changeListenerCallback (juce::ChangeBroadcaster* source) override
    {
        if (source == &library.get())
        {
            folders.update();
            rebuild();
            controls.update();
            resized();
            return;
        }

        // The node: what's playing, the slots, or a preset's state
        levelSlider.setValue (node.getLevelParameter().get(), juce::dontSendNotification);
        launchBox.setSelectedId (1 + (int) node.getLaunch(), juce::dontSendNotification);
        updateSlots();
        updatePlayButton();
        controls.update();
        table.repaint();
        repaint (nowPlayingArea);
    }

    void timerCallback() override
    {
        if (library->updateProgress())
        {
            folders.update();
            repaint (statusArea);
        }

        // The Transport's tempo changed: what's near it, and how near, changes with it
        if (const auto tempo = node.getTransportTempo(); std::abs (tempo - shownTempo) > 1.0e-6)
        {
            shownTempo = tempo;
            refilter();
        }

        if (! levelSlider.isMouseButtonDown())
            levelSlider.setValue (node.getLevelParameter().get(), juce::dontSendNotification);

        // A slot waiting pulses; the rest follow the node's state
        if (node.getQueuedSlot() >= 0)
            for (auto& view : slotViews)
                view->repaint();

        updatePlayButton();

        // What the controls act on may have changed with what plays
        if (const auto slot = node.getControlSlot(); slot != controlledSlot)
        {
            controlledSlot = slot;
            controls.update();
            controls.repaint();
        }

        // Only as what it says changes
        nowPlayingDrawn.add (node.isActive());
        nowPlayingDrawn.add ((long long) nowPlayingText().hashCode64());

        if (nowPlayingDrawn.changed())
            repaint (nowPlayingArea);
    }

    //==============================================================================
    // A list's row dragged to a slot: its root and path
    juce::var getDragSourceDescription (const juce::SparseSet<int>& selected) override
    {
        if (selected.size() != 1 || ! juce::isPositiveAndBelow (selected[0], (int) rows.size()))
            return {};

        const auto& r = rows[(size_t) selected[0]];
        return "loop\n" + heldRoots[r.root].getFullPathName() + "\n" + juce::String::fromUTF8 (r.entry->facts.relativePath.c_str());
    }

    /** A row as a loop for the node: where it is, and what the index knows of it. */
    LoopPlayerNode::Loop loopOf (const Row& r) const
    {
        LoopPlayerNode::Loop loop;
        const auto& info = r.entry->info;
        loop.root = heldRoots[r.root].getFullPathName();
        loop.path = juce::String::fromUTF8 (r.entry->facts.relativePath.c_str());
        loop.size = (juce::int64) r.entry->facts.size;
        loop.tempo = info.tempo.known() ? info.tempo.value : 0.0;
        loop.beatsPerBar = info.beatsPerBar > 0 ? info.beatsPerBar : 4;
        loop.kind = (int) info.kind.value;

        if (info.key.known())
        {
            loop.keyRoot = info.key.value.root;
            loop.keyMinor = info.key.value.mode == Loops::Key::Mode::minor;
        }

        loop.kickNote = info.kickNote.known() ? info.kickNote.value : 0.0;
        return loop;
    }

    /** A loop's entry in the library, if it's there. */
    const Entry* entryOf (const LoopPlayerNode::Loop& loop) const
    {
        if (loop.isEmpty() || ! juce::File::isAbsolutePath (loop.root))
            return nullptr;

        const juce::File root (loop.root);

        for (size_t i = 0; i < held.size(); ++i)
            if (heldRoots[i] == root)
                return held[i]->find (loop.path.toStdString());

        return nullptr;
    }

    /** A loop by its root and path, from the root's index; none if the index doesn't have it. */
    LoopPlayerNode::Loop loopAt (const juce::File& root, const juce::String& path) const
    {
        for (size_t i = 0; i < held.size(); ++i)
        {
            if (heldRoots[i] != root)
                continue;

            if (const auto* e = held[i]->find (path.toStdString()))
            {
                Row r;
                r.entry = e;
                r.root = i;
                return loopOf (r);
            }
        }

        return {};
    }

    /** The loop chosen in the list (kept with the preset), whether or not it's shown. */
    LoopPlayerNode::Loop chosenLoop() const
    {
        const auto root = state[rootId].toString();
        const auto path = state[pathId].toString();
        return juce::File::isAbsolutePath (root) && path.isNotEmpty() ? loopAt (juce::File (root), path) : LoopPlayerNode::Loop();
    }

    /** Stop while anything plays or waits to; Play otherwise, for the loop chosen in the list, or the
        selected slot. Gives the node the loop chosen, to play without the window. */
    void updatePlayButton()
    {
        const bool active = node.isActive();
        const auto chosen = chosenLoop();

        // Not in the library (yet, or its folder is gone): what the node has, if it's the same one
        if (! chosen.isEmpty() || node.getChosenLoop().path != state[pathId].toString()
            || node.getChosenLoop().root != state[rootId].toString())
            node.setChosenLoop (chosen);

        const auto& toPlay = node.getChosenLoop();
        const bool canPlay = ! active && ! toPlay.isEmpty() && fileExists (toPlay.getFile());
        const auto selected = node.getSelectedSlot();
        const bool canPlaySlot = ! node.getSlot (selected).loop.isEmpty();

        playButton.setButtonText (active ? "Stop" : "Play");
        playButton.setTooltip (active ? "Stop the loop playing" : canPlay ? "Play the selected loop"
                                     : canPlaySlot ? "Play slot " + juce::String (selected + 1) : "Select a loop to play it");
        playButton.setEnabled (active || canPlay || canPlaySlot);
    }

    void updateSlots()
    {
        for (auto& view : slotViews)
            view->update();
    }

    void editPitch (int slot);

    juce::String nowPlayingText() const
    {
        const auto playing = node.getPlayingSlot();
        const auto queued = node.getQueuedSlot();

        auto describe = [this] (int slot)
        {
            const auto& loop = node.getSlot (slot).loop;
            auto text = loop.getName();

            if (slot != LoopPlayerNode::auditionSlot)
                text << "  \xc2\xb7  Slot " << (slot + 1);

            const auto status = node.getSlotStatus (slot);

            if (status.state == LoopPlayerNode::SlotState::ready && ! status.synced)
            {
                const auto percent = juce::roundToInt (status.speed * 100.0);
                text << "  \xc2\xb7  " << (loop.tempo > 0.0 ? "not synced" : "no tempo known")
                     << (percent == 100 ? juce::String (", its own speed") : ", " + juce::String (percent) + "% speed");
            }

            return text;
        };

        if (queued >= 0)
        {
            const auto status = node.getSlotStatus (queued);
            const auto what = status.state == LoopPlayerNode::SlotState::loading ? "Loading: "
                            : (! node.isTransportPlaying() && playing < 0) ? "Waiting for the Transport: "
                            : "Next: ";
            return juce::String::fromUTF8 (what) + describe (queued);
        }

        if (playing >= 0)
            return "Playing: " + describe (playing);

        return "Click a loop to play it; drag it to a slot to keep it there";
    }

    /** Whether the file's there, asked of the disk once a second at most: a sleeping or network
        drive could hold up the message thread, and the Play button's updated ten times a second. */
    bool fileExists (const juce::File& file)
    {
        const auto now = juce::Time::getMillisecondCounter();

        if (file != checkedFile || now - checkedAt >= 1000)
        {
            checkedFile = file;
            checkedExists = file.existsAsFile();
            checkedAt = now;
        }

        return checkedExists;
    }

    juce::File checkedFile;
    bool checkedExists = false;
    juce::uint32 checkedAt = 0;
    juce::Component::SafePointer<juce::CallOutBox> pitchBox;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LoopPlayerEditor)
};

void LoopPlayerEditor::editPitch (int slot)
{
    if (node.getSlot (slot).loop.isEmpty())
        return;

    // By the slot's view, or the pitch controls
    juce::Component* by = &controls.getPitchComponent();

    if (juce::isPositiveAndBelow (slot, (int) slotViews.size()) && slotViews[(size_t) slot]->isVisible())
        by = slotViews[(size_t) slot].get();
    delete pitchBox.getComponent();
    pitchBox = &juce::CallOutBox::launchAsynchronously (std::make_unique<LoopPitchPanel> (node, slot), getLocalArea (by, by->getLocalBounds()), this);
}

//==============================================================================
juce::AudioProcessorEditor* LoopPlayerNode::createEditor()
{
    return new LoopPlayerEditor (*this);
}
