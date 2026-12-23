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


// The Loop Player's window. At the top, the loop in hand (see LoopDeck): Play and Stop, its picture, and
// its pitch and tempo. Under it, eight slots, shown when wanted: a click plays one, or keeps the loop in
// hand in an empty one. Then the browser of the loops in the user's folders: a kind and a genre to pick,
// and filters (search, tempo, key, pack, favorites), over a list sorted by how near each loop is to the
// Transport's tempo. A click plays a loop, round and round until it's stopped or another is chosen.
// The folders, and the analysis used, are in a panel opened from Folders.

#include "LoopPlayerNode.h"
#include "LoopDeck.h"
#include "../UI/ZoomableEditor.h"

#include <set>

namespace
{
    using Loops::Kind;
    using Loops::Source;
    using Entry = Loops::LoopIndex::Entry;

    // Columns
    enum Column { nameColumn = 1, packColumn, kindColumn, tempoColumn, fitColumn, keyColumn, barsColumn, typeColumn, favoriteColumn };

    // The browser's state, as kept with the preset (see LoopPlayerNode::getBrowserState())
    const juce::Identifier searchId ("search"), kindId ("kind"), packId ("pack"), keyId ("key"), showId ("show"),
                           tempoId ("tempo"), tempoLowId ("tempoLow"), tempoHighId ("tempoHigh"), showSlotsId ("showSlots"),
                           sortId ("sort"), sortForwardsId ("sortForwards"), rootId ("root"), pathId ("path"), foldersId ("folders"),
                           favoritesId ("favorites"), genreId ("genre");

    // What's shown
    enum class Show { loops, all, oneShots };

    // The tempo filter: any, within a share of the Transport's tempo, or a range
    enum class TempoFilter { any, near5, near10, near20, range };

    constexpr Kind kinds[] { Kind::fullKit, Kind::kickAndSnare, Kind::kick, Kind::snare, Kind::hats, Kind::cymbals,
                             Kind::percussion, Kind::top, Kind::fill, Kind::pitched, Kind::effects, Kind::unknown };

    // A kind filter: -1 any, -2 any drums, otherwise a Kind
    constexpr int anyKind = -1, anyDrums = -2;

    // A genre filter: -1 any, -2 those with none, otherwise a genre's number (see LoopLibrary::getGenreName()).
    // Kept by name: nothing for any, and what no genre can be called for none
    const juce::String noGenreName (",");
    constexpr int anyGenre = -1, noGenre = -2;

    /** Where a value came from, for its tooltip. */
    juce::String sourceText (Source s)
    {
        switch (s)
        {
            case Source::fileName:       return "From the file's name";
            case Source::folderName:     return "From the folder's name";
            case Source::acidChunk:      return "From the file's loop information";
            case Source::appleLoopChunk: return "From the file's Apple Loop information";
            case Source::length:         return "From the loop's length";
            case Source::dawFile:        return "From Logic Pro's beat grid in the file";
            case Source::dawDatabase:    return "From Logic Pro's analysis";
            case Source::systemAnalysis: return "From the system's music analysis";
            case Source::detected:       return "Worked out from the sound";
            case Source::user:           return "Set by you";
            case Source::none:           break;
        }

        return {};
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
        addButton.setTooltip ("Add a folder of loops");
        addButton.onClick = [this] { chooseFolder(); };
        addAndMakeVisible (addButton);

        rescanButton.setButtonText ("Rescan All");
        rescanButton.setTooltip ("Check the folders for new, changed or removed loops");
        rescanButton.onClick = [this] { library.rescanAll(); };
        addAndMakeVisible (rescanButton);

        dawToggle.setButtonText ("Use Logic Pro's loop analysis where it has one");
        dawToggle.setTooltip ("Fill in missing tempos and keys from Logic Pro's analysis");
        dawToggle.onClick = [this] { library.setUseDawAnalysis (dawToggle.getToggleState()); };
        addAndMakeVisible (dawToggle);

        systemToggle.setButtonText ("Use the system's music analysis for tempos and keys names don't give");
        systemToggle.setTooltip ("Check detected tempos and keys, more slowly");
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
        else if (root.summary.failed)
            state = "Couldn't be read through: scan it again";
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
            remove.setTooltip ("Take this folder out of the library, keeping its files");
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
/** A slot: its number and loop, whether it's playing, waiting or missing, and its level. A click
    plays it (or stops it, if it's playing), or, empty, keeps the loop in hand in it; a loop dragged
    from the list goes in it. */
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
        levelSlider.setTooltip ("This slot's volume");
        MidiLearnable::mark (*this);
        MidiLearnable::unmark (levelSlider);   // not a parameter
        addAndMakeVisible (levelSlider);
        update();
    }

    /** The loop in hand, to keep in it: the browser's, played or chosen last; none if none. */
    std::function<LoopPlayerNode::Loop()> getLoopToKeep;

    /** A loop dropped on it, from the list: its root and path. */
    std::function<void (int, const juce::String&, const juce::String&)> onDropped;

    /** Every slot asked to be emptied. */
    std::function<void()> onEmptyAll;

    void update()
    {
        if (! levelSlider.isMouseButtonDown())
            levelSlider.setValue (node.getSlot (index).level, juce::dontSendNotification);

        const auto& slot = node.getSlot (index);
        const auto status = node.getSlotStatus (index);
        levelSlider.setVisible (! slot.loop.isEmpty());
        setTooltip (slot.loop.isEmpty() ? "Click to keep the loop above here, or drag one in"
                                        : status.problem.isNotEmpty() ? slot.loop.getName() + ": " + status.problem
                                        : "Play or stop " + slot.loop.getName());
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto& slot = node.getSlot (index);
        const auto status = node.getSlotStatus (index);
        const bool playing = node.getPlayingSlot() == index;
        const bool queued = node.getQueuedSlot() == index;
        auto r = getLocalBounds().toFloat().reduced (1.0f);

        const bool inHand = node.getControlSlot() == index;
        const bool empty = slot.loop.isEmpty();
        const bool over = isMouseOver();
        const auto fill = playing ? Curve::Colours::accent.withAlpha (0.28f) : empty ? Curve::Colours::surface : Curve::Colours::control;
        g.setColour (dropping ? Curve::Colours::accent.withAlpha (0.18f) : over ? fill.brighter (0.07f) : fill);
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
            g.setColour (inHand ? Curve::Colours::dimText : Curve::Colours::edge.withMultipliedAlpha (empty ? 0.6f : 1.0f));
            g.drawRoundedRectangle (r, 5.0f, 1.0f);
        }

        if (empty)
        {
            g.setColour (Curve::Colours::dimText.withAlpha (over ? 1.0f : 0.65f));
            g.setFont (juce::FontOptions (12.0f));
            g.drawText (over && getLoopToKeep != nullptr && ! getLoopToKeep().isEmpty() ? juce::String ("+ Keep Here") : juce::String (index + 1),
                        getLocalBounds(), juce::Justification::centred);
            return;
        }

        auto area = getLocalBounds().reduced (7, 4);
        area.removeFromBottom (12);   // the level

        auto top = area.removeFromTop (17);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.setColour (playing ? Curve::Colours::link : Curve::Colours::dimText);
        g.drawText (juce::String (index + 1), top.removeFromLeft (12), juce::Justification::centredLeft);

        g.setFont (juce::FontOptions (12.5f));
        g.setColour (Curve::Colours::text);
        g.drawText (slot.loop.getName(), top, juce::Justification::centredLeft, true);

        g.setFont (juce::FontOptions (11.0f));
        g.setColour (status.state == LoopPlayerNode::SlotState::missing || status.state == LoopPlayerNode::SlotState::failed
                         ? Curve::Colours::danger : Curve::Colours::dimText);
        g.drawText (stateText (slot, status, playing, queued), area, juce::Justification::centredLeft, true);
    }

    void resized() override
    {
        levelSlider.setBounds (getLocalBounds().reduced (7, 4).removeFromBottom (9));
    }

    void mouseEnter (const juce::MouseEvent&) override  { repaint(); }
    void mouseExit (const juce::MouseEvent&) override   { repaint(); }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            showMenu();
            return;
        }

        if (! getLocalBounds().contains (e.getPosition()) || e.mouseWasDraggedSinceMouseDown())
            return;

        // Empty: the loop in hand is kept here. In MIDI Learn, the slot's picked instead
        const auto* engine = getCurrentMidiEngine();

        if (node.getSlot (index).loop.isEmpty() && (engine == nullptr || ! engine->isLearning()))
        {
            if (getLoopToKeep != nullptr)
                node.keepInSlot (index, getLoopToKeep());

            return;
        }

        pressLoopParameter (node.getPlaySlotParameter (index));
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
    juce::String stateText (const LoopPlayerNode::Slot& slot, const LoopPlayerNode::SlotStatus& status, bool playing, bool queued) const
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

        if (node.getPausedSlot() == index)
            add ("Paused");

        if (! status.synced)
            add (slot.loop.tempo > 0.0 ? LoopText::tempo (slot.loop.tempo * status.speed) + " BPM"
                                       : juce::String (juce::roundToInt (status.speed * 100.0)) + "%");
        else if (status.beats > 0.0)
            add (LoopText::length (status.beats, slot.loop.beatsPerBar));

        if (std::abs (status.semitones) >= 0.005)
            add (LoopText::semitones (status.semitones));

        return text;
    }

    void showMenu()
    {
        const auto& slot = node.getSlot (index);
        const auto toKeep = getLoopToKeep != nullptr ? getLoopToKeep() : LoopPlayerNode::Loop();
        const auto file = slot.loop.getFile();

        juce::PopupMenu menu;
        menu.addItem (node.getPlayingSlot() == index ? "Stop" : "Play", ! slot.loop.isEmpty(), false, [this]
        {
            if (node.getPlayingSlot() == index)
                node.stop();
            else
                node.launch (index);
        });
        menu.addItem ("Show Its Controls", ! slot.loop.isEmpty() && node.getControlSlot() != index, false, [this] { node.editSlot (index); });
        menu.addItem (toKeep.isEmpty() ? juce::String ("Keep Loop Here") : "Keep " + toKeep.getName().quoted() + " Here", ! toKeep.isEmpty(), false,
                      [this, toKeep] { node.keepInSlot (index, toKeep); });
        menu.addSeparator();
        menu.addItem ("Show in Finder", file.existsAsFile(), false, [file] { file.revealToUser(); });
        menu.addSeparator();
        menu.addItem ("Empty Slot", ! slot.loop.isEmpty(), false, [this] { node.setSlot (index, {}); });
        menu.addItem ("Empty All Slots...", onEmptyAll != nullptr, false, [this] { onEmptyAll(); });
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withDeletionCheck (*this));
    }

    LoopPlayerNode& node;
    const int index;
    juce::Slider levelSlider;
    bool dropping = false;
};

//==============================================================================
/** The kinds of loop, or their genres, side by side, to pick one of with a click, the first being
    any; and at the right, if it's given an onFavorites, only favorites. Those that don't fit are
    reached by swiping, dragging, or the arrow at that end. */
class LoopChoiceRow final : public juce::Component,
                             public juce::SettableTooltipClient
{
public:
    explicit LoopChoiceRow (const juce::String& tip) : choiceTip (tip)    { setTooltip (tip); }

    struct Choice { int filter; juce::String name; };

    std::function<void (int)> onPick;
    std::function<void()> onFavorites;

    /** One right-clicked. */
    std::function<void (int)> onMenu;

    void setChoices (std::vector<Choice> c)
    {
        choices = std::move (c);
        resized();
        repaint();
    }

    void show (int filter, bool onlyFavorites)
    {
        if (std::exchange (favorites, onlyFavorites) != onlyFavorites)
            repaint();

        if (std::exchange (chosen, filter) != filter)
        {
            showChosen();
            repaint();
        }
    }

    void resized() override
    {
        // Each as wide as its name, with what room there is shared out, up to a point
        const auto font = juce::Font (juce::FontOptions (fontSize));
        areas.clear();
        row = getLocalBounds();

        if (onFavorites != nullptr)
        {
            favoritesArea = row.removeFromRight (juce::roundToInt (juce::GlyphArrangement::getStringWidth (font, favoritesText())) + 20);
            row.removeFromRight (10);
        }

        std::vector<float> widths;
        float total = 0;

        for (const auto& c : choices)
        {
            widths.push_back (juce::GlyphArrangement::getStringWidth (font, c.name));
            total += widths.back();
        }

        const auto padding = choices.empty() ? 0.0f : juce::jlimit (12.0f, 20.0f, ((float) row.getWidth() - total) / (float) choices.size());
        auto x = 0.0f;

        for (const auto w : widths)
        {
            areas.push_back ({ x, 0.0f, w + padding, (float) getHeight() });
            x += w + padding;
        }

        furthest = juce::jmax (0.0f, x - (float) row.getWidth());

        if (furthest < 1.0f)
            furthest = 0.0f;

        scrollTo (scroll);

        if (std::exchange (laidOut, row.getWidth()) != row.getWidth())
            showChosen();
    }

    void paint (juce::Graphics& g) override
    {
        g.setFont (juce::FontOptions (fontSize));

        if (onFavorites != nullptr)
            draw (g, favoritesArea.toFloat(), favoritesText(), favorites, over == overFavorites);

        g.reduceClipRegion (row);

        for (size_t i = 0; i < choices.size() && i < areas.size(); ++i)
            draw (g, areas[i].translated (-scroll, 0.0f).reduced (1.0f, 0.0f), choices[i].name, choices[i].filter == chosen, over == (int) i);

        // Where there's more: faded out under an arrow
        for (const bool right : { false, true })
        {
            if (! canScroll (right))
                continue;

            const auto area = arrowArea (right);
            const auto outer = right ? area.getRight() : area.getX(), inner = right ? area.getX() : area.getRight();
            juce::ColourGradient fade (Curve::Colours::canvas, outer, 0.0f, Curve::Colours::canvas.withAlpha (0.0f), inner, 0.0f, false);
            fade.addColour (0.6, Curve::Colours::canvas);
            g.setGradientFill (fade);
            g.fillRect (area);

            const auto x = right ? area.getRight() - 9.0f : area.getX() + 9.0f, y = area.getCentreY(), way = right ? 1.0f : -1.0f;
            juce::Path arrow;
            arrow.startNewSubPath (x - 2.0f * way, y - 4.5f);
            arrow.lineTo (x + 2.5f * way, y);
            arrow.lineTo (x - 2.0f * way, y + 4.5f);
            g.setColour (over == (right ? overRight : overLeft) ? Curve::Colours::text : Curve::Colours::dimText);
            g.strokePath (arrow, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    void mouseMove (const juce::MouseEvent& e) override     { setOver (at (e.position)); }
    void mouseExit (const juce::MouseEvent&) override       { setOver (-1); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        scrollAtPress = scroll;
        dragging = false;

        if (const auto i = at (e.position); e.mods.isPopupMenu() && juce::isPositiveAndBelow (i, (int) choices.size()) && onMenu != nullptr)
            onMenu (choices[(size_t) i].filter);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() || furthest <= 0.0f || ! row.contains (e.getMouseDownPosition()))
            return;

        dragging = dragging || std::abs (e.getDistanceFromDragStartX()) > 4;

        if (dragging)
            scrollTo (scrollAtPress - (float) e.getDistanceFromDragStartX());
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const auto i = at (e.position);

        if (e.mods.isPopupMenu() || std::exchange (dragging, false) || i != at (e.mouseDownPosition))
            return;

        if (i == overFavorites)
        {
            onFavorites();
        }
        else if (i == overLeft || i == overRight)
        {
            scrollTo (scroll + (i == overRight ? 0.7f : -0.7f) * (float) row.getWidth());
            setOver (at (e.position));
        }
        else if (juce::isPositiveAndBelow (i, (int) choices.size()) && onPick != nullptr)
        {
            // Again, for all of them
            onPick (choices[(size_t) i].filter == chosen ? choices.front().filter : choices[(size_t) i].filter);
        }
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        if (furthest <= 0.0f)
        {
            juce::Component::mouseWheelMove (e, wheel);
            return;
        }

        // Sideways, or up and down for a mouse with only that
        const auto by = std::abs (wheel.deltaX) > std::abs (wheel.deltaY) ? wheel.deltaX : wheel.deltaY;
        scrollTo (scroll - by * 220.0f);
        setOver (at (e.position));
    }

private:
    static constexpr int overFavorites = 1000, overLeft = 1001, overRight = 1002;
    static constexpr float fontSize = 13.0f;
    static juce::String favoritesText()     { return juce::String::fromUTF8 ("\xe2\x98\x85 Favorites"); }

    static void draw (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& name, bool on, bool isOver)
    {
        if (on || isOver)
        {
            g.setColour (on ? Curve::Colours::accent.withAlpha (0.85f) : Curve::Colours::control);
            g.fillRoundedRectangle (r, juce::jmin (r.getHeight() * 0.5f, 11.0f));
        }

        g.setColour (on ? juce::Colours::white : isOver ? Curve::Colours::text : Curve::Colours::dimText);
        g.drawText (name, r, juce::Justification::centred, false);
    }

    bool canScroll (bool right) const       { return right ? scroll < furthest - 0.5f : scroll > 0.5f; }

    juce::Rectangle<float> arrowArea (bool right) const
    {
        auto r = row.toFloat();
        return right ? r.removeFromRight (30.0f) : r.removeFromLeft (30.0f);
    }

    void scrollTo (float x)
    {
        x = juce::jlimit (0.0f, furthest, x);

        if (std::abs (std::exchange (scroll, x) - x) > 0.01f)
            repaint();
    }

    // Clear of the arrows
    void showChosen()
    {
        for (size_t i = 0; i < choices.size() && i < areas.size(); ++i)
        {
            if (choices[i].filter != chosen)
                continue;

            if (areas[i].getX() - 30.0f < scroll)
                scrollTo (areas[i].getX() - 30.0f);
            else if (areas[i].getRight() + 30.0f > scroll + (float) row.getWidth())
                scrollTo (areas[i].getRight() + 30.0f - (float) row.getWidth());
        }
    }

    int at (juce::Point<float> p) const
    {
        if (onFavorites != nullptr && favoritesArea.toFloat().contains (p))
            return overFavorites;

        if (! row.toFloat().contains (p))
            return -1;

        for (const bool right : { false, true })
            if (canScroll (right) && arrowArea (right).contains (p))
                return right ? overRight : overLeft;

        for (size_t i = 0; i < areas.size(); ++i)
            if (areas[i].contains (p.translated (scroll, 0.0f)))
                return (int) i;

        return -1;
    }

    void setOver (int i)
    {
        if (std::exchange (over, i) == i)
            return;

        setTooltip (i == overFavorites ? "Show only loops you've starred" : i == overLeft || i == overRight ? "Show more" : choiceTip);
        repaint();
    }

    juce::String choiceTip;
    std::vector<Choice> choices;
    std::vector<juce::Rectangle<float>> areas;      // before scrolling
    juce::Rectangle<int> row, favoritesArea;
    float scroll = 0.0f, furthest = 0.0f, scrollAtPress = 0.0f;
    int chosen = -1, over = -1, laidOut = 0;
    bool favorites = false, dragging = false;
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

        deck.onPlay = [this]
        {
            updatePlayButton();   // the loop chosen, as the library has it now
            pressLoopParameter (node.getPlayPauseParameter());
        };
        deck.findEntry = [this] (const LoopPlayerNode::Loop& loop) { return entryOf (loop); };
        addAndMakeVisible (deck);

        chooseWhetherSlotsShow();

        slotsButton.setButtonText ("Slots");
        slotsButton.setClickingTogglesState (true);
        slotsButton.setToggleState (state[showSlotsId], juce::dontSendNotification);
        slotsButton.setTooltip ("Show eight slots to keep loops in");
        slotsButton.onClick = [this]
        {
            state.setProperty (showSlotsId, slotsButton.getToggleState(), nullptr);
            showSlots();
            resized();
        };
        addAndMakeVisible (slotsButton);

        previousButton.setButtonText (juce::String::fromUTF8 ("\xe2\x97\x80")); // ◀
        previousButton.setTooltip ("Play the previous slot");
        previousButton.onClick = [this] { pressLoopParameter (node.getPreviousParameter()); };
        previousButton.setConnectedEdges (juce::Button::ConnectedOnRight);
        nextButton.setButtonText (juce::String::fromUTF8 ("\xe2\x96\xb6")); // ▶
        nextButton.setTooltip ("Play the next slot");
        nextButton.onClick = [this] { pressLoopParameter (node.getNextParameter()); };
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
            view->getLoopToKeep = [this] { return loopInHand(); };
            view->onEmptyAll = [this] { emptySlots(); };
            view->onDropped = [this] (int slot, const juce::String& root, const juce::String& path)
            {
                node.keepInSlot (slot, loopAt (juce::File (root), path));
            };
            addChildComponent (*view);
            view->setVisible (state[showSlotsId]);
            slotViews.push_back (std::move (view));
        }

        emptyButton.setButtonText ("Empty");
        emptyButton.setTooltip ("Empty every slot");
        emptyButton.onClick = [this] { emptySlots(); };
        addChildComponent (emptyButton);
        showEmptyButton();

        foldersButton.setButtonText ("Folders");
        foldersButton.setClickingTogglesState (true);
        foldersButton.setTooltip ("Choose the folders loops come from");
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

        // Down into the list, to go through what was found with the arrow keys
        search.onReturnKey = [this]
        {
            table.grabKeyboardFocus();

            if (table.getSelectedRow() < 0 && ! rows.empty())
                table.selectRow (0);
        };

        kindPicker.onPick = [this] (int filter) { state.setProperty (kindId, filter, nullptr); refilter(); };
        kindPicker.onFavorites = [this] { state.setProperty (favoritesId, ! onlyFavorites(), nullptr); refilter(); };
        addAndMakeVisible (kindPicker);

        genrePicker.onPick = [this] (int filter)
        {
            state.setProperty (genreId, filter == anyGenre ? juce::String() : filter == noGenre ? noGenreName : library->getGenreName (filter), nullptr);
            refilter();
        };
        genrePicker.onMenu = [this] (int filter) { showGenreMenu (filter); };
        addAndMakeVisible (genrePicker);

        clearButton.setButtonText ("Clear Filters");
        clearButton.setTooltip ("Show every loop");
        clearButton.onClick = [this] { clearFilters(); };
        addChildComponent (clearButton);

        tempoBox.addItem ("Any tempo", 1 + (int) TempoFilter::any);
        tempoBox.addItem (juce::String::fromUTF8 ("Tempo \xc2\xb1 5%"), 1 + (int) TempoFilter::near5);
        tempoBox.addItem (juce::String::fromUTF8 ("Tempo \xc2\xb1 10%"), 1 + (int) TempoFilter::near10);
        tempoBox.addItem (juce::String::fromUTF8 ("Tempo \xc2\xb1 20%"), 1 + (int) TempoFilter::near20);
        tempoBox.addItem ("Tempo range", 1 + (int) TempoFilter::range);
        tempoBox.setTooltip ("Show only loops near the Transport's tempo, or in a range");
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
        keyBox.setTooltip ("Show only loops in this key");
        addAndMakeVisible (keyBox);

        packBox.setTooltip ("Show only loops from this pack");
        addAndMakeVisible (packBox);

        showBox.addItem ("Loops", 1 + (int) Show::loops);
        showBox.addItem ("Loops and one-shots", 1 + (int) Show::all);
        showBox.addItem ("One-shots", 1 + (int) Show::oneShots);
        showBox.setTooltip ("Loops, one-shots or both");
        addAndMakeVisible (showBox);

        // Each box's choice, from the state, then kept in it
        tempoBox.setSelectedId (1 + (int) state.getProperty (tempoId, (int) TempoFilter::any), juce::dontSendNotification);
        keyBox.setSelectedId (keyFilterToId ((int) state.getProperty (keyId, -1)), juce::dontSendNotification);
        showBox.setSelectedId (1 + (int) getShow(), juce::dontSendNotification);

        tempoBox.onChange = [this] { state.setProperty (tempoId, tempoBox.getSelectedId() - 1, nullptr); resized(); refilter(); };
        keyBox.onChange = [this] { state.setProperty (keyId, idToKeyFilter (keyBox.getSelectedId()), nullptr); refilter(); };
        showBox.onChange = [this] { state.setProperty (showId, showBox.getSelectedId() - 1, nullptr); showTypeColumn(); refilter(); };
        packBox.onChange = [this]
        {
            state.setProperty (packId, packBox.getSelectedId() > 1 ? packBox.getText() : juce::String(), nullptr);
            refilter();
        };

        // The list
        auto& header = table.getHeader();
        const auto flags = juce::TableHeaderComponent::defaultFlags & ~juce::TableHeaderComponent::draggable;
        header.addColumn ({}, favoriteColumn, 28, 28, 28, juce::TableHeaderComponent::visible);
        header.addColumn ("Name", nameColumn, 340, 120, -1, flags);
        header.addColumn ("Pack", packColumn, 190, 60, -1, flags);
        header.addColumn ("Kind", kindColumn, 116, 60, -1, flags);
        header.addColumn ("Tempo", tempoColumn, 72, 56, -1, flags);
        header.addColumn ("Stretch", fitColumn, 78, 62, -1, flags);
        header.addColumn ("Key", keyColumn, 78, 50, -1, flags);
        header.addColumn ("Bars", barsColumn, 60, 46, -1, flags);
        header.addColumn ("Type", typeColumn, 76, 56, -1, flags);
        header.setStretchToFitActive (true);
        header.setColour (juce::TableHeaderComponent::backgroundColourId, Curve::Colours::control);
        header.setColour (juce::TableHeaderComponent::textColourId, Curve::Colours::dimText);
        header.setColour (juce::TableHeaderComponent::outlineColourId, Curve::Colours::edge);
        header.setColour (juce::TableHeaderComponent::highlightColourId, Curve::Colours::accent.withAlpha (0.3f));
        header.setSortColumnId ((int) state.getProperty (sortId, (int) fitColumn), (bool) state.getProperty (sortForwardsId, true));
        table.setHeaderHeight (24);
        table.setRowHeight (25);
        table.setOutlineThickness (0);
        table.getViewport()->setScrollBarsShown (true, false);   // its columns fit its width
        table.setModel (this);
        table.setColour (juce::ListBox::backgroundColourId, Curve::Colours::surface);
        addAndMakeVisible (table);
        showTypeColumn();

        // With no folders yet, the folders panel is open, to add one
        const bool showFolders = state.hasProperty (foldersId) ? (bool) state[foldersId] : library->getRoots().empty();
        foldersButton.setToggleState (showFolders, juce::dontSendNotification);
        folders.setVisible (showFolders);

        library->addChangeListener (this);
        node.addChangeListener (this);
        shownTempo = node.getTransportTempo();
        shownState = node.getStatesLoaded();
        rebuild();

        updatePlayButton();
        setWantsKeyboardFocus (true);
        setResizable (true, false);
        setResizeLimits (700, 540, 2400, 1600);
        setSize (getZoomSize().x, getZoomSize().y);
        startTimerHz (10);
    }

    // The slots: shown if asked for, or, the first time, if any is filled
    void chooseWhetherSlotsShow()
    {
        if (state.hasProperty (showSlotsId))
            return;

        bool any = false;

        for (int i = 0; i < LoopPlayerNode::numSlots; ++i)
            any = any || ! node.getSlot (i).loop.isEmpty();

        state.setProperty (showSlotsId, any, nullptr);
    }

    void showSlots()
    {
        const bool shown = slotsButton.getToggleState();

        for (auto& view : slotViews)
            view->setVisible (shown);

        showEmptyButton();
        previousButton.setVisible (shown);
        nextButton.setVisible (shown);
    }

    // Another scene, say, loaded while the window's open: the filters and what's shown, as saved with it
    void showLoadedState()
    {
        const auto quietly = juce::dontSendNotification;
        chooseWhetherSlotsShow();
        slotsButton.setToggleState (state[showSlotsId], quietly);
        showSlots();

        const bool showFolders = state.hasProperty (foldersId) ? (bool) state[foldersId] : library->getRoots().empty();
        foldersButton.setToggleState (showFolders, quietly);
        folders.setVisible (showFolders);

        // Saved before the list is sorted, which sets them
        const int sortColumn = (int) state.getProperty (sortId, (int) fitColumn);
        const bool sortForwards = (bool) state.getProperty (sortForwardsId, true);

        search.setText (state[searchId].toString(), quietly);
        tempoRange.setMinAndMaxValues ((double) state.getProperty (tempoLowId, 80.0), (double) state.getProperty (tempoHighId, 130.0), quietly);
        tempoBox.setSelectedId (1 + (int) state.getProperty (tempoId, (int) TempoFilter::any), quietly);
        keyBox.setSelectedId (keyFilterToId ((int) state.getProperty (keyId, -1)), quietly);
        showBox.setSelectedId (1 + (int) getShow(), quietly);
        showTypeColumn();
        table.getHeader().setSortColumnId (sortColumn, sortForwards);
        rebuild();
        resized();
    }

    ~LoopPlayerEditor() override
    {
        stopTimer();

        library->removeChangeListener (this);
        node.removeChangeListener (this);
        table.setModel (nullptr);
        node.editorBeingDeleted (this);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Curve::Colours::canvas);

        g.setColour (Curve::Colours::dimText);
        g.setFont (juce::FontOptions (12.0f).withFeatureEnabled ("tnum"));
        g.drawText (statusText(), statusArea, juce::Justification::centredLeft, true);
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        // An empty list, and why
        if (! rows.empty())
            return;

        const auto area = table.getBounds().withTrimmedTop (table.getHeaderHeight());
        const bool noFolders = library->getRoots().empty();
        const bool reading = library->isScanning() && totalLoops == 0;
        g.setColour (Curve::Colours::dimText);
        g.setFont (juce::FontOptions (14.0f));
        g.drawText (noFolders ? "Add a folder of loops to start" : reading ? "Looking for loops..." : "No loops match",
                    area, juce::Justification::centred);
    }

    /** Space plays or pauses, wherever the keys go, but in a text box. */
    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key != juce::KeyPress::spaceKey)
            return false;

        deck.onPlay();
        return true;
    }

    // Zoomed, and as it first opens: every control showing, at its normal size
    juce::Point<int> getZoomSize() const override   { return { 1060, 760 }; }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14, 10);

        auto top = r.removeFromTop (30);
        titleLabel.setBounds (top.removeFromLeft (130));
        foldersButton.setBounds (top.removeFromRight (80).reduced (0, 2));
        top.removeFromRight (6);
        slotsButton.setBounds (top.removeFromRight (64).reduced (0, 2));

        // The loop in hand, its picture taller in a taller window
        r.removeFromTop (6);
        deck.setBounds (r.removeFromTop (LoopDeck::heightWithoutWave + juce::jlimit (40, 110, 40 + (getHeight() - 540) / 6)));

        // The slots
        auto strip = slotsButton.getToggleState() ? r.removeFromTop (62).withTrimmedTop (8) : juce::Rectangle<int>();
        const int gapBetween = 6;
        auto beside = strip.removeFromLeft (52);

        if (emptyButton.isVisible())
        {
            emptyButton.setBounds (beside.removeFromBottom (juce::jmin (24, beside.getHeight())));
            beside.removeFromBottom (juce::jmin (4, beside.getHeight()));
        }

        auto arrows = beside.withSizeKeepingCentre (52, juce::jmin (26, beside.getHeight()));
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
        search.setBounds (filters.removeFromLeft (juce::jmax (180, filters.getWidth() / 3)));

        const int gap = 8;
        const int boxes = 4;
        const int boxWidth = juce::jmax (90, (filters.getWidth() - gap * boxes) / boxes);
        r.removeFromTop (6);
        kindPicker.setBounds (r.removeFromTop (22));
        r.removeFromTop (4);
        genrePicker.setBounds (r.removeFromTop (22));

        for (auto* box : { &tempoBox, &keyBox, &packBox, &showBox })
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
        clearButton.setBounds (statusArea.removeFromRight (100));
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
        bool favorite = false;
        Loops::Genres genres = 0;
    };

    LoopPlayerNode& node;
    juce::ValueTree state;
    juce::SharedResourcePointer<Loops::LoopLibrary> library;
    LoopFoldersPanel folders;
    LoopDeck deck { node, *library };
    LoopChoiceRow kindPicker { "Show only this kind of loop" }, genrePicker { "Show only this genre; right-click a loop to set or add one" };

    juce::Label titleLabel, tempoRangeLabel;
    juce::TextButton clearButton, slotsButton, foldersButton, previousButton, nextButton, emptyButton;
    std::vector<std::unique_ptr<LoopSlotView>> slotViews;
    juce::Slider tempoRange;
    juce::TextEditor search;
    juce::ComboBox tempoBox, keyBox, packBox, showBox;
    int shownState = 0;         // see LoopPlayerNode::getStatesLoaded()
    juce::TableListBox table;
    juce::Rectangle<int> statusArea;
    DrawnState deckDrawn;

    std::vector<std::shared_ptr<const Loops::LoopIndex>> held;   // the indexes the rows point into
    std::vector<juce::File> heldRoots;
    std::vector<std::vector<int>> versionCounts;                // a group's size, by leader, a root each
    std::vector<std::vector<Loops::Genres>> genres;             // each entry's, a root each
    std::vector<Row> rows;
    int totalLoops = 0;
    double shownTempo = 120.0;
    bool keepSelectionVisible = true;
    bool showingChosen = false;             // the list's selection is being put back, not made

    //==============================================================================
    // A key filter: -1 any, otherwise root * 2, plus 1 for minor
    static int keyFilterToId (int filter)   { return filter < 0 ? 1 : 100 + filter; }
    static int idToKeyFilter (int id)       { return id < 100 ? -1 : id - 100; }

    double transportTempo() const           { return shownTempo; }
    bool onlyFavorites() const              { return state.getProperty (favoritesId, false); }

    /** What's shown; one kept that's no longer offered shows one-shots, as it did. */
    Show getShow() const
    {
        return (Show) juce::jlimit ((int) Show::loops, (int) Show::oneShots, (int) state.getProperty (showId, (int) Show::loops));
    }

    /** The genre filter, from its name: any, if there's none called that now. */
    int genreFilter() const
    {
        const auto name = state[genreId].toString();
        return name.isEmpty() ? anyGenre : name == noGenreName ? noGenre : library->findGenre (name);
    }

    /** The Type column, only when there's more than one type to tell apart. */
    void showTypeColumn()
    {
        table.getHeader().setColumnVisible (typeColumn, getShow() == Show::all);
    }

    bool isFiltered() const
    {
        return state[searchId].toString().isNotEmpty() || state[packId].toString().isNotEmpty() || onlyFavorites()
            || (int) state.getProperty (kindId, anyKind) != anyKind || (int) state.getProperty (keyId, -1) >= 0
            || genreFilter() != anyGenre || (int) state.getProperty (tempoId, (int) TempoFilter::any) != (int) TempoFilter::any;
    }

    void clearFilters()
    {
        state.setProperty (searchId, juce::String(), nullptr);
        state.setProperty (packId, juce::String(), nullptr);
        state.setProperty (favoritesId, false, nullptr);
        state.setProperty (kindId, anyKind, nullptr);
        state.setProperty (genreId, juce::String(), nullptr);
        state.setProperty (tempoId, (int) TempoFilter::any, nullptr);
        tempoBox.setSelectedId (1 + (int) TempoFilter::any, juce::dontSendNotification);
        state.setProperty (keyId, -1, nullptr);
        search.setText ({}, juce::dontSendNotification);
        packBox.setSelectedId (1, juce::dontSendNotification);
        keyBox.setSelectedId (1, juce::dontSendNotification);
        resized();
        refilter();
    }

    juce::String statusText() const
    {
        juce::String text = juce::String ((int) rows.size()) + " of " + juce::String (totalLoops) + " loops";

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
        genres.clear();
        Loops::Genres genresThere = 0;
        bool anyWithout = false;
        juce::StringArray packs;
        std::set<int> kindsThere;

        for (const auto& r : library->getRoots())
        {
            if (r->index == nullptr)
                continue;

            held.push_back (r->index);
            heldRoots.push_back (r->folder);

            const auto& entries = r->index->getEntries();
            std::vector<int> counts (entries.size(), 0);
            std::vector<Loops::Genres> each (entries.size(), 0);

            for (size_t i = 0; i < entries.size(); ++i)
            {
                if (entries[i].leader >= 0 && (size_t) entries[i].leader != i)
                    ++counts[(size_t) entries[i].leader];

                each[i] = Loops::LoopLibrary::getGenres (*r, entries[i].info);
                genresThere |= each[i];
                anyWithout = anyWithout || each[i] == 0;
                kindsThere.insert ((int) entries[i].info.kind.value);

                if (entries[i].info.role.value == Loops::Role::loop && ! entries[i].info.pack.empty())
                    packs.addIfNotAlreadyThere (juce::String::fromUTF8 (entries[i].info.pack.c_str()));
            }

            versionCounts.push_back (std::move (counts));
            genres.push_back (std::move (each));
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

        // The kinds there are
        std::vector<LoopChoiceRow::Choice> choices { { anyKind, "Any Kind" }, { anyDrums, "Drums" } };

        for (auto k : kinds)
            if (kindsThere.count ((int) k) > 0)
                choices.push_back ({ (int) k, kindChoiceName (k) });

        kindPicker.setChoices (std::move (choices));

        // The genres there are, the one chosen, even once nothing's left in it, and the user's own
        const int chosenGenre = genreFilter();
        choices = { { anyGenre, "Any Genre" } };

        for (int i = 0; i < library->getNumGenres(); ++i)
            if (const auto name = library->getGenreName (i);
                name.isNotEmpty() && (Loops::hasGenre (genresThere, (Loops::Genre) i) || i == chosenGenre || Loops::LoopLibrary::isOwnGenre (i)))
                choices.push_back ({ i, name });

        if (anyWithout || chosenGenre == noGenre)
            choices.push_back ({ noGenre, "No Genre" });

        genrePicker.setChoices (std::move (choices));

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

    static juce::String kindChoiceName (Kind k)
    {
        return k == Kind::unknown ? "Other" : k == Kind::kickAndSnare ? "Kick + Snare" : k == Kind::fullKit ? "Full Kit"
             : k == Kind::top ? "Tops" : k == Kind::fill ? "Fills" : LoopText::capitalized (Loops::kindName (k));
    }

    bool kindMatches (Kind k) const
    {
        const int filter = state.getProperty (kindId, anyKind);
        return filter == anyKind || (filter == anyDrums ? Loops::isDrumKind (k) : (int) k == filter);
    }

    static bool genreMatches (Loops::Genres g, int filter)
    {
        return filter == anyGenre || (filter == noGenre ? g == 0 : Loops::hasGenre (g, (Loops::Genre) filter));
    }

    bool showMatches (const Loops::LoopInfo& info) const
    {
        using Loops::Role;
        switch (getShow())
        {
            // Those that may be either only if they say a tempo: the rest are nearly all single sounds,
            // which analysis may still find a tempo in
            case Show::loops:              return info.role.value == Role::loop
                                                  || (info.role.value == Role::unknown && info.tempo.known()
                                                      && info.tempo.source != Source::detected && info.tempo.source != Source::systemAnalysis);
            case Show::all:                return true;
            case Show::oneShots:           return info.role.value == Role::oneShot;
        }

        return true;
    }

    bool tempoMatches (const Loops::LoopInfo& info) const
    {
        const auto filter = (TempoFilter) (int) state.getProperty (tempoId, (int) TempoFilter::any);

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
        const bool favoritesOnly = onlyFavorites();
        kindPicker.show ((int) state.getProperty (kindId, anyKind), favoritesOnly);
        const auto genre = genreFilter();
        genrePicker.show (genre, false);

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

                if (! kindMatches (info.kind.value) || ! genreMatches (genres[r][i], genre) || ! tempoMatches (info) || ! keyMatches (info)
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

                const bool favorite = library->isFavorite (heldRoots[r], e.facts.relativePath);

                if (favoritesOnly && ! favorite)
                    continue;

                Row row;
                row.favorite = favorite;
                row.genres = genres[r][i];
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

        tempoRangeLabel.setText (juce::String::fromUTF8 ("Tempo ") + LoopText::tempo (tempoRange.getMinValue()) + " to "
                                 + LoopText::tempo (tempoRange.getMaxValue()), juce::dontSendNotification);
        table.updateContent();
        table.repaint();
        selectChosen();
        clearButton.setVisible (isFiltered() || (rows.empty() && totalLoops > 0));
        repaint();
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
                case keyColumn:
                    if (x.key.known() != y.key.known())
                        return x.key.known();

                    c = compare (x.key.value.root * 3 + (int) x.key.value.mode, y.key.value.root * 3 + (int) y.key.value.mode); break;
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
        const juce::ScopedValueSetter<bool> showing (showingChosen, true);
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

    // A click plays it, or stops it if it's the one playing, or plays it on if it's paused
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
        else if (toggle && node.getPausedSlot() == LoopPlayerNode::auditionSlot && node.getAuditionFile() == r.file)
            node.resume();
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

    void paintCell (juce::Graphics& g, int row, int column, int width, int height, bool selected) override
    {
        if (! juce::isPositiveAndBelow (row, (int) rows.size()))
            return;

        const auto& r = rows[(size_t) row];
        const auto& info = r.entry->info;
        const bool playing = node.getPlayingSlot() == LoopPlayerNode::auditionSlot && node.getAuditionFile() == r.file;
        const bool paused = node.getPausedSlot() == LoopPlayerNode::auditionSlot && node.getAuditionFile() == r.file;
        const auto textColour = ! r.online ? Curve::Colours::dimText.withAlpha (0.6f) : playing || paused ? Curve::Colours::link : Curve::Colours::text;
        auto area = juce::Rectangle<int> (0, 0, width, height).reduced (6, 0);

        auto value = [&] (const juce::String& text, bool dim = false)
        {
            g.setFont (juce::FontOptions (13.0f).withFeatureEnabled ("tnum"));
            g.setColour (dim && ! playing ? Curve::Colours::dimText.withMultipliedAlpha (r.online ? 1.0f : 0.6f) : textColour);
            g.drawText (text, area, juce::Justification::centredLeft, true);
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

            case favoriteColumn:
                // Set, or offered on the row chosen
                if (r.favorite || selected)
                {
                    juce::Path star;
                    star.addStar (juce::Rectangle<int> (0, 0, width, height).toFloat().getCentre().translated (2.0f, 0.5f), 5, 2.7f, 6.2f);
                    g.setColour (r.favorite ? Curve::Colours::warning : Curve::Colours::dimText);

                    if (r.favorite)
                        g.fillPath (star);
                    else
                        g.strokePath (star, juce::PathStrokeType (1.0f));
                }
                break;

            case packColumn:
                value (juce::String::fromUTF8 (info.pack.c_str()), true);
                break;

            case kindColumn:
                value (LoopText::kind ((int) info.kind.value), true);
                break;

            case tempoColumn:
                if (info.tempo.known())
                    value (LoopText::tempo (info.tempo.value));
                break;

            case fitColumn:
                if (info.tempo.known())
                    value (LoopText::percent (r.stretch), std::abs (r.stretch) > 0.15);
                break;

            case keyColumn:
                if (info.key.known())
                    value (juce::String (info.key.value.name()).replace ("?", ""));
                else if (info.kickNote.known())
                    value ("Kick " + LoopText::note (info.kickNote.value), true);
                break;

            case barsColumn:
                value (LoopText::bars (bars (*r.entry)));
                break;

            case typeColumn:
                value (info.role.value == Loops::Role::oneShot ? "One-shot" : info.role.value == Loops::Role::loop ? "Loop" : "", true);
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
            case favoriteColumn:    return r.favorite ? "Take off your favorites" : "Add to your favorites";
            case nameColumn:        return ! r.online ? juce::String ("Its folder isn't connected") : r.name;
            case packColumn:        return r.genres != 0 ? library->getGenreNames (r.genres) : juce::String ("No genre: right-click to set one");
            case kindColumn:        return sourceText (info.kind.source);
            case tempoColumn:       return sourceText (info.tempo.source);
            case fitColumn:         return "How much faster or slower it plays at the Transport's tempo";
            case keyColumn:         return sourceText (info.key.known() ? info.key.source : info.kickNote.source);
            default:                break;
        }

        return {};
    }

    void sortOrderChanged (int column, bool forwards) override
    {
        if (column == favoriteColumn)
            return;

        state.setProperty (sortId, column, nullptr);
        state.setProperty (sortForwardsId, forwards, nullptr);
        sortRows();
        table.updateContent();
        table.repaint();
    }

    void cellClicked (int row, int column, const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            showMenu (row);
            return;
        }

        if (column == favoriteColumn)
            toggleFavorite (row);
        else
            play (row, true);
    }

    void toggleFavorite (int row)
    {
        if (juce::isPositiveAndBelow (row, (int) rows.size()))
        {
            const auto& r = rows[(size_t) row];
            library->setFavorite (heldRoots[r.root], std::string (r.entry->facts.relativePath), ! r.favorite);
        }
    }

    void returnKeyPressed (int row) override    { play (row, true); }

    // Moving through the list with the keys while a loop plays plays each in turn; while nothing does,
    // readies each, to be seen and set up, and to play at once
    void selectedRowsChanged (int row) override
    {
        if (showingChosen || ! juce::isPositiveAndBelow (row, (int) rows.size()))
            return;

        choose (row);

        if (juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
            return;     // a click, which plays it

        if (node.isAuditioning() && rows[(size_t) row].file != node.getAuditionFile())
            play (row, false);
        else if (! node.isActive() && rows[(size_t) row].online)
            node.cue (loopOf (rows[(size_t) row]));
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
                               [this, i, loop]
                               {
                                   node.keepInSlot (i, loop);

                                   // Shown, to see where it went
                                   if (! slotsButton.getToggleState())
                                       slotsButton.setToggleState (true, juce::sendNotification);
                               });
        }

        const bool favorite = rows[(size_t) row].favorite;

        // The loop, not its row, which may hold another by the time it's chosen
        menu.addItem ("Play", rows[(size_t) row].online, false, [this, loop] { node.audition (loop); updatePlayButton(); });
        menu.addItem (favorite ? "Remove from Favorites" : "Add to Favorites", [this, loop, favorite]
        {
            library->setFavorite (juce::File (loop.root), loop.path.toStdString(), ! favorite);
        });
        menu.addSubMenu ("Keep in Slot", slotsMenu);
        menu.addItem ("Show in Finder", file.exists(), false, [file] { file.revealToUser(); });

        // Tempo fixes, kept in the library's index (never in the file)
        const auto& r = rows[(size_t) row];
        const auto& info = r.entry->info;
        const auto root = heldRoots[r.root];
        const auto path = r.entry->facts.relativePath;
        const auto factor = info.tempoFactor;
        const auto shown = info.tempo.known() ? info.tempo.value : 0.0;

        juce::PopupMenu lengths;
        addLoopLengths (lengths, info.seconds, info.beatsPerBar, bars (*r.entry), [this, root, path] (int count) { library->setBars (root, path, count); });

        // Its pack's genres, ticked as this loop has them
        juce::PopupMenu genresMenu;
        const auto pack = info.pack;

        for (int i = 0; i < library->getNumGenres(); ++i)
        {
            const auto genre = (Loops::Genre) i;
            const auto name = library->getGenreName (i);

            if (name.isEmpty())
                continue;

            const bool isIn = Loops::hasGenre (r.genres, genre);
            genresMenu.addItem (name, true, isIn, [this, root, pack, genre, isIn] { library->setPackGenre (root, pack, genre, ! isIn); });
        }

        genresMenu.addItem ("New Genre...", [this, root, pack]
        {
            askForGenre ("New Genre", {}, [this, root, pack] (const juce::String& name)
            {
                if (const auto added = library->addGenre (name); added >= 0)
                    library->setPackGenre (root, pack, (Loops::Genre) added, true);
            });
        });
        genresMenu.addSeparator();
        genresMenu.addItem ("As Named", library->hasPackGenres (root, pack), false, [this, root, pack] { library->clearPackGenres (root, pack); });
        menu.addSubMenu ("Genre of " + juce::String::fromUTF8 (pack.c_str()).quoted(), genresMenu, ! pack.empty());

        menu.addSeparator();
        menu.addSubMenu ("Length", lengths, lengths.getNumItems() > 0);
        menu.addItem ("Double the Tempo" + (shown > 0 ? ": " + LoopText::tempo (shown * 2.0) + " BPM" : juce::String()),
                      shown > 0 && factor < 1.5, false, [this, root, path, factor] { library->setTempoFactor (root, path, factor * 2.0); });
        menu.addItem ("Halve the Tempo" + (shown > 0 ? ": " + LoopText::tempo (shown / 2.0) + " BPM" : juce::String()),
                      shown > 0 && factor > 0.75, false, [this, root, path, factor] { library->setTempoFactor (root, path, factor / 2.0); });
        menu.showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (*this));
    }

    /** One of the user's own genres, right-clicked. */
    void showGenreMenu (int genre)
    {
        if (! Loops::LoopLibrary::isOwnGenre (genre))
            return;

        juce::PopupMenu menu;
        const auto name = library->getGenreName (genre);
        menu.addItem ("Rename...", [this, genre, name]
        {
            askForGenre ("Rename Genre", name, [this, genre, name] (const juce::String& to)
            {
                const bool wasChosen = genreFilter() == genre;

                if (library->getGenreName (genre) == name && library->renameGenre (genre, to) && wasChosen)
                {
                    state.setProperty (genreId, library->getGenreName (genre), nullptr);
                    rebuild();
                }
            });
        });
        menu.addItem ("Delete " + name.quoted(), [this, genre, name]
        {
            if (library->getGenreName (genre) == name)
                library->removeGenre (genre);
        });
        menu.showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (*this));
    }

    void askForGenre (const juce::String& title, const juce::String& now, std::function<void (const juce::String&)> use)
    {
        auto* alert = new juce::AlertWindow (title, {}, juce::AlertWindow::NoIcon, this);
        alert->addTextEditor ("name", now, "Name:");
        alert->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        alert->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        alert->enterModalState (true, juce::ModalCallbackFunction::create ([safe = SafePointer<LoopPlayerEditor> (this), alert, take = std::move (use)] (int result)
        {
            if (result == 1 && safe != nullptr)
                take (alert->getTextEditorContents ("name"));
        }), true);
        alert->getTextEditor ("name")->grabKeyboardFocus();
    }

    int countFilledSlots() const
    {
        int filled = 0;

        for (int i = 0; i < LoopPlayerNode::numSlots; ++i)
            filled += node.getSlot (i).loop.isEmpty() ? 0 : 1;

        return filled;
    }

    /** Empties every slot, asking first: how each was set up goes with it. */
    void emptySlots()
    {
        const auto filled = countFilledSlots();

        if (filled == 0)
            return;

        auto options = juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::QuestionIcon, "Empty All Slots",
                                                                     filled == 1 ? juce::String ("Take the loop out of its slot?")
                                                                                 : "Take the " + juce::String (filled) + " loops out of their slots?",
                                                                     "Empty", "Cancel", this);
        juce::AlertWindow::showAsync (options, [safe = SafePointer<LoopPlayerEditor> (this)] (int result)
        {
            if (safe != nullptr && result == 1)
                safe->node.emptySlots();
        });
    }

    /** Shown with the slots, once there's anything in them. */
    void showEmptyButton()
    {
        if (const bool show = slotsButton.getToggleState() && countFilledSlots() > 0; show != emptyButton.isVisible())
        {
            emptyButton.setVisible (show);
            resized();
        }
    }

    //==============================================================================
    void changeListenerCallback (juce::ChangeBroadcaster* source) override
    {
        if (source == &library.get())
        {
            folders.update();
            rebuild();
            deck.update();
            resized();
            return;
        }

        // The node: what's playing, the slots, or a preset's state
        if (std::exchange (shownState, node.getStatesLoaded()) != node.getStatesLoaded())
            showLoadedState();

        for (auto& view : slotViews)
            view->update();

        showEmptyButton();
        updatePlayButton();
        deck.update();
        table.repaint();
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

        // A slot waiting pulses
        if (const auto queued = node.getQueuedSlot(); juce::isPositiveAndBelow (queued, (int) slotViews.size()))
            slotViews[(size_t) queued]->repaint();

        updatePlayButton();

        // What the node doesn't tell of: the volume by MIDI, the Transport, and what plays or waits
        deckDrawn.add (node.getLevelParameter().get(), 0.001);
        deckDrawn.add (node.getTransportTempo(), 0.01);
        deckDrawn.add (node.isTransportPlaying());
        deckDrawn.add (node.getPlayingSlot());
        deckDrawn.add (node.getQueuedSlot());
        deckDrawn.add (node.getPausedSlot());
        deckDrawn.add (node.getControlSlot());
        deckDrawn.add ((int) node.getLaunch());

        if (deckDrawn.changed())
            deck.update();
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

    /** The browser's loop, to keep in a slot: the one it played or readied last, or the one chosen. */
    LoopPlayerNode::Loop loopInHand() const
    {
        const auto& played = node.getAuditionLoop();
        return played.isEmpty() ? chosenLoop() : played;
    }

    /** Pause while anything plays or waits to; Play otherwise: for the loop paused, or the
        one chosen in the list, or the slot the controls are on. Gives the node the loop chosen, to play without the window. */
    void updatePlayButton()
    {
        const bool active = node.isActive();
        const auto chosen = chosenLoop();

        // Not in the library (yet, or its folder is gone): what the node has, if it's the same one
        if (! chosen.isEmpty() || node.getChosenLoop().path != state[pathId].toString()
            || node.getChosenLoop().root != state[rootId].toString())
            node.setChosenLoop (chosen);

        const auto& toPlay = node.getChosenLoop();
        const auto slot = node.getControlSlot();
        const bool canPlay = ! toPlay.isEmpty() && fileExists (toPlay.getFile());
        const bool canPlaySlot = ! node.getSlot (slot < LoopPlayerNode::numSlots ? slot : node.getSelectedSlot()).loop.isEmpty();
        const bool paused = node.getPausedSlot() >= 0;
        deck.setPlayButton (active || paused || canPlay || canPlaySlot, active ? "Pause" : paused ? "Play on from here" : "Play");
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

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LoopPlayerEditor)
};

//==============================================================================
juce::AudioProcessorEditor* LoopPlayerNode::createEditor()
{
    return new LoopPlayerEditor (*this);
}
