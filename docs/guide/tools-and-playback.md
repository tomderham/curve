# Tools and Playback

## Tools

Tools have no audio, only a window: the Transport, Score Viewer and Music Remote. They're listed first under Curve Plug-ins, and in the editor they're shown as chips in a strip at the top, outside the signal flow, rather than as nodes to connect. Double-click a chip, or click its window button, to open its window, and click the button again to close it. Right-click it for the same options as a node. A preset has at most one of each: choosing one it already has, which is ticked in the menu, brings its window to the front. The [menu bar panel](menu-bar-panel.md) can have a button for each, in its Tools section, which is off until you turn it on in Preferences > Menu Bar.

### Transport

The preset's tempo, time signature, Tap and Play/Stop, and Mono, Dim, Mute, the volume and the output level, in a window of their own. It's the editor's top bar, and the [menu bar panel](menu-bar-panel.md)'s Tempo and Output sections, for a stage layout where you don't want the editor open. It has no audio. Across the top is the name of the loaded preset. In a narrow window, it puts the output controls on a second row. Its controls scale with the window, which keeps their shape as you drag it larger.

The tempo and time signature are the preset's, and the output controls are Curve's, so they're the same wherever you change them. Its window opens with the preset, and stays where you put it, as other plug-ins' windows do.

### Score Viewer

Shows a PDF or an image of a score, chart or lyrics. It has no audio. Click Open..., or drag a file onto its window. PDF, PNG, JPEG, TIFF, GIF and HEIC files work.

Turn pages with its buttons, a trackpad swipe, or, while Curve is the active app, the arrow keys, Page Up and Page Down, or the Space bar, which is what most Bluetooth page-turner pedals send. You can also map Next Page and Previous Page to a controller with [MIDI Learn](midi-control.md). Click Two Pages to show two pages side by side.

The file and page are saved with the preset. Set it to Vary by Scene to give each [scene](presets.md) its own page. When the preset's plug-in windows are [locked](editor.md), it shows only the score. Open... starts in your Documents folder, or the folder chosen in Preferences, in the Files tab.

### Music Remote

Controls the Music app or Spotify, so you can play along to a song without leaving Curve. It has no audio of its own. To hear the app through your plug-ins, use [loopback](loopback.md).

Its window shows what's playing, with its artwork, and plays and pauses it, goes to the next or previous track, and moves through the song.

The slider after the controls sets the volume in Music or Spotify, which is the app's own volume, not your Mac's. Map Volume to a knob or an expression pedal with [MIDI Learn](midi-control.md) to change it as you play. A change made in the app itself shows when Music Remote next asks the app what's playing, which can take up to 15 seconds. A small window leaves out the slider when there's no room for it.

- **Music:** search your library in the Library tab, or play one of your playlists. Search Apple Music opens the search in the Music app, for songs that aren't in your library.
- **Spotify:** Curve can't search Spotify. In Spotify, select Share > Copy Link on a song, album or playlist, then paste the link into Music Remote and press Return.

In a smaller window, what's playing and the controls share one row, with the library still below them. Smaller still, down to about 200 points tall, the tabs and the search share a row, beside a smaller picture, with a short list of results. A wide, short window, such as a strip along the bottom of a stage layout, puts the library beside what's playing instead. Only a very short, narrow window shows what's playing alone.

The first time, macOS asks whether Curve may control Music or Spotify. Allow it, or Music Remote can't work.

## Record and Play

### Audio Recorder

Records whatever you connect to it. Multi-channel. Click the record button to start and stop. The window shows the time and a scrolling waveform while it records.

- **Name:** what recordings are called. With a name, such as Verse, they're numbered Verse 1, Verse 2 and so on. Without one, they're named Curve Recording and the date and time.
- **Format:** WAV 16-bit, WAV 24-bit, WAV 32-bit Float, FLAC 16-bit, FLAC 24-bit or AIFF 24-bit. FLAC is lossless and about half the size of WAV. The 16 and 24-bit formats are dithered, so the quietest sounds fade into a faint, steady hiss instead of turning grainy, and silence stays completely silent.
- **Normalize:** saves each recording with its loudest peak at −1 dBFS, turning it up or down. Curve records to a hidden file first, then saves the recording in the chosen format once it stops, while the window says Normalizing. A silent recording isn't turned up. If a recording can't be normalized, for example because the disk is full, it's kept as it was recorded, as a WAV 32-bit Float file with (not normalized) in its name, and the window says Not normalized. The same happens to a recording Curve was recording or normalizing when it quit unexpectedly, the next time it opens.
- **Pre-roll:** Off, or the 10, 30 or 60 seconds before Record. Curve then keeps the last minute of what it hears, so if you play something you like before pressing Record, the recording still includes it.
- **Start on sound, stop after:** records by itself, starting when sound begins, including any pre-roll, and stopping after the chosen length of silence, from 2 to 60 seconds.

The last recording is shown at the bottom. Double-click it to open it, drag it into another app, or right-click it to open it, show it in Finder, rename it or move it to the Trash. Click Show in Finder to see it in the recordings folder.

Recordings are saved to your Desktop, or to the folder chosen in Preferences, in the Files tab. If a recording can't be written, for example because the disk is full, it stops and says Recording failed, with the reason when you point at it. If one can't start, for example because its folder has gone, it says so, and Start on sound waits until you turn it off and on again.

### Looper

Loops what comes in, like a looper pedal. Stereo. Map its footswitches to real ones with [MIDI Learn](midi-control.md) to play it hands-free.

Its window is laid out as a pedal: a screen that shows what the Looper is doing and the loop, with where it's playing; knobs; and a row of footswitches, which act as you press them, not as you let go.

- **The main footswitch** records, closes the loop and plays it, overdubs onto it, and plays it again, in turn. Its name says what it does next, and its light shows what the loop is doing: red while recording, yellow while overdubbing, green while playing, blinking while it waits to record.
- While it records or overdubs, the screen says REC. Overdubbing, it also shades the part of the loop recorded over so far.
- **Play Once** plays the loop once from the start, then stops. Press it again as it plays to start it over, for stutters and repeated phrases. While recording, it closes the loop and plays it once. Overdubbing as it plays sets the loop going round again.
- **Stop** stops the loop. While recording, it closes the loop and plays it, as the main footswitch does. Mapped to a controller, it also plays a stopped loop again.
- **Undo** takes the last overdub out of the loop, and **Redo** puts it back. The screen says which it did, as the loop may look the same.
- **Clear** clears the loop.
- **On** switches the Looper on and off, as Curve's bypass does. Bypassed, it closes a take or overdub, stops and keeps the loop, and passes what comes in through. Its other footswitches do nothing until it's on again.
- **Loop Volume:** how loud the loop plays.
- **Older Layers:** how much of what's already there each overdub keeps, from 100% down. Lower values let older layers fade away.
- **Reverse** and **Half Speed:** play the loop backwards, or at half speed, an octave down, as a tape slowed down. Half Speed doesn't keep the pitch, as on looper pedals. With Half Speed on as you record the first loop, it records at half speed: the loop can be twice as long, plays back as you played it, and turning Half Speed off plays it twice as fast, an octave up.

Below the panel:

- **Start:** whether the first recording starts at once (Immediately), after a one-bar count-in at the preset's tempo and time signature (After a 1-Bar Count-in), or when sound comes in (When Sound Starts).
- **Sync to Tempo:** rounds the first loop to a whole number of bars at the preset's [tempo and time signature](editor.md).
- **Fade Out on Stop:** Stop fades the loop out over 3 seconds. Press Stop again to stop at once.
- **Save as File...:** saves the loop as a 24-bit WAV file. Loops aren't saved with presets.
- **Load File...:** loads an audio file, for example a loop you saved, as the loop, in place of the one there. You can also drop the file on the window. If there's a loop already, it asks first. The loaded loop is stopped, ready to play. Only the first 60 seconds of a longer file are loaded.

In a smaller window, the Looper keeps the screen and the footswitches, then the knobs, and leaves out what's below the panel.

A loop can be up to 60 seconds long, or 120 seconds recorded at half speed.

### Player

Plays audio files from a playlist, such as backing tracks. It has outputs only, like an instrument, so connect it to the Audio Output node alongside your other audio. Stereo, or mono with both sides of the track mixed.

- Click Add..., or drag files onto its window, to add WAV, AIFF, FLAC, MP3, M4A, AAC, CAF or Ogg files. Drag tracks to reorder them.
- Use the play/pause, stop, previous and next buttons, and click the waveform to move through the track.
- The menu over the playlist sets what happens when a track ends: Stop at End, Play Next Track, or Repeat Track.

The playlist and the current track are saved with the preset. Set the Player to Vary by Scene to give each [scene](presets.md) its own. Add... opens your Music folder, or the folder chosen in Preferences, in the Files tab.

### Loop Player

Plays loops from your own folders, such as drum loops and riffs, in time with the preset's [tempo and transport](editor.md). It changes a loop's tempo without changing its pitch: drum loops are sliced, and pitched loops are stretched. Like the Player, it has outputs only, so connect it to the Audio Output node alongside your other audio. Stereo.

To add loops, click **Folders**, then **Add Folder...**. It finds the WAV and AIFF files in the folder, and in the folders inside it, and never changes them. **Rescan All** looks for new, changed or removed files.

A loop's tempo, key and kind come from its file and folder names, then from information saved in the file. Anything still missing is worked out from the sound. Two options in **Folders** add other sources:

- **Use Logic Pro's loop analysis where it has one:** takes tempos, keys and labels from Logic Pro, for folders that are also in its loop library. Curve only reads them.
- **Use the system's music analysis for tempos and keys names don't give:** checks the tempos and keys worked out from the sound. It's slower, and needs macOS 27 or later.

To choose and play loops:

- Search by name, or use the buttons and menus to show only one kind, tempo, key or pack (a folder inside the one you added). Click a column's heading to sort by it. **Loops** leaves out files Curve can't tell are loops, unless their names or the files themselves give a tempo; **One-shots** shows only those, and **Loops and one-shots** shows both.
- The second row of buttons shows only one genre, which comes from the names of a loop's pack and folders. **No Genre** shows the loops whose names don't give one. To set a genre for a whole pack, right-click one of its loops. **New Genre...** in the same menu adds one of your own, which you can rename or delete by right-clicking it in the row. In a narrow window, swipe either row sideways for the rest.
- Click the star beside a loop to add it to your favorites. **★ Favorites** shows only those.
- Click a loop to play it. The up and down arrow keys then choose the ones above and below it, and play them if a loop is playing. The round **Play** button, or the space bar, plays or pauses the loop shown beside it, and plays it on from the same place. If the transport is playing, the loop comes back in time with it. The square button stops the loop and goes back to its start.
- With the transport stopped, a loop starts at once, at the preset's tempo. When the transport starts, the loop starts again from bar 1, and when the transport stops, so does the loop.
- **Launch** sets when the next loop starts: on the next bar (Bar), on the next beat (Beat) or at once (Immediately).
- **Slots** shows eight slots, to keep loops ready in. Click an empty slot to keep the loop you've chosen there, with the pitch, speed and part you've set, or drag one in from the list. Click a filled slot to play or stop it. Each slot has its own volume and settings. Right-click a slot for its menu. The arrows beside the slots play the previous or next one. To play slots from MIDI pads or footswitches, click each one during [MIDI Learn](midi-control.md). **Empty** empties all the slots.

The controls at the top act on the loop shown there, which is the one that's playing, or the last one you chose:

- Drag across the waveform to play only part of the loop, from beat to beat. Drag the part to move it, or its edges to resize it. Double-click for the whole loop. To place it off the beat, hold Option as you drag, or point at the waveform and choose a finer step, or Off, from **Snap**. If Curve doesn't know the loop's tempo, there are no beats to keep to: right-click the waveform and choose **Set Length to Snap**.
- **Pitch** shifts it by up to 12 semitones either way: click **−** or **+**, drag the bar, or click the number to type one. The smaller bar fine-tunes it in cents. Double-click either to go back to 0.
- **Match Key** matches its pitch to the song. Choose the song's key, and pitched loops move to that key, by up to six semitones. A minor loop in a major song moves to the relative minor. For a drum loop, it's **Tune Kick**, which sets the note to tune kicks to. **Original** leaves this loop at its own pitch, whatever the others do.
- **Sync** plays it at the preset's tempo. **½×** plays it in half-time, **2×** in double-time, and **1×** as normal. If Curve doesn't know the loop's tempo, it asks how long the loop is.
- **Free** plays it at any speed, from 50% to 200%, without changing its pitch. Drag the bar, or click the number to type a tempo. Double-click it, or click **1×**, to go back to the loop's own tempo.
- If Curve has read a loop's tempo wrong, right-click the loop in the list and choose its **Length**, or **Halve the Tempo** or **Double the Tempo**. Curve remembers the change, and the file stays as it was.

The slots, their settings and Launch are saved with the preset.

### Metronome

Clicks on each beat while the transport plays, at the preset's tempo and in its time signature, with the first beat of each bar higher. Like the Player, it has outputs only, so connect it to the Audio Output node to hear it. Connect it to only some outputs, such as those for your in-ear monitors or headphones, to keep the click out of the main mix.

Its window shows the beats of the bar, with the one it's on lit, and has the [tempo and transport](editor.md), so you can start and stop it there.

- **Volume:** how loud the click is.
- **Clicks:** on every beat while the transport plays (Continuous), or only for the first bar after it starts (Count-in (First Bar Only)). After a count-in, the window says Count-in complete.
- **Accent First Beat:** the first beat of each bar clicks higher. Off, every beat clicks the same.

The transport starts from the beginning of bar 1, so the first click is the first beat of a bar. In a small window, the Metronome shows only the beats and the transport.
