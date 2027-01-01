# Curve's Plug-ins in a DAW

Many of Curve's plug-ins also come as Audio Units and VST3s, for use in a DAW such as Logic Pro, Ableton Live or Cubase. They're free, and they're the same plug-ins: the same sound, controls and presets. Curve has them built in, so you don't need these to use them there, and it leaves them out of its menus.

## Install them

They need macOS 14.2 or later, on a Mac with Apple silicon or an Intel processor.

1. Download [Curve_FX_Installer.pkg](https://github.com/tomderham/curve/releases/latest/download/Curve_FX_Installer.pkg), and open it. It installs them all, in both formats. To leave some out, deselect them in the list before you click Install.
2. Open your DAW, or quit it and open it again. The plug-ins' names all start with Curve, and their maker is Curve FX.

Each release of Curve has an installer with the same version number. To update, run the new one.

To remove them, quit your DAW, then delete the ones that start with Curve from `/Library/Audio/Plug-Ins/Components` and `/Library/Audio/Plug-Ins/VST3`.

## Which there are

- [Amps and Cabinets](amps-and-cabinets.md): Guitar Amp, Bass Amp, IR Loader
- [Drive and Saturation](drive-and-saturation.md): Drive, Saturation
- [EQ and Dynamics](eq-and-dynamics.md): Graphic EQ, Exciter, Noise Gate, Compressor, De-Esser
- [Modulation and Filters](modulation-and-filters.md): BBD Modulation, Phaser, Tremolo, Rotary, Envelope Filter
- [Delay and Reverb](delay-and-reverb.md): Digital Delay, Tape Echo, Granular, Reverb
- [Tuning and Pitch](tuning-and-pitch.md): Chords, Harmony Ideas, Pitch, Resonator
- [Stereo](stereo.md): Widener
- [Headphone EQ and Correction](eq-and-autoeq.md): Headphone Speaker Emulation
- [Loops](loops.md): Looper

## What's different in a DAW

- **The window** always shows every control. Drag its bottom right corner to make it larger or smaller. Its size is saved with your project.
- **Automation** works for the knobs and switches, but not for the choice of model, circuit, mode or genre, or the Reverb's character. Your project still saves those.
- **MIDI Learn**, scenes and footswitches are Curve's own. In a DAW, use its automation and controller assignments instead. The Looper's buttons can be automated, so you can assign them to a foot controller.
- **Presets** you save for a plug-in are shared between Curve and your DAW.
- **Chords** holds the sound back a few seconds, as it does in Curve, and your DAW delays the other tracks to match. Turn it off while you record or play live.
- **Harmony Ideas** goes on the track that plays the loop. To give it chords from a MIDI keyboard, your DAW has to be able to send MIDI to an audio effect.
- **The Looper** doesn't save its loop with your project. To keep one, click **Save as File...**.
