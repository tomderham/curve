# Utilities

## Gain

Volume trim from -96 dB to +24 dB, with a mute toggle. Multi-channel. 0 dB is at the middle of the knob. For more gain, add a second Gain node.

## Meter

Shows one of four views of whatever you connect to it. Mono or stereo, with no latency.

- **Levels** shows RMS, averaged over about 300 ms (a sine reads 3 dB below its peak), true peak in dBTP, and stereo correlation, where +1 is mono and -1 is out of phase.
- **VU** shows needle meters with a 300 ms rise, and you can choose the level that reads 0 VU: -20, -18, -14 or -10 dBFS.
- **Loudness** shows momentary, short-term and integrated LUFS (ITU-R BS.1770 / EBU R128), with the last minute of history.
- **Spectrum** shows both channels' combined power, and L/R overlays them separately.

Clip lights for 5 seconds when a sample goes over 0 dBFS, then stays outlined in red until clicked. The Meter measures only when its window is open, or when the [menu bar panel](menu-bar-panel.md) shows it. Integrated loudness restarts each time the window opens.

It has no outputs by default, so connect it as a branch from any pin. To put it inline, add outputs with Configure Audio I/O, and audio then passes through unchanged.

## A/B Switch

Switches between plug-ins or chains, to compare them or to change sound within one preset. A switch crossfades over 5 ms, so it doesn't click, and Curve makes up for any difference in latency, so the inputs stay in time. Mono or stereo.

There are two in the menu.

**A/B Switch (Inputs)** plays one of its inputs. Connect the same source to each, through its own plug-ins.

- Click an input's button, or press its letter (or 1 to 4) with its window in front. Space goes back to the one before, to flip between two.
- The inputs are **A** (pins 1-2) and **B** (pins 3-4). Click **3** or **4** in its window to add **C** (5-6) and **D** (7-8). Removing an input removes only its own connections.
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

## Sample Delay

Whole-sample delay of up to 2 seconds, shown in samples, milliseconds or centimeters, for speaker alignment or syncing audio with video. Changing it during playback may cause a brief click. Multi-channel.

## Invert Phase

Inverts the polarity of each channel. Multi-channel.

## Mid/Side Encoder

Converts left and right to Mid on the first pin and Side on the second. Stereo.

## Mid/Side Decoder

Converts Mid and Side back to left and right. Put an encoder and decoder around separate processing of the two pins. The round trip is bit-exact. Stereo.
