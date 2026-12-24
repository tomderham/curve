# Amps and Cabinets

To build an amp from files, load an amp model in the NAM Loader, then a cabinet in an IR Loader after it. Put pedals, such as [Drive](drive-and-saturation.md), before them, and delay and reverb after.

## NAM Loader

Plays a Neural Amp Modeler model (a .nam file): an amp, a pedal, or an amp with its cabinet, captured from the real thing by a neural network. Thousands are shared for free online, for example on TONE3000. It plays them as the official Neural Amp Modeler plug-in does, so a model sounds the same in Curve. Its output is stereo, from a mono or stereo input; a stereo input is mixed to mono first, as the official plug-in does.

- **Open...** opens a model, or drop one on the window. ◀ and ▶ step to the previous and next model in the same folder, round to the start, and clicking the name lists the folder's models, a folder at a time, with a search of all of them. Before one is open, they look in your Documents folder, or the folder chosen in Preferences, in the Files tab.
- The window shows what kind of model it is, its sample rate, and whether it gives its loudness and the levels it was captured at.
- The preset saves where the file is, not the file itself. If it has moved, the window says File not found, and the input passes through until it's back. Changing model dips the sound for a moment, so it doesn't click. Set the NAM Loader to Vary by Scene to give each [scene](presets.md) its own model.
- A model of an amp alone, or a pedal, has no cabinet: put an **IR Loader** after it, with a cabinet IR. A model of a full rig, with its cabinet, needs none.
- The NAM Loader has no gate of its own: put a **Noise Gate** after it, with **Sidechain** on and the interface's input connected to its sidechain pins, so it decides from the clean guitar and cuts the noise the model adds as well.
- **Input** sets the level into the model: more drives it harder, as a louder guitar or a booster would.
- **Bass**, **Middle** and **Treble** shape the sound after the model, flat at 5.
- **Output** sets the level out.
- **Output Mode** sets how loud a model plays. Modes a model can't do are dimmed, and have no effect with it.
  - **Raw** plays the model as loud as it comes out.
  - **Normalized**, the default, brings each model to the same loudness, from what the model says it is, so you can switch between models without jumps in level.
  - **Calibrated** plays the model as loud as the captured gear was, from the level the model was captured at and your interface's.
- **Calibrate Input** and the level beside it describe your interface, so they're one setting for every NAM Loader, in every preset. Set the level to your interface's input level at 0 dBFS, in dBu, from its specifications (12 dBu at first). With Calibrate Input on, a model that gives the level it was captured at is driven as the real gear was by the same guitar: Input then adds to that.
- **Slim** appears for a slimmable model, which contains several sizes of network: from its smallest, which uses the least CPU (0%), to all of it (100%, the default). Changing it loads the model again.
- Models are made at one sample rate, nearly always 48 kHz. At 48 kHz there's no latency. At another rate the model runs at its own between two resamplers, which adds a little latency, for example 27 samples at 44.1 kHz, which Curve compensates for; the window then shows both rates and the latency.
- A model uses more CPU than most plug-ins: a standard one a few percent of one core, a large one more.
- Its [Custom Controls](curve-plugins.md#windows) can include Next Model and Previous Model.
- Neural Amp Modeler is an open-source project by Steven Atkinson; the NAM Loader uses its code (MIT License). TONE3000 is a trademark of its owner, which isn't affiliated with Curve.

## IR Loader

Plays an impulse response (IR) from a file. Its output is stereo, from a mono or stereo input.

An IR records how a space or a piece of gear answers a single click, so whatever you play through it sounds as if it were played there: a guitar cabinet and its microphone, a room, a hall, a spring or a plate, or any other IR, including ones you make yourself.

- **Open...** opens an IR, a WAV, AIFF, FLAC or CAF file, or drop one on the window. ◀ and ▶ step to the previous and next IR in the same folder, round to the start, and clicking the name lists the folder's IRs, a folder at a time, with a search of all of them. Before one is open, they look in your Documents folder, or the folder chosen in Preferences, in the Files tab.
- **Channels:** a mono file plays on both sides, and a stereo one left to left and right to right. A four-channel file is true stereo: left to left, left to right, right to left and right to right.
- The window shows the IR's channels, length and sample rate, and its level over time or, for one as short as a cabinet's, its frequency response, which follows Length, Low Cut and High Cut. An IR at another sample rate is converted when it's loaded. Only the first 30 seconds of a longer file are used.
- The preset saves where the file is, not the file itself. If it has moved, the window says File not found, and the input passes through until the file is back or you open another. Set the IR Loader to Vary by Scene to give each [scene](presets.md) its own IR, for example another cabinet for a solo; changing IR crossfades from one to the other.
- **Length** sets how much of the IR plays, from its start, to shorten a reverb or a cabinet's ring: below 100% the rest is left off, and what's kept fades out over its last fifth. For a longer IR, such as a reverb, the window shades what's left off.
- **Pre-delay** holds back the IR's sound by up to 250 ms, for space between a note and its reverb.
- **Low Cut** and **High Cut** filter the IR's sound; at the ends of their range they're off.
- **Width** narrows the IR's sound to mono (0%), or widens it up to twice as wide (200%). **Level** sets its level.
- **Auto Level**, on at first, brings each IR to about the level of its input, so you can compare and switch IRs at the same level. Off, an IR is as loud as its file makes it.
- **Mix** sets the input against the IR's sound, from the input alone to the IR's sound alone; in between, for example, it blends a direct guitar with its cabinet.
- Its [Custom Controls](curve-plugins.md#windows) can include Next IR and Previous IR.
- No latency, however long the IR. A long IR, such as a hall, uses more CPU than a short one, such as a cabinet, but even a 10-second true-stereo IR at 96 kHz uses only a few percent of one core.
