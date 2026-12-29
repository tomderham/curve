# Utilities

## Gain

Volume trim from -96 dB to +24 dB, with a mute toggle. Multi-channel. 0 dB is at the middle of the knob. For more gain, add a second Gain node.

## Meter

Shows one of five views of whatever you connect to it. Mono or stereo, with no latency.

- **Levels** shows RMS, averaged over about 300 ms (a sine reads 3 dB below its peak), true peak in dBTP, crest factor, and stereo correlation, where +1 is mono and -1 is out of phase. Crest factor is how far the peak is above the RMS over the last 3 seconds, so compression lowers it.
- **VU** shows needle meters with a 300 ms rise, and you can choose the level that reads 0 VU: -20, -18, -14 or -10 dBFS.
- **Loudness** shows momentary, short-term and integrated LUFS (ITU-R BS.1770 / EBU R128), with the last minute of history. It also shows, since it was last reset, the loudness range in LU (EBU Tech 3342; give it about a minute), how far the peak is above the integrated loudness, and the highest true peak.
- **Spectrum** shows both channels' combined power. The menu beside Clip can show the left and right channels separately instead, or a spectrogram: the last 20 seconds, with level as color.
- **Stereo** shows a vectorscope, correlation at each frequency, and the balance between left and right. On the vectorscope, mono is a vertical line, and a wide sound spreads to the sides. Frequencies below the middle line are out of phase, so they get quieter in mono.

To compare two sounds, such as one source with and without your plug-ins, click **Compare**. This adds a second input, **B** (pins 3-4), and every view shows both. Curve makes up for any difference in latency.

- The bottom row says how much louder B is than A, measured only while both have sound.
- **Match Levels** draws B's curves in Loudness and Spectrum as if B were as loud as A. The numbers stay as measured.
- Spectrum also shows the difference between the two, averaged over the time you choose beside Match Levels. To compare two different recordings, choose 5 minutes. Reset starts the averages again.
- Click **Compare** again to remove B and its connections.

Clip lights for 5 seconds when a sample goes over 0 dBFS, then stays outlined in red until clicked. The Meter measures only when its window is open, or when the [menu bar panel](menu-bar-panel.md) shows it. Integrated loudness restarts each time the window opens.

It has no outputs by default, so connect it as a branch from any pin. To put it inline, add outputs with Configure Audio I/O, and audio then passes through unchanged. When comparing, only A passes through.

## A/B Switch

Switches between plug-ins or chains, to compare them or to change sound within one preset. A switch crossfades over 5 ms, so it doesn't click, and Curve makes up for any difference in latency, so the inputs stay in time. Mono or stereo.

To show only one large button, which goes to the next choice, right-click the window's background and choose **Live Controls**. It stays that way at any size.

There are two in the menu.

**A/B Switch (Inputs)** plays one of its inputs. Connect the same source to each, through its own plug-ins.

- Click an input's button, or press its letter (or 1 to 4) with its window in front. Space goes back to the one before, to flip between two.
- The inputs are **A** (pins 1-2) and **B** (pins 3-4). Click **3** or **4** in its window to add **C** (5-6) and **D** (7-8). Removing an input removes only its own connections.
- Louder tends to sound better, so click **Match Levels** and play for a few seconds to compare fairly. It turns the louder inputs down to the quietest, by up to 24 dB, and keeps them there. Click it again to undo. If you then change a level inside a chain, match again.
- Bypassed, A plays.

**A/B Switch (Outputs)** sends its one input to one of its outputs, **A** to **D**, and the others get silence.

- To keep a delay or reverb ringing as you switch chains, connect each output through its own chain, then connect both chains to the same input after them.
- Or switch between destinations, such as your speakers and your headphones, with Headphone Crossfeed only on the headphone path.
- Bypassed, every output gets the input.

For both:

- To switch from a MIDI controller, map **Select** with [MIDI Learn](midi-control.md).
- Double-click or right-click a button to give it a name, such as Clean or Lead, which shows on its pins too. Clear the name to get the letter back. The keys stay the same.
- Made small, its window is a single button that shows the current choice. Click it to go on to the next.
- To turn one round later, right-click its node and select Configure Audio I/O. Remove buses with **-** until its switching side has one, then add them to the other side with **+**. This disconnects all its pins, so connect them again.

## Matrix Convolver

Plays a set of impulse responses (IRs), each from one input to one output, for example to correct a room with several speakers and subwoofers. 1 to 16 inputs and outputs, set separately, with no latency. For a cabinet or a reverb, use the [IR Loader](amps-and-cabinets.md).

A text file lists the IRs, in the `.conf` format of jconvolver, which other software can write. Click **Open...**, or drop the file on the window. Dropped on the editor, it makes a new Matrix Convolver. This one sends two speakers to a shared subwoofer too:

```
/convolver/new 2 3 256 65536
/impulse/read 1 1 1 0 0 0 1 left.wav
/impulse/read 1 3 0.5 0 0 0 1 left-to-sub.wav
/impulse/read 2 2 1 0 0 0 1 right.wav
/impulse/read 2 3 0.5 0 0 0 1 right-to-sub.wav
```

- **/convolver/new** gives the numbers of inputs and outputs. Curve ignores the two numbers after them.
- **/impulse/read** adds an IR: its input, output, gain, delay, offset, length, channel in the file, and file. Everything counts from 1. The gain is a multiplier, not in dB. The delay, offset (how much of the file's start to skip) and length are in samples of the file, and a length of 0 is all of it. IRs to the same output add up.
- **/impulse/dirac** passes an input to an output without an IR: input, output, gain and delay. **/impulse/copy** uses an IR again: input, output, and the input and output to copy.
- **/cd** gives the folder the IRs are in, from the `.conf` file's own folder, which is where they're looked for otherwise. Lines that start with # are comments.

Each IR plays at the level in its file, with nothing left off. One at another sample rate is converted, and the window says so.

- The first file you open gives the node the channels it needs. If a later one needs more, the window has an **Add Channels** button. You can also set them with Configure Audio I/O.
- With no file open, or with a mistake in the file, an IR missing or too few channels, it's silent rather than passing uncorrected sound to your speakers. The window says what's wrong, and on which line.
- The power button turns correction off: each input then goes unchanged to the output with the same number. Take care if a speaker or subwoofer relies on the IRs as its crossover.
- The preset saves where the file is, not the IRs. Click **Reload** after changing them. Set it to Vary by Scene to give each [scene](presets.md) its own file; changing scene crossfades from one whole set to the other.

## IR Capture

Makes an impulse response (IR) of other plug-ins, for the [IR Loader](amps-and-cabinets.md) to play in their place, for example to use a cabinet plug-in's sound with less CPU, or without the plug-in.

1. Connect IR Capture's outputs to the first plug-in, and the last plug-in's outputs back to IR Capture's inputs. The plug-ins can stay connected as they are, and go on playing.
2. Choose the channels, and click **Capture**. It plays a test sound through copies of the plug-ins, with their current settings, so you don't hear it.
3. Click **Save...**, then **Open in IR Loader** to add an IR Loader with the IR in it.

- **Mono** captures the left output. **Mono to Stereo** captures both outputs, with the same sound at both inputs, for example for a guitar into a stereo reverb. **Stereo** also captures what crosses from one side to the other, as in a reverb or crossfeed.
- An IR holds only what stays the same at any level and any moment: EQ, cabinets, reverb and echoes. It can't hold distortion, compression, or movement such as a chorus. IR Capture measures at the level where the plug-ins distort least, and the window says so if an IR can't reproduce them accurately.
- The latency that the plug-ins report is left out. A linear-phase EQ has sound ahead of its peak, which is kept, and the window says how much latency that adds.
- The file is a 32-bit float WAV at the session's sample rate, up to 30 seconds long, as loud as the plug-ins are. Open in IR Loader turns [Auto Level](amps-and-cabinets.md) off to keep it that way.
- Muted plug-ins are left out, and nothing connected from outside the loop is heard. It can't capture a Looper, Loop Player, Player, Metronome or Audio Recorder, or hardware.

## NAM Capture

Makes a NAM model of other plug-ins, for the [NAM Loader](amps-and-cabinets.md#nam-loader) to play in their place, mainly to use less CPU: a model takes about a tenth of what the Guitar Amp does. The model is made on your Mac, which has to have Apple silicon.

1. Connect NAM Capture's output to the first plug-in, and the last plug-in's output back to NAM Capture's input. The plug-ins can stay connected as they are, and go on playing.
2. Click **Capture...** and choose where to save the model. It plays a test sound through copies of the plug-ins, so you don't hear it, then trains the model on the result. That takes several minutes, for example about 8 on an M4 Pro. You can close the window or load another preset meanwhile: any NAM Capture shows how far it is.
3. The window says how close the model is to the plug-ins. Click **Open in NAM Loader** to add a NAM Loader with the model in it, as loud as they are.

- A model suits amps, pedals and other distortion. Leave out the cabinet, and use an [IR Loader](amps-and-cabinets.md#ir-loader) for it: an IR reproduces it exactly.
- It can't hold reverb, delay, or movement such as a tremolo or chorus. If it finds any, it asks before training.
- It's mono, so one wire each way is enough. The test sound goes to both sides of a stereo input, and if both outputs of a plug-in are connected back, only the left is captured.
- It holds the plug-ins with their controls as they are now. For other settings, capture again.
- Curve's own plug-ins are captured with their Oversampling at High, whatever it's set to.
- Training uses the graphics processor. If the audio is already dropping out, it can get worse meanwhile.
- Muted plug-ins are left out. It can't capture a Looper, Loop Player, Player, Metronome or Audio Recorder, or hardware.

### Use less CPU for an amp

1. Turn off the amp's reverb and tremolo. If you use them, add a [Reverb](delay-and-reverb.md) or [Tremolo](modulation-and-filters.md) after it instead.
2. Save the preset under a new name, so the one with the amp stays as it is.
3. Capture the amp alone, without its cabinet.
4. Right-click the amp and choose NAM Loader from **Replace With**, which keeps its connections. Open the model in it, and set **Output Mode** to **Raw**.

To change the amp's settings later, go back to the first preset and capture it again. For bass and quiet playing, try the amp's Oversampling at Low first: there it's closer to High than a model is.

## Sample Delay

Whole-sample delay of up to 2 seconds, shown in samples, milliseconds or centimeters, for speaker alignment or syncing audio with video. Changing it during playback may cause a brief click. Multi-channel.

## Invert Phase

Inverts the polarity of each channel. Multi-channel.

## Mid/Side Encoder

Converts left and right to Mid on the first pin and Side on the second. Stereo.

## Mid/Side Decoder

Converts Mid and Side back to left and right. Put an encoder and decoder around separate processing of the two pins. The round trip is bit-exact. Stereo.
