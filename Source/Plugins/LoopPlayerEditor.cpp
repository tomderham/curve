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


// The Loop Player's window: a browser of the loops in the user's loop folders. Filters (search,
// kind, tempo, key, pack, loops or one-shots) over a list sorted by how near each loop is to the
// Transport's tempo; a click plays a loop, round and round, and a second click stops it. The
// folders, and whether a DAW's analysis is used, are in a panel opened from Folders.

#include "LoopPlayerNode.h"
#include "../Loops/LoopLibrary.h"
#include "../UI/CurveColours.h"

namespace
{
    using Loops::Kind;
    using Loops::Source;
    using Entry = Loops::LoopIndex::Entry;

    // Columns
    enum Column { nameColumn = 1, packColumn, kindColumn, tempoColumn, fitColumn, keyColumn, barsColumn, typeColumn };

    // The browser's state, as kept with the preset (see LoopPlayerNode::getBrowserState())
    const juce::Identifier searchId ("search"), kindId ("kind"), packId ("pack"), keyId ("key"), showId ("show"),
                           tempoId ("tempo"), tempoLowId ("tempoLow"), tempoHighId ("tempoHigh"),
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
            case Source::dawFile:        return "DAW grid";
            case Source::dawDatabase:    return "DAW";
            case Source::none:           break;
        }

        return {};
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
        addButton.setTooltip ("Add a folder of loops. Curve only reads it: its index is kept in Curve's own folder");
        addButton.onClick = [this] { chooseFolder(); };
        addAndMakeVisible (addButton);

        rescanButton.setButtonText ("Rescan All");
        rescanButton.setTooltip ("Read the folders again for loops added, changed or removed");
        rescanButton.onClick = [this] { library.rescanAll(); };
        addAndMakeVisible (rescanButton);

        dawToggle.setButtonText ("Use the DAW's loop analysis where it has one");
        dawToggle.setTooltip ("If your DAW has analyzed these folders in its loop library, its tempos, keys and instrument "
                              "labels fill in what the names don't give");
        dawToggle.onClick = [this] { library.setUseDawAnalysis (dawToggle.getToggleState()); };
        addAndMakeVisible (dawToggle);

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
            return "These folders aren't in the DAW's loop library";

        return "The DAW knows " + juce::String (registered) + " of these files and has analyzed " + juce::String (analyzed)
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
            remove.setTooltip ("Take this folder out of the library. Its files aren't touched");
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
    juce::ToggleButton dawToggle;
    juce::ListBox list;
    juce::Rectangle<int> dawSummaryArea;
    std::unique_ptr<juce::FileChooser> chooser;
};

//==============================================================================
class LoopPlayerEditor final : public juce::AudioProcessorEditor,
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

        stopButton.setButtonText ("Stop");
        stopButton.setTooltip ("Stop the loop playing");
        stopButton.onClick = [this] { node.stopAudition(); };
        addAndMakeVisible (stopButton);

        levelSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        levelSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        levelSlider.setRange (0.0, 1.0);
        levelSlider.setValue (node.getLevelParameter().get(), juce::dontSendNotification);
        levelSlider.onDragStart = [this] { node.getLevelParameter().beginChangeGesture(); };
        levelSlider.onValueChange = [this] { node.getLevelParameter().set ((float) levelSlider.getValue()); };
        levelSlider.onDragEnd = [this] { node.getLevelParameter().endChangeGesture(); };
        levelSlider.setTooltip ("Volume");
        addAndMakeVisible (levelSlider);

        foldersButton.setButtonText ("Folders");
        foldersButton.setClickingTogglesState (true);
        foldersButton.setTooltip ("The loop folders in the library, and the DAW's analysis");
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
        kindBox.setTooltip ("The kind of loop");
        addAndMakeVisible (kindBox);

        tempoBox.addItem ("Any tempo", 1 + (int) TempoFilter::any);
        tempoBox.addItem (juce::String::fromUTF8 ("Tempo \xc2\xb1 5%"), 1 + (int) TempoFilter::near5);
        tempoBox.addItem (juce::String::fromUTF8 ("Tempo \xc2\xb1 10%"), 1 + (int) TempoFilter::near10);
        tempoBox.addItem (juce::String::fromUTF8 ("Tempo \xc2\xb1 20%"), 1 + (int) TempoFilter::near20);
        tempoBox.addItem ("Tempo range", 1 + (int) TempoFilter::range);
        tempoBox.setTooltip ("Loops near the Transport's tempo, as stretching far changes their feel, or in a range");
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
        keyBox.setTooltip ("The key, for pitched loops. Loops whose names give a root but not major or minor are included");
        addAndMakeVisible (keyBox);

        packBox.setTooltip ("The pack: a library folder's top folder");
        addAndMakeVisible (packBox);

        showBox.addItem ("Loops", 1 + (int) Show::loops);
        showBox.addItem ("Loops and one-shots", 1 + (int) Show::all);
        showBox.addItem ("One-shots", 1 + (int) Show::oneShots);
        showBox.addItem ("One-shots by the DAW's flag only", 1 + (int) Show::oneShotsByDawOnly);
        showBox.setTooltip ("Loops, one-shots, or both. \"By the DAW's flag only\": files the DAW calls one-shots, "
                            "with nothing else saying so");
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

        setResizable (true, false);
        setResizeLimits (620, 360, 2400, 1600);
        setSize (980, 620);
        startTimerHz (10);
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

        // What's playing
        g.setFont (juce::FontOptions (13.0f));
        g.setColour (node.isAuditioning() ? Curve::Colours::link : Curve::Colours::dimText);
        g.drawText (node.isAuditioning() ? "Playing: " + node.getAuditionFile().getFileNameWithoutExtension()
                                         : juce::String ("Click a loop to play it; click it again to stop"),
                    nowPlayingArea, juce::Justification::centredLeft, true);

        g.setColour (Curve::Colours::dimText);
        g.setFont (juce::FontOptions (12.0f).withFeatureEnabled ("tnum"));
        g.drawText (statusText(), statusArea, juce::Justification::centredLeft, true);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14, 10);

        auto top = r.removeFromTop (30);
        titleLabel.setBounds (top.removeFromLeft (130));
        foldersButton.setBounds (top.removeFromRight (80).reduced (0, 2));
        top.removeFromRight (16);
        levelSlider.setBounds (top.removeFromRight (120));
        top.removeFromRight (8);
        stopButton.setBounds (top.removeFromRight (60).reduced (0, 2));
        top.removeFromRight (12);
        nowPlayingArea = top;

        if (folders.isVisible())
        {
            r.removeFromTop (8);
            folders.setBounds (r.removeFromTop (juce::jlimit (120, 220, 96 + 34 * (int) library->getRoots().size())));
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

    juce::Label titleLabel, tempoRangeLabel;
    juce::TextButton stopButton, foldersButton;
    juce::Slider levelSlider, tempoRange;
    juce::TextEditor search;
    juce::ComboBox kindBox, tempoBox, keyBox, packBox, showBox;
    juce::TableListBox table;
    juce::Rectangle<int> nowPlayingArea, statusArea;

    std::vector<std::shared_ptr<const Loops::LoopIndex>> held;   // the indexes the rows point into
    std::vector<juce::File> heldRoots;
    std::vector<std::vector<int>> versionCounts;                // a group's size, by leader, a root each
    std::vector<Row> rows;
    int totalLoops = 0;
    double shownTempo = 120.0;
    bool keepSelectionVisible = true;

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
                row.file = heldRoots[r].getChildFile (juce::String::fromUTF8 (e.facts.relativePath.c_str()));
                row.online = online;
                row.stretch = info.tempo.known() ? tempo / info.tempo.value - 1.0 : 0.0;
                row.versions = versionCounts[r][i];
                row.name = fileNameOf (e.facts.relativePath);
                rows.push_back (std::move (row));
            }
        }

        sortRows();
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
            node.audition (r.file);

        table.repaint();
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
        const bool playing = node.isAuditioning() && node.getAuditionFile() == r.file;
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
                if (info.tempoFolded)
                    return "Halved or doubled into 50 to 200 BPM";
                break;
            case fitColumn:
                return "How much it would be stretched to the Transport's tempo";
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
            return "The DAW's labels: " + tags.joinIntoString (", ");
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
        juce::PopupMenu menu;
        menu.addItem ("Play", [this, row] { play (row, false); });
        menu.addItem ("Show in Finder", file.exists(), false, [file] { file.revealToUser(); });
        menu.showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (*this));
    }

    //==============================================================================
    void changeListenerCallback (juce::ChangeBroadcaster* source) override
    {
        if (source == &library.get())
        {
            folders.update();
            rebuild();
            resized();
            return;
        }

        // The node: what's playing, or a preset's state
        levelSlider.setValue (node.getLevelParameter().get(), juce::dontSendNotification);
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
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LoopPlayerEditor)
};

//==============================================================================
juce::AudioProcessorEditor* LoopPlayerNode::createEditor()
{
    return new LoopPlayerEditor (*this);
}
