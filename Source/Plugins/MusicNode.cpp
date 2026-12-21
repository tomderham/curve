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

#include "MusicNode.h"
#include "DrawnState.h"
#include "MusicAppNotifications.h"
#include "../UI/CurveColours.h"
#include "../UI/ZoomableEditor.h"

#include <spawn.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#include <thread>
#include <tuple>

extern char** environ;

namespace
{
    // Inside an AppleScript string
    juce::String quoted (const juce::String& s)
    {
        return "\"" + s.replace ("\\", "\\\\").replace ("\"", "\\\"") + "\"";
    }

    juce::String formatTime (double seconds)
    {
        const auto total = juce::jmax (0, (int) seconds);
        return juce::String (total / 60) + ":" + juce::String (total % 60).paddedLeft ('0', 2);
    }

    // Durations and positions as whole tenths of a second, as AppleScript writes decimals as the
    // Mac's region does, e.g. with a comma. The app's own volume follows its state, read here
    // rather than in a script of its own, so it costs no more processes
    const char* musicNowPlayingScript = R"(
if application "Music" is running then
    tell application "Music"
        set s to player state as text
        set v to sound volume
        if s is "stopped" then return "stopped" & linefeed & v
        set t to current track
        return s & linefeed & v & linefeed & (name of t) & linefeed & (artist of t) & linefeed & (album of t) & linefeed & (round ((duration of t) * 10)) & linefeed & (round (player position * 10)) & linefeed & (persistent ID of t)
    end tell
end if
return ""
)";

    const char* spotifyNowPlayingScript = R"(
if application "Spotify" is running then
    tell application "Spotify"
        set s to player state as text
        set v to sound volume
        if s is "stopped" then return "stopped" & linefeed & v
        set t to current track
        return s & linefeed & v & linefeed & (name of t) & linefeed & (artist of t) & linefeed & (album of t) & linefeed & ((duration of t) div 100) & linefeed & (round (player position * 10)) & linefeed & (id of t) & linefeed & (artwork url of t)
    end tell
end if
return ""
)";
}

//==============================================================================
/*  Runs the node's AppleScripts, and other slow work, one at a time on a thread of its own, and
    while watching, asks the apps what's playing when asked to (see refresh()), and every so often.
*/
class MusicNode::Worker final : public juce::Thread
{
public:
    using Job = std::function<juce::String()>;
    using Done = std::function<void (const juce::String&)>;

    // onWatchToUse is called on this thread while watching, after refresh() and every so often.
    // Given here, before the thread starts, as it's never changed while it runs
    explicit Worker (std::function<void()> onWatchToUse) : Thread ("Curve Music"), onWatch (std::move (onWatchToUse))
    {
        startThread();
    }

    // A download in progress is cancelled, so the thread stops promptly rather than being killed
    // mid-read once the wait is over
    ~Worker() override
    {
        signalThreadShouldExit();
        cancelDownload();
        notify();
        stopThread (10000); // Longer than a download's timeout, so it's never killed mid-read
    }

    void cancelDownload()
    {
        const juce::ScopedLock sl (downloadLock);

        if (currentDownload != nullptr)
            currentDownload->cancel();
    }

    void add (Job job, Done done)
    {
        {
            const juce::ScopedLock sl (queueLock);
            queue.push_back ({ std::move (job), std::move (done) });
        }

        notify();
    }

    std::atomic<bool> watching { false };

    /** Asks the apps what's playing, soon, if watching: as they say it's changed, rather than every
        second, which started a script each time. Any thread. */
    void refresh()
    {
        refreshWanted = true;
        notify();
    }

    // On the worker's thread. Given up on after five seconds, e.g. an app that isn't answering, or
    // one waiting for macOS to ask whether Curve may control it, or as the worker stops.
    //
    // Started with posix_spawn, not fork() as juce::ChildProcess does: fork() holds every malloc
    // lock in Curve while it copies the process, which for a large process takes milliseconds, and
    // any thread that allocates meanwhile waits, CoreAudio's audio thread included, so the audio
    // dropped out each time a script ran. posix_spawn starts the new process without copying this one
    static juce::String runScript (const juce::String& script)
    {
        int fds[2];

        if (pipe (fds) != 0)
            return "error: osascript";

        // Not inherited by anything else Curve starts meanwhile, e.g. a plug-in scan; the script's
        // copy of the write end is made by the spawn below, which clears it for that copy
        fcntl (fds[0], F_SETFD, FD_CLOEXEC);
        fcntl (fds[1], F_SETFD, FD_CLOEXEC);

        posix_spawn_file_actions_t actions;
        posix_spawn_file_actions_init (&actions);
        posix_spawn_file_actions_addopen (&actions, 0, "/dev/null", O_RDONLY, 0);
        posix_spawn_file_actions_adddup2 (&actions, fds[1], 1);
        posix_spawn_file_actions_adddup2 (&actions, fds[1], 2);

        // Nothing else of Curve's is passed on: its files, sockets and the audio devices' ports
        posix_spawnattr_t attributes;
        posix_spawnattr_init (&attributes);
        posix_spawnattr_setflags (&attributes, POSIX_SPAWN_CLOEXEC_DEFAULT);

        const auto source = script.toStdString();
        char* argv[] = { const_cast<char*> ("/usr/bin/osascript"), const_cast<char*> ("-e"), const_cast<char*> (source.c_str()), nullptr };

        pid_t pid = 0;
        const auto spawned = posix_spawn (&pid, "/usr/bin/osascript", &actions, &attributes, argv, environ);

        posix_spawn_file_actions_destroy (&actions);
        posix_spawnattr_destroy (&attributes);
        close (fds[1]);

        if (spawned != 0)
        {
            close (fds[0]);
            return "error: osascript";
        }

        // Read as it runs, so it can't fill the pipe and wait on us
        fcntl (fds[0], F_SETFL, fcntl (fds[0], F_GETFL) | O_NONBLOCK);

        juce::MemoryOutputStream output;
        const auto started = juce::Time::getMillisecondCounter(); // elapsed is right across its wraparound
        int status = -1; // Not an exit, unless the script's reaped
        bool finished = false;

        // All there is to read now, carrying on if a signal interrupts the read
        const auto drain = [&]
        {
            char chunk[4096];

            for (;;)
            {
                const auto n = read (fds[0], chunk, sizeof (chunk));

                if (n > 0)
                    output.write (chunk, (size_t) n);
                else if (n < 0 && errno == EINTR)
                    continue;
                else
                    break;
            }
        };

        while (! finished)
        {
            drain();

            const auto waited = waitpid (pid, &status, WNOHANG);
            finished = waited == pid || (waited < 0 && errno != EINTR);

            if (! finished && (juce::Thread::currentThreadShouldExit() || juce::Time::getMillisecondCounter() - started > 5000))
            {
                kill (pid, SIGKILL);
                while (waitpid (pid, &status, 0) < 0 && errno == EINTR) {}
                close (fds[0]);
                return "error: timed out";
            }

            if (! finished)
                juce::Thread::sleep (10);
        }

        drain();
        close (fds[0]);

        const auto text = output.toString();
        return WIFEXITED (status) && WEXITSTATUS (status) == 0 ? text.trimEnd() : "error: " + text.trim();
    }

    // A download, given up on after a few seconds, or as the worker stops, which cancels it
    static juce::MemoryBlock download (const juce::String& url)
    {
        juce::MemoryBlock data;
        juce::WebInputStream stream (juce::URL (url), false);
        stream.withConnectionTimeout (3000);

        // Where the worker can cancel it from, while this waits on the network
        auto* worker = dynamic_cast<Worker*> (juce::Thread::getCurrentThread());

        struct Registered
        {
            Worker* worker;
            Registered (Worker* w, juce::WebInputStream* s) : worker (w)  { if (worker != nullptr) worker->setDownload (s); }
            ~Registered()                                                  { if (worker != nullptr) worker->setDownload (nullptr); }
        } registered (worker, &stream);

        if (juce::Thread::currentThreadShouldExit() || ! stream.connect (nullptr) || stream.isError())
            return data;

        const auto started = juce::Time::getMillisecondCounter();
        char chunk[8192];

        while (! stream.isExhausted() && data.getSize() < 10 * 1024 * 1024)
        {
            if (juce::Thread::currentThreadShouldExit() || juce::Time::getMillisecondCounter() - started > 8000)
                return {};

            const auto read = stream.read (chunk, (int) sizeof (chunk));

            if (read <= 0)
                break;

            data.append (chunk, (size_t) read);
        }

        return data;
    }

private:
    void run() override
    {
        // Asked again every so often anyway: the apps don't say when a track's moved to a new
        // place in it, e.g. with the scrubber in Music, and the position shown is counted on from
        // the last answer
        constexpr juce::uint32 askAgainAfterMs = 15000;
        auto lastWatch = juce::Time::getMillisecondCounter();

        while (! threadShouldExit())
        {
            std::pair<Job, Done> next;

            {
                const juce::ScopedLock sl (queueLock);

                if (! queue.empty())
                {
                    next = std::move (queue.front());
                    queue.pop_front();
                }
            }

            if (next.first != nullptr)
            {
                const auto result = next.first();

                // Not once it's stopping, which may be as Curve quits, after the message thread's gone
                if (next.second != nullptr && ! threadShouldExit())
                    juce::MessageManager::callAsync ([done = std::move (next.second), result] { done (result); });

                continue;
            }

            if (watching.load() && (refreshWanted.exchange (false)
                                     || juce::Time::getMillisecondCounter() - lastWatch >= askAgainAfterMs))
            {
                lastWatch = juce::Time::getMillisecondCounter();

                if (onWatch != nullptr)
                    onWatch();

                continue;
            }

            wait (100);
        }
    }

    const std::function<void()> onWatch;
    std::atomic<bool> refreshWanted { false };
    juce::CriticalSection queueLock;
    std::deque<std::pair<Job, Done>> queue;

    juce::CriticalSection downloadLock;
    juce::WebInputStream* currentDownload = nullptr;

    void setDownload (juce::WebInputStream* stream)
    {
        const juce::ScopedLock sl (downloadLock);
        currentDownload = stream;
    }
};

//==============================================================================
class MusicEditor final : public juce::AudioProcessorEditor,
                          public Curve::ZoomableEditor,
                          private juce::ChangeListener,
                          private juce::Timer,
                          private juce::ListBoxModel
{
public:
    explicit MusicEditor (MusicNode& n) : AudioProcessorEditor (n), music (n)
    {
        const auto setUp = [this] (GlyphButton& b, InternalParameter& p, int glyph, const char* tip)
        {
            b.glyph = glyph;
            b.setTooltip (juce::String (tip) + " (MIDI-learnable)");
            b.onClick = [&p]
            {
                p.beginChangeGesture();
                p.setValueNotifyingHost (1.0f);
                p.endChangeGesture();
            };
            addAndMakeVisible (b);
        };

        setUp (previousButton, music.getPreviousParameter(), 0, "Go to the previous track");
        setUp (playButton, music.getPlayPauseParameter(), 1, "Play or pause");
        setUp (nextButton, music.getNextParameter(), 3, "Go to the next track");
        playButton.large = true;

        // The app's own volume, set as it's dragged; shown as the app last said, not while it's dragged
        volumeSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        volumeSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        volumeSlider.setRange (0.0, 100.0, 1.0);
        volumeSlider.setColour (juce::Slider::trackColourId, juce::Colours::white.withAlpha (0.55f));
        volumeSlider.setColour (juce::Slider::backgroundColourId, juce::Colours::white.withAlpha (0.12f));
        volumeSlider.setColour (juce::Slider::thumbColourId, juce::Colours::white);
        volumeSlider.setTooltip ("The volume in Music or Spotify, not the Mac's (MIDI-learnable)");
        volumeSlider.setWantsKeyboardFocus (false);
        volumeSlider.onDragStart = [this] { music.getVolumeParameter().beginChangeGesture(); };
        volumeSlider.onDragEnd = [this] { music.getVolumeParameter().endChangeGesture(); };
        volumeSlider.onValueChange = [this]
        {
            auto& p = music.getVolumeParameter();
            p.setValueNotifyingHost (p.getRange().convertTo0to1 ((float) volumeSlider.getValue()));
        };
        addChildComponent (volumeSlider);

        searchBox.setTextToShowWhenEmpty ("Search your Music library", Curve::Colours::dimText);
        searchBox.setFont (juce::FontOptions (13.5f));
        searchBox.setIndents (8, 6);
        searchBox.onReturnKey = [this] { runSearch(); };
        searchBox.onTextChange = [this] { searchPending = juce::Time::getMillisecondCounter(); };
        addAndMakeVisible (searchBox);

        linkBox.setTextToShowWhenEmpty ("Paste a Spotify link and press Return", Curve::Colours::dimText);
        linkBox.setFont (juce::FontOptions (13.5f));
        linkBox.setIndents (8, 6);
        linkBox.onReturnKey = [this]
        {
            music.playSpotifyLink (linkBox.getText());
            linkBox.clear();
        };
        addChildComponent (linkBox);

        for (auto* b : { &searchTab, &playlistsTab })
        {
            b->setClickingTogglesState (true);
            b->setRadioGroupId (1);
            b->setColour (juce::TextButton::buttonOnColourId, Curve::Colours::accent);
            addAndMakeVisible (b);
        }

        searchTab.setButtonText ("Library");
        searchTab.setTooltip ("Search your Music library");
        playlistsTab.setButtonText ("Playlists");
        playlistsTab.setTooltip ("Browse your Music playlists");

        // AppleScript reaches only the library, so the catalogue is searched in Music itself
        catalogueButton.setButtonText ("Search Apple Music");
        catalogueButton.setTooltip ("Search the Apple Music catalogue in the Music app, for songs not in your library. Add them to your library to play them here");
        catalogueButton.onClick = [this]
        {
            juce::URL ("music://music.apple.com/search").withParameter ("term", searchBox.getText().trim()).launchInDefaultBrowser();
        };
        addAndMakeVisible (catalogueButton);

        emptyLabel.setFont (juce::FontOptions (13.0f));
        emptyLabel.setColour (juce::Label::textColourId, Curve::Colours::dimText);
        emptyLabel.setJustificationType (juce::Justification::centred);
        emptyLabel.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (emptyLabel);
        searchTab.setToggleState (true, juce::dontSendNotification);
        searchTab.onClick = [this] { showResults (searchResults); };
        playlistsTab.onClick = [this]
        {
            music.getPlaylists ([safeThis = SafePointer<MusicEditor> (this)] (juce::Array<MusicNode::Item> items)
            {
                if (safeThis != nullptr)
                {
                    safeThis->playlists = items;

                    if (safeThis->playlistsTab.getToggleState())
                        safeThis->showResults (items);
                }
            });
        };

        list.setModel (this);
        list.setRowHeight (40);
        list.setOutlineThickness (0);
        list.setColour (juce::ListBox::backgroundColourId, Curve::Colours::surface);
        addAndMakeVisible (list);

        allowButton.setButtonText ("Open Automation Settings...");
        allowButton.onClick = []
        {
            juce::URL ("x-apple.systempreferences:com.apple.preference.security?Privacy_Automation").launchInDefaultBrowser();
        };
        addChildComponent (allowButton);

        music.addChangeListener (this);
        music.setWatching (true);

        setResizable (true, false);
        setResizeLimits (280, 110, 1200, 1600);
        setSize (440, 560);
        startTimerHz (10);
        update();
    }

    ~MusicEditor() override
    {
        stopTimer();
        music.setWatching (false);
        music.removeChangeListener (this);
        list.setModel (nullptr);
        music.editorBeingDeleted (this);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Curve::Colours::canvas);

        const auto now = music.getNowPlaying();

        // The artwork, or a note where there's none
        const auto art = artArea.toFloat();
        g.setColour (Curve::Colours::surface);
        g.fillRoundedRectangle (art, 8.0f);

        if (now.artwork.isValid())
        {
            juce::Graphics::ScopedSaveState state (g);
            juce::Path clip;
            clip.addRoundedRectangle (art, 8.0f);
            g.reduceClipRegion (clip);
            g.drawImage (now.artwork, art, juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination);
        }
        else
        {
            g.setColour (Curve::Colours::dimText.withAlpha (0.4f));
            g.setFont (juce::FontOptions (42.0f));
            g.drawText (juce::String::fromUTF8 ("\xe2\x99\xaa"), art, juce::Justification::centred);
        }

        // What's playing
        auto info = infoArea;
        const auto problem = music.getProblem();

        // Nothing playing: no title, only how to start, below
        if (now.app != MusicNode::App::none)
        {
            g.setColour (Curve::Colours::text);
            g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
            g.drawFittedText (now.title, info.removeFromTop (24), juce::Justification::centredLeft, 1);
        }

        g.setColour (Curve::Colours::dimText);
        g.setFont (juce::FontOptions (13.0f));

        if (problem.isNotEmpty())
        {
            g.setColour (Curve::Colours::warning);
            // The lines from the height before it's taken
            const auto lines = juce::jlimit (1, 3, info.getHeight() / 16);
            g.drawFittedText (problem, info.removeFromTop (juce::jmin (54, info.getHeight())), juce::Justification::topLeft, lines);
        }
        else if (now.app == MusicNode::App::none && info.getHeight() >= 16)
        {
            const auto lines = info.getHeight() >= 32 ? 2 : 1;
            g.drawFittedText ("Start playback in Music" + juce::String (MusicNode::isSpotifyInstalled() ? " or Spotify" : ""), info.removeFromTop (juce::jmin (40, info.getHeight())), juce::Justification::topLeft, lines);
        }
        else
        {
            // As many of these as there's room for, e.g. only the title in a small window
            if (info.getHeight() >= 20)
                g.drawFittedText (now.artist, info.removeFromTop (20), juce::Justification::centredLeft, 1);

            if (info.getHeight() >= 20)
                g.drawFittedText (now.album, info.removeFromTop (20), juce::Justification::centredLeft, 1);

            if (info.getHeight() >= 18)
            {
                g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
                g.setColour (now.app == MusicNode::App::spotify ? Curve::Colours::success : Curve::Colours::danger.brighter (0.3f));
                g.drawText (now.app == MusicNode::App::spotify ? "SPOTIFY" : "MUSIC", info.removeFromTop (18), juce::Justification::centredLeft);
            }
        }

        // A speaker before the volume
        if (volumeSlider.isVisible() && ! speakerArea.isEmpty())
        {
            const auto b = speakerArea.toFloat();
            juce::Path speaker;
            speaker.startNewSubPath (b.getX(), b.getY() + b.getHeight() * 0.35f);
            speaker.lineTo (b.getX() + b.getWidth() * 0.3f, b.getY() + b.getHeight() * 0.35f);
            speaker.lineTo (b.getX() + b.getWidth() * 0.65f, b.getY());
            speaker.lineTo (b.getX() + b.getWidth() * 0.65f, b.getBottom());
            speaker.lineTo (b.getX() + b.getWidth() * 0.3f, b.getY() + b.getHeight() * 0.65f);
            speaker.lineTo (b.getX(), b.getY() + b.getHeight() * 0.65f);
            speaker.closeSubPath();
            g.setColour (Curve::Colours::dimText.withAlpha (volumeSlider.isEnabled() ? 1.0f : 0.4f));
            g.fillPath (speaker);
        }

        // Where it is in the track, which a click moves
        if (now.duration > 0.0 && ! positionArea.isEmpty())
        {
            const auto bar = positionArea.toFloat().withSizeKeepingCentre ((float) positionArea.getWidth(), 4.0f);
            g.setColour (juce::Colours::white.withAlpha (0.15f));
            g.fillRoundedRectangle (bar, 2.0f);
            g.setColour (Curve::Colours::accent);
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * (float) juce::jlimit (0.0, 1.0, now.position / now.duration)), 2.0f);

            g.setColour (Curve::Colours::dimText);
            g.setFont (juce::FontOptions (11.0f));
            g.drawText (formatTime (now.position), timesArea, juce::Justification::centredLeft);
            g.drawText (formatTime (now.duration), timesArea, juce::Justification::centredRight);
        }
    }

    // The full layout, with room for a few songs in the library
    juce::Point<int> getZoomSize() const override   { return { 440, 560 }; }

    void resized() override
    {
        // Narrower or shorter than the full layout, what's playing and the transport go on one
        // compact row, with where it is in the track below them, and the library below that while
        // there's room for a few songs. A very short window drops the library first, then the
        // position
        const auto wasLayout = std::tuple (isCompact, showsLibrary, catalogueFits);
        isCompact = getWidth() < 360 || getHeight() < 420;

        // Wide and short, e.g. a strip along the bottom of a stage layout: what's playing at the
        // left, and the library beside it, rather than below, where it wouldn't fit
        const bool sideBySide = isCompact && getWidth() >= sideBySideMinWidth && getWidth() >= 2 * getHeight()
                                  && getHeight() < roomyLibraryHeight && getHeight() >= sideBySideMinHeight;
        showsLibrary = sideBySide || getHeight() >= libraryMinHeight;

        if (sideBySide)
        {
            auto r = getLocalBounds().reduced (10, 10);
            auto header = r.removeFromLeft (juce::jmin (340, r.getWidth() * 2 / 5));
            r.removeFromLeft (14);

            // The picture smaller, if need be, so the buttons beside it fit
            const auto buttonSize = header.getHeight() < 90 ? 28 : 32;
            const auto buttonsWidth = 3 * buttonSize + 4 + 16;
            const auto side = juce::jmax (0, juce::jmin (header.getHeight(), 96, header.getWidth() - 12 - buttonsWidth));
            artArea = header.removeFromLeft (side).withSizeKeepingCentre (side, side);
            header.removeFromLeft (12);

            layOutPositionBelow (header);
            auto transport = header.removeFromBottom (buttonSize + 4);
            infoArea = header;

            allowButton.setBounds (transport.withSizeKeepingCentre (juce::jmin (transport.getWidth(), 220), 26));
            previousButton.setBounds (transport.removeFromLeft (buttonSize).withSizeKeepingCentre (buttonSize, buttonSize));
            transport.removeFromLeft (8);
            playButton.setBounds (transport.removeFromLeft (buttonSize + 4).withSizeKeepingCentre (buttonSize + 4, buttonSize + 4));
            transport.removeFromLeft (8);
            nextButton.setBounds (transport.removeFromLeft (buttonSize).withSizeKeepingCentre (buttonSize, buttonSize));
            layOutVolume (transport);

            layOutLibraryOnOneRow (r);
            list.setRowHeight (smallRowHeight);
        }
        else if (isCompact)
        {
            // Smaller still, a smaller header, and the tabs and search on one row, so the search
            // and a few results still fit
            const bool small = showsLibrary && getHeight() < roomyLibraryHeight;
            const auto headerHeight = small ? smallHeaderHeight : 96;
            const auto buttonSize = small ? 28 : 32;

            auto r = getLocalBounds().reduced (10, 10);
            auto header = showsLibrary ? r.removeFromTop (headerHeight + positionHeight) : r;
            layOutPositionBelow (header);
            const auto side = juce::jmin (header.getHeight(), 96);
            artArea = header.removeFromLeft (side).withSizeKeepingCentre (side, side);
            header.removeFromLeft (12);

            auto transport = header.removeFromBottom (buttonSize + 4);
            infoArea = header;

            allowButton.setBounds (transport.withSizeKeepingCentre (juce::jmin (transport.getWidth(), 220), 26));
            previousButton.setBounds (transport.removeFromLeft (buttonSize).withSizeKeepingCentre (buttonSize, buttonSize));
            transport.removeFromLeft (8);
            playButton.setBounds (transport.removeFromLeft (buttonSize + 4).withSizeKeepingCentre (buttonSize + 4, buttonSize + 4));
            transport.removeFromLeft (8);
            nextButton.setBounds (transport.removeFromLeft (buttonSize).withSizeKeepingCentre (buttonSize, buttonSize));
            layOutVolume (transport);

            if (showsLibrary)
            {
                r.removeFromTop (small ? 8 : 10);

                if (small)
                    layOutLibraryOnOneRow (r);
                else
                    layOutLibrary (r, 72, 26, 6);
            }

            list.setRowHeight (small ? smallRowHeight : 40);
        }
        else
        {
            auto r = getLocalBounds().reduced (16, 14);

            auto top = r.removeFromTop (128);
            artArea = top.removeFromLeft (128);
            top.removeFromLeft (16);
            infoArea = top.removeFromTop (84);

            // In the transport's place, as there's nothing to control until Curve's allowed to
            auto transport = top.removeFromBottom (40);
            allowButton.setBounds (transport.withWidth (juce::jmin (transport.getWidth(), 220)).withSizeKeepingCentre (juce::jmin (transport.getWidth(), 220), 26));

            previousButton.setBounds (transport.removeFromLeft (36).withSizeKeepingCentre (36, 36));
            transport.removeFromLeft (8);
            playButton.setBounds (transport.removeFromLeft (40));
            transport.removeFromLeft (8);
            nextButton.setBounds (transport.removeFromLeft (36).withSizeKeepingCentre (36, 36));
            layOutVolume (transport);

            r.removeFromTop (10);
            positionArea = r.removeFromTop (14);
            timesArea = r.removeFromTop (16);

            r.removeFromTop (16);
            layOutLibrary (r, 86, 28, 10);
            list.setRowHeight (40);
        }

        if (std::tuple (isCompact, showsLibrary, catalogueFits) != wasLayout)
            update();

        updateVolume();
    }

    // The volume after the transport, with a speaker before it, if there's room for a usable slider
    void layOutVolume (juce::Rectangle<int> row)
    {
        row.removeFromLeft (14);
        row = row.withWidth (juce::jmin (row.getWidth(), 160));

        if (row.getWidth() < 72)
        {
            speakerArea = {};
            volumeSlider.setBounds ({});
            return;
        }

        speakerArea = row.removeFromLeft (14).withSizeKeepingCentre (14, 14);
        row.removeFromLeft (4);
        volumeSlider.setBounds (row.withSizeKeepingCentre (row.getWidth(), 24));
    }

    // Where it is in the track, across the bottom of the header, if the rest still fits above it
    void layOutPositionBelow (juce::Rectangle<int>& header)
    {
        if (header.getHeight() < smallHeaderHeight + positionHeight)
        {
            positionArea = timesArea = {};
            return;
        }

        auto strip = header.removeFromBottom (positionHeight);
        strip.removeFromTop (6);
        positionArea = strip.removeFromTop (12);
        timesArea = strip;
    }

    // The tabs, with Search Apple Music beside them if it fits, then the search or link field and
    // the list
    void layOutLibrary (juce::Rectangle<int> r, int tabWidth, int rowHeight, int gap)
    {
        auto tabs = r.removeFromTop (rowHeight);
        searchTab.setBounds (tabs.removeFromLeft (tabWidth));
        tabs.removeFromLeft (4);
        playlistsTab.setBounds (tabs.removeFromLeft (tabWidth));
        tabs.removeFromLeft (8);
        catalogueFits = tabs.getWidth() >= catalogueWidth;
        catalogueButton.setBounds (tabs.removeFromRight (catalogueWidth));

        r.removeFromTop (gap);
        const auto field = r.removeFromTop (rowHeight + 2);
        searchBox.setBounds (field);
        linkBox.setBounds (field);
        r.removeFromTop (gap > 6 ? 8 : 6);
        list.setBounds (r);
        emptyLabel.setBounds (r.reduced (juce::jmin (20, r.getHeight() / 6)));
    }

    // The tabs and the search or link field side by side, then the list, for a small window
    void layOutLibraryOnOneRow (juce::Rectangle<int> r)
    {
        auto row = r.removeFromTop (smallFieldHeight);
        searchTab.setBounds (row.removeFromLeft (smallTabWidth));
        row.removeFromLeft (4);
        playlistsTab.setBounds (row.removeFromLeft (smallTabWidth));
        row.removeFromLeft (8);
        searchBox.setBounds (row);
        linkBox.setBounds (row);

        catalogueFits = false; // No room for it beside the tabs; the results say where to look
        catalogueButton.setBounds ({});

        r.removeFromTop (6);
        list.setBounds (r);
        emptyLabel.setBounds (r.reduced (juce::jmin (12, r.getHeight() / 6)));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto now = music.getNowPlaying();

        if (positionArea.expanded (0, 6).contains (e.getPosition()) && now.duration > 0.0)
            music.seek (now.duration * juce::jlimit (0.0, 1.0, (double) (e.x - positionArea.getX()) / positionArea.getWidth()));
    }

private:
    struct GlyphButton final : public juce::Button
    {
        GlyphButton() : Button ({}) { setWantsKeyboardFocus (false); }
        int glyph = 1; // previous, play, pause, next
        bool large = false;

        void paintButton (juce::Graphics& g, bool highlighted, bool down) override
        {
            const auto b = getLocalBounds().toFloat().reduced (1.0f);
            g.setColour (large ? Curve::Colours::accent.withMultipliedBrightness (down ? 0.8f : highlighted ? 1.15f : 1.0f)
                               : juce::Colours::white.withAlpha (down ? 0.22f : highlighted ? 0.14f : 0.08f));
            g.fillEllipse (b);

            const auto r = b.withSizeKeepingCentre (b.getWidth() * 0.36f, b.getWidth() * 0.36f);
            juce::Path p;

            switch (glyph)
            {
                case 1: p.addTriangle (r.getX() + r.getWidth() * 0.15f, r.getY(), r.getX() + r.getWidth() * 0.15f, r.getBottom(), r.getRight(), r.getCentreY()); break;
                case 2: p.addRectangle (r.getX() + r.getWidth() * 0.1f, r.getY(), r.getWidth() * 0.28f, r.getHeight());
                        p.addRectangle (r.getX() + r.getWidth() * 0.62f, r.getY(), r.getWidth() * 0.28f, r.getHeight()); break;
                case 3: p.addTriangle (r.getX(), r.getY(), r.getX(), r.getBottom(), r.getX() + r.getWidth() * 0.75f, r.getCentreY());
                        p.addRectangle (r.getRight() - r.getWidth() * 0.18f, r.getY(), r.getWidth() * 0.18f, r.getHeight()); break;
                default: p.addTriangle (r.getRight(), r.getY(), r.getRight(), r.getBottom(), r.getX() + r.getWidth() * 0.25f, r.getCentreY());
                         p.addRectangle (r.getX(), r.getY(), r.getWidth() * 0.18f, r.getHeight()); break;
            }

            g.setColour (juce::Colours::white);
            g.fillPath (p);
        }
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override
    {
        update();
        repaint();
    }

    // A search once typing pauses. The position moves on while playing, between the apps' answers
    void timerCallback() override
    {
        if (searchPending != 0 && juce::Time::getMillisecondCounter() - searchPending > 500)
            runSearch();

        // Only as the bar moves a pixel or the time shown changes, about once a second, rather
        // than each tick: on at once after a seek or a new track all the same
        if (const auto now = music.getNowPlaying(); now.isPlaying && ! positionArea.isEmpty())
        {
            positionDrawn.add (now.duration > 0.0 ? juce::jlimit (0.0, 1.0, now.position / now.duration) * positionArea.getWidth() : -1.0, 0.5);
            positionDrawn.add ((long long) (formatTime (now.position) + "/" + formatTime (now.duration)).hashCode64());

            if (positionDrawn.changed())
                repaint (positionArea.getUnion (timesArea));
        }
    }

    void update()
    {
        const auto now = music.getNowPlaying();
        const bool spotify = now.app == MusicNode::App::spotify;

        playButton.glyph = now.isPlaying ? 2 : 1;
        playButton.repaint();

        // Spotify can't be searched from here, but plays a link pasted in. Very short, only what's playing
        const bool full = showsLibrary;
        searchBox.setVisible (full && ! spotify && searchTab.getToggleState());
        linkBox.setVisible (full && spotify);
        searchTab.setVisible (full && ! spotify);
        playlistsTab.setVisible (full && ! spotify);
        catalogueButton.setVisible (full && catalogueFits && ! spotify && searchTab.getToggleState());
        list.setVisible (full && ! spotify);
        updateEmptyLabel();
        const bool notAllowed = music.getProblem().containsIgnoreCase ("allow");
        allowButton.setVisible (notAllowed);

        for (auto* b : { &previousButton, &playButton, &nextButton })
            b->setVisible (! notAllowed);

        updateVolume();
    }

    // As the app last said, or as set from elsewhere, e.g. a MIDI pedal; not while it's dragged.
    // Dimmed until an app says what it is, e.g. neither is open
    void updateVolume()
    {
        const auto volume = music.getNowPlaying().volume;
        const bool notAllowed = music.getProblem().containsIgnoreCase ("allow");
        const bool shows = ! notAllowed && ! volumeSlider.getBounds().isEmpty();

        if (volumeSlider.isVisible() != shows)
        {
            volumeSlider.setVisible (shows);
            repaint (speakerArea);
        }

        if (volumeSlider.isEnabled() != (volume >= 0))
        {
            volumeSlider.setEnabled (volume >= 0);
            repaint (speakerArea);
        }

        if (volume >= 0 && ! volumeSlider.isMouseButtonDown() && juce::roundToInt (volumeSlider.getValue()) != volume)
            volumeSlider.setValue (volume, juce::dontSendNotification);
    }

    void runSearch()
    {
        searchPending = 0;
        const auto text = searchBox.getText().trim();

        if (text.isEmpty())
        {
            ++searchNumber; // One still running is out of date
            searchResults.clear();
            showResults (searchResults);
            return;
        }

        // Only the latest search's results, which may come back after an earlier one's
        const auto thisSearch = ++searchNumber;

        music.search (text, [safeThis = SafePointer<MusicEditor> (this), thisSearch] (juce::Array<MusicNode::Item> items)
        {
            if (safeThis != nullptr && safeThis->searchNumber == thisSearch)
            {
                safeThis->searchResults = items;

                if (safeThis->searchTab.getToggleState())
                    safeThis->showResults (items);
            }
        });
    }

    void showResults (const juce::Array<MusicNode::Item>& items)
    {
        shown = items;
        searchBox.setVisible (showsLibrary && searchTab.getToggleState() && music.getNowPlaying().app != MusicNode::App::spotify);
        catalogueButton.setVisible (searchBox.isVisible() && catalogueFits);
        list.updateContent();
        list.repaint();
        updateEmptyLabel();
    }

    // What the list would show, while it's empty
    void updateEmptyLabel()
    {
        const auto spotify = music.getNowPlaying().app == MusicNode::App::spotify;
        juce::String text;

        if (spotify)
            text = "Spotify can't be searched from here. Copy a track, album or playlist link in Spotify (Share > Copy Link) "
                   "and paste it above";
        else if (shown.isEmpty() && playlistsTab.getToggleState())
            text = "No playlists of your own in Music";
        else if (shown.isEmpty() && searchBox.getText().trim().isEmpty())
            text = "Search your Music library, then double-click a track to play it";
        else if (shown.isEmpty())
            text = "No matching tracks in your library. Use Search Apple Music to find others";

        emptyLabel.setText (text, juce::dontSendNotification);
        emptyLabel.setVisible (showsLibrary && text.isNotEmpty());
    }

    int getNumRows() override   { return shown.size(); }

    // The name, with the artist, or the number of songs, beneath it
    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected) override
    {
        if (selected)
            g.fillAll (Curve::Colours::accent.withAlpha (0.22f));

        // The list can ask for a row that's gone, as it repaints after the results change
        if (! juce::isPositiveAndBelow (row, shown.size()))
            return;

        const auto& item = shown.getReference (row);
        auto r = juce::Rectangle<int> (12, 3, width - 24, height - 6);

        // Smaller in a small window's shorter rows
        const auto scale = juce::jmin (1.0f, (float) height / 40.0f);

        g.setColour (Curve::Colours::text);
        g.setFont (juce::FontOptions (13.5f * juce::jmax (0.85f, scale)));
        g.drawText (item.name, r.removeFromTop (r.getHeight() / 2 + 1), juce::Justification::bottomLeft, true);

        g.setColour (Curve::Colours::dimText);
        g.setFont (juce::FontOptions (12.0f * juce::jmax (0.85f, scale)));
        g.drawText (item.detail, r.withTrimmedTop (1), juce::Justification::topLeft, true);
    }

    void playRow (int row)
    {
        if (! juce::isPositiveAndBelow (row, shown.size()))
            return;

        const auto& item = shown.getReference (row);

        if (playlistsTab.getToggleState())
            music.playPlaylist (item.id);
        else
            music.playTrack (item.id);
    }

    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override   { playRow (row); }
    void returnKeyPressed (int row) override                                    { playRow (row); }

    MusicNode& music;
    GlyphButton previousButton, playButton, nextButton;
    juce::Slider volumeSlider;
    juce::Rectangle<int> speakerArea;
    juce::TextEditor searchBox, linkBox;
    juce::TextButton searchTab, playlistsTab, allowButton, catalogueButton;
    juce::Label emptyLabel;
    juce::ListBox list;
    juce::Array<MusicNode::Item> searchResults, playlists, shown;
    juce::uint32 searchPending = 0;
    int searchNumber = 0;
    juce::Rectangle<int> artArea, infoArea, positionArea, timesArea;
    DrawnState positionDrawn;
    // The compact row of what's playing and the transport, with the tabs, a field and three
    // songs below it
    // The library shows from this tall, with the search and two results beside a small header,
    // and from roomyLibraryHeight with the full-size compact header and three
    static constexpr int smallHeaderHeight = 64, smallFieldHeight = 26, smallRowHeight = 34, smallTabWidth = 66;
    static constexpr int positionHeight = 6 + 12 + 14;    // a gap, the bar, the times
    static constexpr int libraryMinHeight = 10 + smallHeaderHeight + positionHeight + 8 + smallFieldHeight + 6 + 2 * smallRowHeight + 10;
    static constexpr int roomyLibraryHeight = 10 + 96 + positionHeight + 10 + 26 + 6 + 28 + 6 + 3 * 40 + 10;

    // Side by side from this wide, and twice as wide as tall: the search and a result beside what's playing
    static constexpr int sideBySideMinWidth = 520;
    static constexpr int sideBySideMinHeight = 10 + smallFieldHeight + 6 + smallRowHeight + 10;
    static constexpr int catalogueWidth = 140;
    bool isCompact = false, showsLibrary = true, catalogueFits = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MusicEditor)
};

//==============================================================================
MusicNode::MusicNode()
    : AudioPluginInstance (BusesProperties())
{
    const auto add = [this] (const char* id, const char* name, InternalParameter*& p)
    {
        auto param = InternalParameter::makeBool (id, name, false, false);
        p = param.get();
        addHostedParameter (std::move (param));
        p->addListener (this);
    };

    add ("playPause", "Play/Pause", playPauseParam);
    add ("next",      "Next Track", nextParam);
    add ("previous",  "Previous Track", previousParam);

    // Not saved: it's the app's, and follows it
    InternalParameter::Options volumeOptions;
    volumeOptions.label = "%";
    volumeOptions.valueToText = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
    volumeOptions.textToValue = [] (const juce::String& t) { return (float) t.getIntValue(); };
    auto volume = std::make_unique<InternalParameter> ("volume", "Volume", juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f),
                                                       100.0f, std::move (volumeOptions));
    volumeParam = volume.get();
    addHostedParameter (std::move (volume));
    volumeParam->addListener (this);
}

MusicNode::~MusicNode()
{
    *alive = false;
    cancelPendingUpdate();
    appNotifications = nullptr; // before the worker its callback refreshes

    // A script stops within a few milliseconds of being told to, but a download can take seconds
    // to give up, which would hold up the message thread, e.g. switching presets. The worker is
    // then left to finish on a thread of its own: what it was doing is no longer wanted, and its
    // results only reach this node while it's alive
    if (worker != nullptr)
    {
        worker->signalThreadShouldExit();
        worker->cancelDownload();
        worker->notify();

        if (! worker->waitForThreadToExit (200))
            std::thread ([finishing = worker.release()] { delete finishing; }).detach();

        worker = nullptr;
    }

    for (auto* p : { playPauseParam, nextParam, previousParam, volumeParam })
        p->removeListener (this);
}

bool MusicNode::isSpotifyInstalled()
{
    // Looked for at most every few seconds, as it's asked as the editor's drawn
    static std::atomic<juce::uint32> lastLooked { 0 };
    static std::atomic<bool> installed { false };

    const auto now = juce::Time::getMillisecondCounter();

    if (const auto last = lastLooked.load(); last == 0 || now - last > 5000)
    {
        bool found = false;

        for (const auto& dir : { juce::File ("/Applications"), juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Applications") })
            found = found || dir.getChildFile ("Spotify.app").isDirectory();

        installed.store (found);
        lastLooked.store (juce::jmax (1u, now));
    }

    return installed.load();
}

MusicNode::NowPlaying MusicNode::getNowPlaying() const
{
    const juce::ScopedLock sl (lock);
    auto n = nowPlaying;

    // Counted on from when the app last said, as it's asked only when something changes
    if (n.isPlaying && n.duration > 0.0)
        n.position = juce::jmin (n.duration, n.position + (juce::Time::getMillisecondCounterHiRes() - positionReadAtMs) / 1000.0);

    return n;
}

juce::String MusicNode::getProblem() const
{
    const juce::ScopedLock sl (lock);
    return problem;
}

// The worker is made the first time it's needed, so a Music node that's never used starts no thread
MusicNode::Worker& MusicNode::getWorker()
{
    if (worker == nullptr)
    {
        // While watching: both apps asked, on the worker's thread, then the answer taken on the message thread
        worker = std::make_unique<Worker> ([this, weak = std::weak_ptr<bool> (alive)]
        {
            const auto musicOutput = Worker::runScript (musicNowPlayingScript);

            if (juce::Thread::currentThreadShouldExit())
                return;

            const auto spotifyOutput = isSpotifyInstalled() ? Worker::runScript (spotifyNowPlayingScript) : juce::String();

            if (juce::Thread::currentThreadShouldExit())
                return;

            juce::MessageManager::callAsync ([this, weak, musicOutput, spotifyOutput]
            {
                if (auto isAlive = weak.lock(); isAlive != nullptr && *isAlive)
                    updateNowPlaying (musicOutput, spotifyOutput);
            });
        });
    }

    return *worker;
}

void MusicNode::run (const juce::String& script, std::function<void (const juce::String&)> onDone)
{
    getWorker().add ([script] { return Worker::runScript (script); },
                 [weak = std::weak_ptr<bool> (alive), onDone] (const juce::String& result)
                 {
                     if (auto isAlive = weak.lock(); isAlive != nullptr && *isAlive && onDone != nullptr)
                         onDone (result);
                 });
}

// To whichever app is playing, or was last, or Music
juce::String MusicNode::controlScript (const juce::String& musicCommand, const juce::String& spotifyCommand) const
{
    const auto app = getNowPlaying().app;

    // As blocks, so a command can be more than one line, e.g. the volume's, which reads it back
    const auto tell = [] (const char* name, const juce::String& command)
    {
        return "tell application \"" + juce::String (name) + "\"\n" + command + "\nend tell";
    };

    if (app == App::spotify)
        return tell ("Spotify", spotifyCommand);

    // Not known, as the window, which watches what's playing, hasn't been open, e.g. a footswitch
    // mapped to it: the app that's playing, or else that's open, rather than always Music
    if (app == App::none && isSpotifyInstalled())
        return R"(
set target to "Music"
if application "Spotify" is running then
    tell application "Spotify" to set spotifyPlaying to (player state is playing)
    if spotifyPlaying or application "Music" is not running then set target to "Spotify"
end if
if target is "Spotify" then
)" + tell ("Spotify", spotifyCommand) + R"(
else
)" + tell ("Music", musicCommand) + R"(
end if
)";

    return tell ("Music", musicCommand);
}

// What's playing asked again once it's done, if the window's open, as not every change is announced
void MusicNode::runControl (const juce::String& script)
{
    run (script, [this] (const juce::String&) { getWorker().refresh(); });
}

void MusicNode::playPause()         { runControl (controlScript ("playpause", "playpause")); }
void MusicNode::next()              { runControl (controlScript ("next track", "next track")); }
void MusicNode::previous()          { runControl (controlScript ("previous track", "previous track")); }

void MusicNode::seek (double seconds)
{
    const auto value = juce::String (seconds, 1).replaceCharacter (',', '.');
    runControl (controlScript ("set player position to " + value, "set player position to " + value));

    const juce::ScopedLock sl (lock);
    nowPlaying.position = seconds;
    positionReadAtMs = juce::Time::getMillisecondCounterHiRes();
}

void MusicNode::setVolume (int volume)
{
    volume = juce::jlimit (0, 100, volume);

    {
        const juce::ScopedLock sl (lock);
        nowPlaying.volume = volume;
    }

    volumeSetAtMs = juce::Time::getMillisecondCounterHiRes();
    volumeParam->setValue (volumeParam->getRange().convertTo0to1 ((float) volume)); // in step, without telling its listeners again
    volumeSend->wanted = volume;
    sendChangeMessage();

    // One script at a time: one already waiting reads the latest value as it runs
    if (! volumeSend->queued)
        sendVolume();
}

// The app's answer is the volume it has once it's set, so a value that didn't take, or a script
// that failed, e.g. an app that was busy, is sent again, rather than the app keeping the one before
void MusicNode::sendVolume()
{
    volumeSend->queued = true;
    const auto command = juce::String ("set sound volume to {volume}\nreturn sound volume");
    const auto script = controlScript (command, command);

    getWorker().add ([script, send = volumeSend]
    {
        const auto volume = send->wanted.load();
        const auto answer = Worker::runScript (script.replace ("{volume}", juce::String (volume)));
        // Within one: Spotify can answer one less than it was set to
        const bool took = answer.isNotEmpty() && answer.containsOnly ("0123456789") && std::abs (answer.getIntValue() - volume) <= 1;
        return juce::String (volume) + (took ? "" : " not set");
    },
    [this, weak = std::weak_ptr<bool> (alive), send = volumeSend] (const juce::String& result)
    {
        if (auto isAlive = weak.lock(); isAlive == nullptr || ! *isAlive)
            return;

        const auto sent = result.getIntValue();
        const bool took = ! result.endsWith ("not set");

        // Moved again while it was being sent: the latest, once more
        if (sent != send->wanted.load())
        {
            send->retries = 0;
            sendVolume();
            return;
        }

        // Didn't take: again, a little later, a few times
        if (! took && send->retries < 3)
        {
            ++send->retries;
            volumeSetAtMs = juce::Time::getMillisecondCounterHiRes();
            juce::Timer::callAfterDelay (250, [this, weak]
            {
                if (auto stillAlive = weak.lock(); stillAlive != nullptr && *stillAlive)
                    sendVolume();
            });
            return;
        }

        send->retries = 0;
        send->queued = false;
    });
}

void MusicNode::playTrack (const juce::String& id)
{
    runControl ("tell application \"Music\" to play (first track of library playlist 1 whose persistent ID is " + quoted (id) + ")");
}

void MusicNode::playPlaylist (const juce::String& id)
{
    runControl ("tell application \"Music\" to play (first user playlist whose persistent ID is " + quoted (id) + ")");
}

void MusicNode::playSpotifyLink (const juce::String& link)
{
    // https://open.spotify.com/track/ID?si=... as spotify:track:ID, or a spotify: link as it is
    auto uri = link.trim();

    if (uri.containsIgnoreCase ("open.spotify.com/"))
    {
        auto path = uri.fromFirstOccurrenceOf ("open.spotify.com/", false, true).upToFirstOccurrenceOf ("?", false, false);
        auto parts = juce::StringArray::fromTokens (path, "/", {});
        parts.removeEmptyStrings();

        // Links may start with a region, e.g. /intl-en/track/...
        if (parts.size() >= 3 && parts[0].startsWith ("intl-"))
            parts.remove (0);

        if (parts.size() >= 2)
            uri = "spotify:" + parts[0] + ":" + parts[1];
    }

    if (uri.startsWith ("spotify:"))
        runControl ("tell application \"Spotify\" to play track " + quoted (uri));
}

static juce::Array<MusicNode::Item> parseItems (const juce::String& output, bool detailIsSecond)
{
    juce::Array<MusicNode::Item> items;

    if (output.startsWith ("error:"))
        return items;

    for (const auto& line : juce::StringArray::fromLines (output))
    {
        const auto fields = juce::StringArray::fromTokens (line, "\t", {});

        if (fields.size() >= 2)
            items.add ({ fields[1], detailIsSecond && fields.size() > 2 ? fields[2] : juce::String(), fields[0] });
    }

    return items;
}

void MusicNode::search (const juce::String& text, std::function<void (juce::Array<Item>)> onResults)
{
    const auto script = R"(
tell application "Music"
    set r to (search library playlist 1 for )" + quoted (text) + R"( only songs)
    set out to ""
    set n to 0
    repeat with t in r
        set n to n + 1
        if n > 50 then exit repeat
        set out to out & (persistent ID of t) & tab & (name of t) & tab & (artist of t) & linefeed
    end repeat
    return out
end tell
)";

    run (script, [onResults] (const juce::String& output) { onResults (parseItems (output, true)); });
}

void MusicNode::getPlaylists (std::function<void (juce::Array<Item>)> onResults)
{
    const auto script = R"(
tell application "Music"
    set out to ""
    repeat with p in user playlists
        if special kind of p is none then set out to out & (persistent ID of p) & tab & (name of p) & tab & (count of tracks of p) & (my songWord (count of tracks of p)) & linefeed
    end repeat
    return out
end tell

on songWord (n)
    if n is 1 then return " song"
    return " songs"
end songWord
)";

    run (script, [onResults] (const juce::String& output) { onResults (parseItems (output, true)); });
}

void MusicNode::setWatching (bool shouldWatch)
{
    auto& w = getWorker();
    w.watching = shouldWatch;

    if (! shouldWatch)
    {
        appNotifications = nullptr;
        return;
    }

    // Asked now, then whenever an app says what's playing has changed
    if (appNotifications == nullptr)
        appNotifications = MusicAppNotifications::observe ([&w] { w.refresh(); });

    w.refresh();
}

void MusicNode::updateNowPlaying (const juce::String& musicOutput, const juce::String& spotifyOutput)
{
    const auto parse = [] (const juce::String& output, App app)
    {
        NowPlaying n;
        const auto lines = juce::StringArray::fromLines (output);

        // Only what the script reports: not an error, e.g. the app not answering. Stopped, only
        // its volume
        if (lines.size() < 2 || lines[0].startsWith ("error") || ! lines[1].containsOnly ("0123456789"))
            return n;

        n.volume = juce::jlimit (0, 100, lines[1].getIntValue());

        if (lines.size() < 8 || lines[0] == "stopped")
            return n;

        n.app = app;
        n.isPlaying = lines[0] == "playing";
        n.title = lines[2];
        n.artist = lines[3];
        n.album = lines[4];
        n.duration = lines[5].getIntValue() / 10.0;
        n.position = lines[6].getIntValue() / 10.0;
        n.trackID = lines[7];
        n.artworkURL = lines.size() > 8 ? lines[8] : juce::String();
        return n;
    };

    // Not allowed to control them: macOS says so as error -1743
    // Only in an error, not, say, in a track's name
    const auto denied = [] (const juce::String& output)
    {
        return output.startsWith ("error:") && (output.contains ("-1743") || output.containsIgnoreCase ("not authori"));
    };

    const auto fromMusic = parse (musicOutput, App::music);
    const auto fromSpotify = parse (spotifyOutput, App::spotify);

    // The one playing, or else the one paused, Music first
    auto chosen = fromMusic.isPlaying ? fromMusic : fromSpotify.isPlaying ? fromSpotify
                : fromMusic.app != App::none ? fromMusic : fromSpotify;

    // Neither has a track: the volume of the one a control goes to, as controlScript() picks it
    if (chosen.app == App::none)
        chosen.volume = fromSpotify.volume >= 0 && fromMusic.volume < 0 ? fromSpotify.volume : fromMusic.volume;

    // Not while one's being sent, or just after: an answer asked before then has the old volume,
    // and would move the slider back
    const bool keepVolume = volumeSend->queued || juce::Time::getMillisecondCounterHiRes() - volumeSetAtMs < 1500.0;

    // Not while the other app can be controlled and has something to control
    juce::String newProblem;

    if ((denied (musicOutput) || denied (spotifyOutput)) && chosen.app == App::none)
        newProblem = "Curve doesn't have permission to control " + juce::String (denied (musicOutput) ? "Music" : "Spotify")
                   + ". Turn it on in System Settings > Privacy & Security > Automation.";

    bool newTrack = false;

    {
        const juce::ScopedLock sl (lock);
        newTrack = chosen.trackID != nowPlaying.trackID || chosen.app != nowPlaying.app;

        if (! newTrack)
            chosen.artwork = nowPlaying.artwork;

        // Nor when the app didn't answer this time, e.g. it was busy, which would dim the slider
        // until the next answer
        if (keepVolume || (chosen.volume < 0 && (musicOutput.startsWith ("error") || spotifyOutput.startsWith ("error"))))
            chosen.volume = nowPlaying.volume;

        nowPlaying = chosen;
        positionReadAtMs = juce::Time::getMillisecondCounterHiRes();
        problem = newProblem;
    }

    if (chosen.volume >= 0 && ! keepVolume)
        volumeParam->setValue (volumeParam->getRange().convertTo0to1 ((float) chosen.volume));

    // Its artwork, once per track
    if (newTrack && chosen.app != App::none)
    {
        const auto trackID = chosen.trackID;
        const auto setArtwork = [this, trackID] (juce::Image image)
        {
            const juce::ScopedLock sl (lock);

            if (nowPlaying.trackID == trackID)
                nowPlaying.artwork = image;
        };

        if (chosen.app == App::music)
        {
            // A file of its own, so two Music Remotes, or quick track changes, don't share one, and
            // deleted once read
            const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                .getChildFile ("Curve Music Artwork " + juce::Uuid().toString());
            const auto script = R"(
tell application "Music"
    try
        set d to raw data of artwork 1 of current track
    on error
        return "none"
    end try
end tell
set f to open for access (POSIX file )" + quoted (file.getFullPathName()) + R"() with write permission
set eof f to 0
write d to f
close access f
return "ok"
)";

            // Read and deleted on the worker's thread, so the file isn't left behind if this node
            // goes before the script finishes
            auto weak = std::weak_ptr<bool> (alive);

            getWorker().add ([script, file]
            {
                juce::MemoryBlock data;

                if (Worker::runScript (script) == "ok")
                    file.loadFileAsData (data);

                file.deleteFile();
                return data.toBase64Encoding();
            },
            [weak, setArtwork, this] (const juce::String& encoded)
            {
                if (auto isAlive = weak.lock(); isAlive == nullptr || ! *isAlive)
                    return;

                juce::MemoryBlock data;
                data.fromBase64Encoding (encoded);
                setArtwork (data.isEmpty() ? juce::Image() : juce::ImageFileFormat::loadFrom (data.getData(), data.getSize()));
                sendChangeMessage();
            });
        }
        else if (chosen.artworkURL.startsWith ("https://"))
        {
            const auto url = chosen.artworkURL;
            auto weak = std::weak_ptr<bool> (alive);

            getWorker().add ([url] { return Worker::download (url).toBase64Encoding(); },
            [weak, setArtwork, this] (const juce::String& encoded)
            {
                if (auto isAlive = weak.lock(); isAlive == nullptr || ! *isAlive)
                    return;

                juce::MemoryBlock data;
                data.fromBase64Encoding (encoded);
                setArtwork (juce::ImageFileFormat::loadFrom (data.getData(), data.getSize()));
                sendChangeMessage();
            });
        }
    }

    sendChangeMessage();
}

void MusicNode::parameterValueChanged (int index, float newValue)
{
    // Any thread, e.g. MIDI's: set on the message thread
    if (index == volumeParam->getParameterIndex())
    {
        volumeMoved = juce::roundToInt (volumeParam->getRange().convertFrom0to1 (newValue));
        triggerAsyncUpdate();
        return;
    }

    if (newValue < 0.5f)
        return;

    if (index == playPauseParam->getParameterIndex())       ++pressedPlayPause;
    else if (index == nextParam->getParameterIndex())       ++pressedNext;
    else if (index == previousParam->getParameterIndex())   ++pressedPrevious;
    else return;

    triggerAsyncUpdate();
}

void MusicNode::handleAsyncUpdate()
{
    for (auto* p : { playPauseParam, nextParam, previousParam })
        p->setValue (0.0f);

    for (auto n = pressedPlayPause.exchange (0); n > 0; --n)   playPause();
    for (auto n = pressedNext.exchange (0); n > 0; --n)        next();
    for (auto n = pressedPrevious.exchange (0); n > 0; --n)    previous();

    if (const auto volume = volumeMoved.exchange (-1); volume >= 0)
        setVolume (volume);
}

juce::AudioProcessorEditor* MusicNode::createEditor()
{
    return new MusicEditor (*this);
}

void MusicNode::fillInPluginDescription (juce::PluginDescription& description) const
{
    description.name = getName();
    description.descriptiveName = "Controls Music or Spotify apps: playback, volume and search";
    description.pluginFormatName = "Internal";
    description.category = "Plugins";
    description.fileOrIdentifier = getName();
    description.uniqueId = 0x4D555349; // "MUSI"
    description.isInstrument = false;
    description.numInputChannels = 0;
    description.numOutputChannels = 0;
}
