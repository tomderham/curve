<img src="docs/images/curve-icon.png" width="128" height="128" alt="Curve app icon">

# Curve

[Website](https://tomderham.github.io/curve/) · [Download](https://github.com/tomderham/curve/releases/latest/download/Curve_Installer.dmg) · [Help](https://tomderham.github.io/curve/help/)

**Hear it right. Play it live.** Curve is a free, open-source app that puts effects, loops and amps in your Mac's menu bar, for your instruments and for everything your Mac plays. Chain as many as you like, along with your own AU and VST3 plug-ins, and save every chain as a preset.

macOS 14.2 (Sonoma) or later, on Apple silicon or Intel, with no drivers to install.

<img src="site/assets/site/img/og-hero.jpg" width="900" alt="On the left, a preset with Curve's Drive, BBD Modulation and Tape Echo. On the right, the Master, with Curve's EQ and a pair of headphones.">

Your presets are for what you're playing. The Master has its own, chosen separately, for chains that often stay the same, like an EQ for your headphones or your speakers.

## Effects with a circuit inside

Overdrives and fuzzes, chorus and flanger, tape echo, studio compressors, spring and plate reverbs, and guitar and bass amps. The classics are worked out from their schematics, part by part. Curve plays your NAM models and cabinet IRs too, and can make new ones from your own plug-ins. [Hear them](https://tomderham.github.io/curve/effects/).

<img src="site/assets/site/img/amps.jpg" width="900" alt="A tube head on its cabinet, a combo and a bass rig.">

## Practice and write

Play a loop, and Harmony Ideas works out its chords, then plays you ideas with bass and drums. Find loops by key and tempo, loop yourself, follow a song's chords, tune up and keep time. [More on practice and writing](https://tomderham.github.io/curve/practice/).

<img src="site/assets/site/img/w-harmony.jpg" width="640" alt="Harmony Ideas showing a loop of four chords and three ideas for it.">

## Perform

Set up each song as a scene, switch by foot without reloading plug-ins, and keep your score beside your controls. Then lock the windows and forget there's a computer. [More on playing live](https://tomderham.github.io/curve/perform/).

<img src="site/assets/site/img/stage.jpg" width="900" alt="A laptop running the Loop Player behind a foot controller.">

## Listen

Curve works on whatever your Mac plays: a streaming service, your own library, a movie, or the mix in your DAW. Look up your headphones in AutoEQ, or import a correction from Squig.link or REW. Add crossfeed, or hear a pair of studio speakers in a room that isn't there. [More on listening](https://tomderham.github.io/curve/listen/).

<img src="site/assets/site/img/eq.jpg" width="900" alt="Curve's EQ window: a curve with eight bands to drag.">

## Features

- Audio Unit and VST3 effects and instruments, in chains with any routing: side by side, switched, or to more than one output.
- Bit-perfect, low-latency system audio loopback without drivers, with any apps you choose left out, and full control of device, channels, sample rate and buffer size.
- Menu bar panel for presets, the Master, plug-in bypass, Mono, Dim, Mute and volume.
- Presets and scenes, switched from the panel, keyboard or MIDI, with MIDI Learn for plug-in controls.
- Plug-in window layouts saved with each preset: lock, snap, resize and keep on top.
- About 50 plug-ins of Curve's own:
  - **Amps and cabinets:** Guitar Amp, Bass Amp, NAM Loader, IR Loader
  - **Drive and dynamics:** Drive, Saturation, Exciter, Compressor, De-Esser, Noise Gate, Clipper
  - **Modulation, delay and reverb:** BBD Modulation, Phaser, Tremolo, Rotary, Envelope Filter, Digital Delay, Tape Echo, Granular, Reverb
  - **EQ, headphones and stereo:** Parametric EQ, Graphic EQ, Headphone Crossfeed, Headphone Speaker Emulation, Matrix Convolver, Widener
  - **Pitch and harmony:** Tuner, Chords, Harmony Ideas, Pitch, Resonator
  - **Loops and playback:** Looper, Loop Player, Player, Audio Recorder, Metronome, Transport, Score Viewer, Music Remote
  - **Tools:** Meter, A/B Switch, IR Capture, NAM Capture and more
- Latency shown for each plug-in, and Multi-Core Processing to share heavy presets across your Mac's cores.
- Follows your Mac's output device if you like, and recovers by itself after sleep or reconnecting an interface.
- Help in nine languages.

## Quick start

<img src="docs/guide/images/editor@2x.png" width="500" alt="Curve's editor: Audio Input into Drive, Amp and Digital Delay, then the Master."> <img src="docs/guide/images/menu-bar-panel@2x.png" width="310" alt="The menu bar panel, with presets, the Master's presets and plug-in switches.">

1. [Download Curve](https://github.com/tomderham/curve/releases/latest/download/Curve_Installer.dmg) ([what's new](https://github.com/tomderham/curve/releases/latest)), copy it to your Applications folder and open it. It lives in your menu bar:
   <picture>
     <source media="(prefers-color-scheme: dark)" srcset="docs/images/menu-bar-icon-white.png">
     <img src="docs/images/menu-bar-icon-black.png" width="22" height="22" alt="Curve's menu bar icon, a disc with a curve cut out of it">
   </picture>
2. If you use third-party plug-ins, select Settings > Plug-in Manager and click Scan for New Plug-ins.
3. Select Settings > Audio Settings... and choose your interfaces, channels, sample rate and buffer size.
4. In the editor, right-click the background to add plug-ins, then drag between the gray pins to connect them.
5. Select Save As Preset... from Curve's menu. Your presets then appear in the menu bar panel, ready to switch between.

The editor opens on first use. Click the menu bar icon for the panel, or the menu icon at the top left of the editor for Curve's menu.

[Curve Help](https://tomderham.github.io/curve/help/) covers everything, starting with [Getting started](https://tomderham.github.io/curve/help/getting-started.html). It's also in the app, under Settings > Curve Help. For questions, problems and ideas, there's the [Curve Forum](https://tomderham.github.io/curve/forum/).


# Building from source code on macOS

The CMake build process is configured to produce a Universal 2 Binary for macOS by default.

## Prerequisites

Before you begin, ensure you have the following installed:

1.  **Xcode Command Line Tools**: If you don't have them, open `Terminal` and run:
    ```sh
    xcode-select --install
    ```

2.  **CMake**: The easiest way to install CMake is using [Homebrew](https://brew.sh/):
    ```sh
    brew install cmake
    ```

## Build Instructions

The project is built using CMake. It is not necessary to use Projucer or Xcode IDE. The build also generates the Curve Help book from `docs/guide/` using `scripts/build_help.py`, which needs Python 3.

1.  **Clone the repository with its JUCE submodule, and create a build directory:**
    ```sh
    git clone --recurse-submodules https://github.com/tomderham/curve.git
    cd curve
    mkdir -p build
    ```
    In an existing clone, run `git submodule update --init --recursive` instead.
2.  **Configure the project and compile with CMake:** Run CMake from the new build directory
    ```sh
    cd build
    cmake .. -DCMAKE_BUILD_TYPE=Release && cmake --build .
    ```
3.  **Run the application:** You can run the app directly, but it is better to copy/move it to your computer's `/Applications` folder. The CMake script attempts to code-sign the binary with the necessary entitlements, but if you find the binary fails to run or there are issues with persistent macOS privacy permissions, double-check that your code-signing setup is correct. Curve Help only opens when the app is in `/Applications`.

    To open it from the terminal:
    ```sh
    open ./Curve_artefacts/Release/Curve.app
    ```


# License and credits

Curve is licensed under the [AGPLv3](LICENSE), as it's derived from the JUCE framework. If you use this code or build on it, follow the terms of that license and keep the copyright notices.

The exception is the plug-ins' signal processing, which doesn't depend on JUCE: the `*Dsp.h` headers in `Source/Plugins` and the others marked `SPDX-License-Identifier: MIT` at the top are under the MIT license, as each file states.

Curve is built on the work of others, with thanks to:

- [JUCE](https://juce.com), the application framework. Curve started from its `AudioPluginHost` example, and uses JUCE 8.0.18 with [fixes of its own](https://github.com/tomderham/JUCE).
- [Neural Amp Modeler](https://github.com/sdatkinson/neural-amp-modeler) by Steven Atkinson, for NAM Loader and NAM Capture, with [Eigen](https://gitlab.com/libeigen/eigen), [JSON for Modern C++](https://github.com/nlohmann/json), [auraloss](https://github.com/csteinmetz1/auraloss) and recordings from TONE3000's [nam-wasm](https://github.com/tone-3000/nam-wasm).
- [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) by Signalsmith Audio, for changing pitch and tempo.
- [ChordMini](https://github.com/ptnghia-j/ChordMini) and [BTC](https://github.com/jayg996/BTC-ISMIR19) by Jonggwon Park, for recognizing chords, and [ChoCo, the Chord Corpus](https://github.com/smashub/choco) (CC BY 4.0), for the chord habits of each genre in Harmony Ideas.
- [SADIE II](https://www.york.ac.uk/sadie-project/) by the University of York, for the head measurements in Headphone Speaker Emulation.
- [AutoEQ](https://github.com/jaakkopasanen/AutoEq) by Jaakko Pasanen, for the headphone profiles that Curve can download.

[Licenses and third-party notices](Source/Assets/ThirdPartyNotices.txt) has the full list with every license, and the research papers behind the models.

The products that Curve's effects are modeled on belong to their owners, who have no connection with Curve: [more about product names](https://tomderham.github.io/curve/help/curve-plugins.html#product-names).


# Use of AI

This project makes extensive use of AI tools, working under the maintainer's direction, to write code, tests and documentation. The maintainer sets the design and behavior of each feature, and reviews and tests every change in the app with real audio hardware before release. The DSP models are based on published circuits, service notes and research papers. The maintainer is responsible for all of the code.
