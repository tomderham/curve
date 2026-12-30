# Tools and Playback

The Transport, Score Viewer and Music Remote are tools: they have no audio, only a window. In the editor they're shown as chips in a strip at the top, rather than as nodes to connect.

- Double-click a chip, or click its window button, to open its window. Click the button again to close it.
- Right-click a chip for the same options as a node.
- A preset has at most one of each. Choosing one it already has, which is ticked in the menu, brings its window to the front.
- The [menu bar panel](menu-bar-panel.md) can have a button for each, in its Tools section. Turn it on in Preferences > Menu Bar.

## Transport

The preset's tempo, time signature, Tap and Play/Stop, and Mono, Dim, Mute, the volume and the output level, in a window of their own. It's the editor's top bar, and the [menu bar panel](menu-bar-panel.md)'s Tempo and Output sections, for a stage layout where you don't want the editor open. It has no audio. Across the top is the name of the loaded preset. Beside it are the beats of the bar, with the one you hear lit while the transport plays, so you can keep time without a click. In a narrow window, it puts the output controls on a second row. Drag a corner of the window to make everything larger or smaller, or one side to make it only longer or taller.

The tempo and time signature are the preset's, and the output controls are Curve's, so they're the same wherever you change them. Its window opens with the preset, and stays where you put it, as other plug-ins' windows do.

## Score Viewer

Shows a PDF or an image of a score, chart or lyrics. It has no audio. Click Open..., or drag a file onto its window. PDF, PNG, JPEG, TIFF, GIF and HEIC files work.

Turn pages with its buttons, a trackpad swipe, or, when Curve is the active app, the arrow keys, Page Up and Page Down, or the Space bar, which is what most Bluetooth page-turner pedals send. You can also map Next Page and Previous Page to a controller with [MIDI Learn](midi-control.md). Click Two Pages to show two pages side by side.

The file and page are saved with the preset. Set it to Vary by Scene to give each [scene](presets.md) its own page. When the preset's plug-in windows are [locked](editor.md), it shows only the score. Open... starts in your Documents folder, or the folder chosen in Preferences, in the Files tab.

## Music Remote

Controls the Music app or Spotify, so you can play along to a song without leaving Curve. It has no audio of its own. To hear the app through your plug-ins, use [loopback](loopback.md).

Its window shows what's playing, with its artwork, and plays and pauses it, goes to the next or previous track, and moves through the song.

The slider after the controls sets the volume in Music or Spotify, which is the app's own volume, not your Mac's. Map Volume to a knob or an expression pedal with [MIDI Learn](midi-control.md) to change it as you play. A change made in the app itself shows when Music Remote next asks the app what's playing, which can take up to 15 seconds. A small window leaves out the slider when there's no room for it.

- **Music:** search your library in the Library tab, or play one of your playlists. Search Apple Music opens the search in the Music app, for songs that aren't in your library.
- **Spotify:** Curve can't search Spotify. In Spotify, select Share > Copy Link on a song, album or playlist, then paste the link into Music Remote and press Return.

In a smaller window, what's playing and the controls share one row, with the library still below them. Smaller still, down to about 200 points tall, the tabs and the search share a row, beside a smaller picture, with a short list of results. A wide, short window, such as a strip along the bottom of a stage layout, puts the library beside what's playing instead. Only a very short, narrow window shows what's playing alone.

The first time, macOS asks whether Curve may control Music or Spotify. Allow it, or Music Remote can't work.

## Audio Recorder

Records whatever you connect to it. Multi-channel. Click the record button to start and stop. The window shows the time and a scrolling waveform while it records.

- **Name:** what recordings are called. With a name, such as Verse, they're numbered Verse 1, Verse 2 and so on. Without one, they're named Curve Recording and the date and time.
- **Format:** WAV 16-bit, WAV 24-bit, WAV 32-bit Float, FLAC 16-bit, FLAC 24-bit or AIFF 24-bit. FLAC is lossless and about half the size of WAV. The 16 and 24-bit formats are dithered, so the quietest sounds fade into a faint, steady hiss instead of turning grainy, and silence stays completely silent.
- **Normalize:** saves each recording with its loudest peak at −1 dBFS, turning it up or down. Curve records to a hidden file first, then saves the recording in the chosen format once it stops, while the window says Normalizing. A silent recording isn't turned up. If a recording can't be normalized, for example because the disk is full, it's kept as it was recorded, as a WAV 32-bit Float file with (not normalized) in its name, and the window says Not normalized. The same happens to a recording Curve was recording or normalizing when it quit unexpectedly, the next time it opens.
- **Pre-roll:** Off, or the 10, 30 or 60 seconds before Record. Curve then keeps the last minute of what it hears, so if you play something you like before pressing Record, the recording still includes it.
- **Start on sound, stop after:** records by itself, starting when sound begins, including any pre-roll, and stopping after the chosen length of silence, from 2 to 60 seconds.

The last recording is shown at the bottom. Double-click it to open it, drag it into another app, or right-click it to open it, show it in Finder, rename it or move it to the Trash. Click Show in Finder to see it in the recordings folder.

Recordings are saved to your Desktop, or to the folder chosen in Preferences, in the Files tab. If a recording can't be written, for example because the disk is full, it stops and says Recording failed, with the reason when you point at it. If one can't start, for example because its folder has gone, it says so, and Start on sound waits until you turn it off and on again.

## Player

Plays audio files from a playlist, such as backing tracks. It has outputs only, like an instrument, so connect it to the Audio Output node alongside your other audio. Stereo, or mono with both sides of the track mixed.

- Click Add..., or drag files onto its window, to add WAV, AIFF, FLAC, MP3, M4A, AAC, CAF or Ogg files. Drag tracks to reorder them.
- Use the play/pause, stop, previous and next buttons, and click the waveform to move through the track.
- The menu over the playlist sets what happens when a track ends: Stop at End, Play Next Track, or Repeat Track.

The playlist and the current track are saved with the preset. Set the Player to Vary by Scene to give each [scene](presets.md) its own. Add... opens your Music folder, or the folder chosen in Preferences, in the Files tab.

## Metronome

Clicks on each beat while the transport plays, at the preset's tempo and in its time signature, with the first beat of each bar higher. Like the Player, it has outputs only, so connect it to the Audio Output node to hear it. Connect it to only some outputs, such as those for your in-ear monitors or headphones, to keep the click out of the main mix.

Its window shows the beats of the bar, with the one it's on lit, and has the [tempo and transport](editor.md), so you can start and stop it there.

- **Volume:** how loud the click is.
- **Clicks:** on every beat while the transport plays (Continuous), or only for the first bar after it starts (Count-in (First Bar Only)). After a count-in, the window says Count-in complete.
- **Accent First Beat:** the first beat of each bar clicks higher. Off, every beat clicks the same.

The transport starts from the beginning of bar 1, so the first click is the first beat of a bar. In a small window, the Metronome shows only the beats and the transport. The beats stay lit in time while it's muted or bypassed, so you can silence the click and still see them.
