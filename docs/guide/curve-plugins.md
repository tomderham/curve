# Curve Plug-ins

Curve includes these plug-ins. To add a plug-in to a preset, right-click the editor background and select Curve Plug-ins. They're grouped there under headings, with the tools first.

Point at a control in one of their windows to see what it does, whether or not the editor is open.

Make the window of the Meter, Tuner, Audio Recorder, Looper, Player, Metronome or Music Remote smaller, for example to fit a stage layout, and it keeps the controls you play with, and leaves out options as it gets smaller. Make it bigger to get them back.

The windows of Graphic EQ, Exciter, Gain, Volume, Compressor, Clipper, Pan, Stereo Utility, Widener, Sample Delay, Headphone Crossfeed, Headphone Speaker Emulation, IR Loader, NAM Loader, Noise Gate, A/B Switch and the effects (BBD Modulation, Digital Delay, Drive, Envelope Filter, Phaser, Pitch, Reverb, Resonator, Saturation, Tape Echo and Tremolo) can be resized, and their controls grow or shrink to fit. Those with a footswitch, made small enough, show only the footswitch, for example to switch it from a stage layout. The window's title bar says which model it is, such as Rodent; if locked windows' title bars are set to show nothing, the name shows above the footswitch, or above the Live Controls or Custom Controls, instead. Compressor, Graphic EQ, NAM Loader, Noise Gate, Volume and the effects first show only the controls you play with, such as a pedal's own knobs. A/B Switch, Sample Delay, Gain, Pan and Stereo Utility have no footswitch, and go only as small as their controls stay readable.

The green button in the title bar takes any of these windows to a size that shows all its controls, and back again.

To keep a window showing the same thing at any size, right-click its background or its footswitch, or use Plug-in Window Shows in its node's menu, and select Live Controls (the controls you play with and the footswitch), Custom Controls (the ones you choose) or Footswitch Only. Native UI goes back to changing with the window's size. Clipper, Exciter, Headphone Crossfeed, Headphone Speaker Emulation, IR Loader and Widener have no Live Controls. Clipper, Headphone Crossfeed and Headphone Speaker Emulation have a power button in place of the footswitch, so their menu has Power Button Only. Gain, Pan, Stereo Utility, Sample Delay and A/B Switch have a power button too, and show every control at any size. Made small, A/B Switch shows a single button that steps through its choices. The green button still shows every control, then returns the window to how it was. The choice is saved as part of the window layout. In another app, with Curve's effects as plug-ins, it lasts until the window is closed, and there are no Custom Controls.

Custom Controls shows up to eight controls that you choose, beside the footswitch. It starts with the ones you play with. Click the + after them to choose others, or right-click one to move or remove it, as for [other plug-ins](editor.md). A control that the current model doesn't use is dimmed, and keeps its place. IR Loader's can include Next IR and Previous IR, and NAM Loader's Next Model and Previous Model.

Most effect windows are laid out like the front of a unit: the main controls are on a panel, and the finer controls, and Curve's own, are below it. A window in the panel shows what the effect does at its current settings, worked out by the effect itself, and is redrawn as you change them; it doesn't move with what you play. BBD Modulation and Phaser show their sweep, or for Analog Delay its repeats; Envelope Filter, how its filter follows two picked notes; Compressor, the two notes in and out; Tremolo, its level over time; Saturation and Drive, a sine in and out; Tape Echo, its tape and the heads Mode selects; Reverb and Digital Delay, what follows a short burst of noise; Exciter, a tone at Tune, and the harmonics it adds to it; Resonator, the chord it rings in pink noise; Graphic EQ, its response; Headphone Crossfeed, how much of one side's sound reaches each ear; Headphone Speaker Emulation, the room's sound after the speakers'; Widener, where Double's notes or Micro-Pitch's copies fall against the dry sound (early or late, sharp or flat, and the louder the larger), and for Spread and Width, the levels in the center and at the sides; IR Loader, the IR's level over time, or a cabinet's frequency response; and Pitch, the pitch and level of each voice next to your note (for Bend, the pitch over time as the pedal goes from heel to toe and back, or as Hold is pressed and let go). Noise Gate's window is its live meter, and live readouts, such as Tremolo's rate now, are shown in the window too.

Most of these windows have a bar along the top. Click ? at its right end to open that plug-in's part of this guide. The effects that have presets (BBD Modulation, Compressor, Digital Delay, Drive, Envelope Filter, Exciter, Graphic EQ, Noise Gate, Phaser, Pitch, Resonator, Reverb, Saturation, Tape Echo, Tremolo, Volume and Widener) also show the name of the current preset there. Click the name to load one of the Factory Presets or one of your User Presets, or click ‹ or › to step through them. A * after the name means a setting has changed since the preset was loaded.

In the same menu, Save As... saves the current settings as a preset of your own, and Save, Rename... and Delete change the one that's loaded. Your presets are kept in ~/Library/Audio/Presets/Curve, in a folder for each effect; Show User Presets in Finder opens it. Loading a preset leaves Bypass as it is, and controls that you play rather than set, such as Freeze in Reverb. A Curve preset keeps each plug-in's settings, along with the name of the preset they came from. Make the window small enough and the bar disappears.

## Find a plug-in

- [Tools and Playback](tools-and-playback.md): Transport, Score Viewer, Music Remote, Audio Recorder, Looper, Player, Loop Player, Metronome
- [EQ and Dynamics](eq-and-dynamics.md): Parametric EQ, Graphic EQ, Exciter, Gain, Volume, Noise Gate, Compressor, Clipper, Meter
- [Amps, Headphones and Stereo](amps-headphones-stereo.md): IR Loader, NAM Loader, Headphone Crossfeed, Headphone Speaker Emulation, Pan, Stereo Utility, Widener, Mid/Side Encoder, Mid/Side Decoder, Sample Delay, Invert Phase, A/B Switch
- [Tuning and Pitch](tuning-and-pitch.md): Tuner, Chords, Pitch, Resonator
- [Drive and Saturation](drive-and-saturation.md): Drive, Saturation
- [Modulation and Filters](modulation-and-filters.md): BBD Modulation, Phaser, Tremolo, Envelope Filter
- [Delay and Reverb](delay-and-reverb.md): Digital Delay, Tape Echo, Reverb

## MIDI-learnable controls

See [MIDI control](midi-control.md) for what each plug-in exposes.
