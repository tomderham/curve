<img src="docs/images/curve-icon.png" width="128" height="128" alt="Curve app icon">

# Curve

[Website](https://tomderham.github.io/curve/) · [Download](https://github.com/tomderham/curve/releases/latest) · [Help](https://tomderham.github.io/curve/help/)

Curve is a free, open-source menu bar app that runs Audio Unit and VST3 plug-ins on everything your Mac plays, with no drivers to install. macOS 14.2 (Sonoma) or later, on Apple silicon or Intel.

<img src="site/assets/hero.png" width="900" alt="Curve's menu bar panel with presets and plug-in switches, beside the editor showing a chain from Interface Loopback, through crossfeed and EQ, to Audio Output.">

## Headphone and speaker correction

Search the AutoEQ database for your headphones and Curve builds the EQ for you, or import a curve from AutoEQ, Squig.link or REW. Add crossfeed, or emulate studio speakers on headphones.

<img src="site/assets/headphones.png" width="900" alt="The AutoEQ search with Sennheiser HD 650 selected, beside the Parametric EQ made from it.">

## Your plug-ins on everything

Process music, films and calls through the plug-ins you already own. Curve taps your audio device's output directly, with no virtual device in the path, and can send separately corrected audio to each set of outputs.

<img src="site/assets/everything.png" width="900" alt="A preset sending system audio through several EQs to separate outputs, beside the loudness meter.">

## Practice and play live

Keep a piano, synth or guitar rig ready without opening a DAW. Loop, play backing tracks, click a metronome and read your score, then lock the windows into a layout and switch scenes without reloading plug-ins.

<img src="site/assets/stage-piano.jpg" width="900" alt="A locked window layout with a piano, the Looper, Transport, Metronome and a chord chart.">

## Features

- Audio Units and VST3 effects and instruments, in chains with any routing.
- Bit-perfect, low-latency system audio loopback without drivers, with full control of device, channels, sample rate and buffer size.
- Menu bar panel for presets, plug-in bypass, Mono, Dim, Mute and volume.
- Presets and scenes, switched from the panel, keyboard or MIDI, with MIDI Learn for plug-in controls.
- A master with its own presets, such as speaker or headphone correction, that stays in place as you switch presets.
- Multi-Core Processing, which shares heavy presets across your Mac's cores.
- Plug-in window layouts saved with each preset: lock, snap, crop and keep on top.
- Built-in plug-ins for EQ, crossfeed, metering, tuning, routing, recording, looping, playback, impulse responses and NAM amp models, plus Transport, Score Viewer and Music Remote.
- Built-in effects: compressors, noise gate, drive, saturation, exciter, phasers, tremolo, envelope filters, chorus, flanger, delays, tape echo, reverb, pitch shifting and stereo widening, many modeled on classic pedal and studio equipment circuits.
- Follows your Mac's output device if you like, and recovers by itself after sleep or reconnecting an interface.
- Stable hosting based on JUCE 8.0.18 with backported fixes. Help in nine languages.

## Quick start

1. Download Curve from the [latest release](https://github.com/tomderham/curve/releases/latest), copy it to your Applications folder and open it. It lives in your menu bar:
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

Please note that this project is licensed under the AGPLv3, as it is derived from the JUCE framework. Ensure that your use of this code and any derivative works complies with the terms of this license and includes the necessary copyright notices.

The exception is the plug-ins' signal processing, which doesn't depend on JUCE: the `*Dsp.h` headers in `Source/Plugins` and the others marked `SPDX-License-Identifier: MIT` at the top are under the MIT license, as each file states.

The CMake build process is configured to produce a Universal 2 Binary for macOS by default.

This application was developed based on the `AudioPluginHost` example provided with the JUCE framework. Many thanks to the JUCE developers for making this framework and the reference host application available under open source license.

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


# Use of AI

This project makes extensive use of AI tools, working under the maintainer's direction, to write code, tests and documentation. The maintainer sets the design and behavior of each feature, and reviews and tests every change in the app with real audio hardware before release. The DSP models are based on published circuits, service notes and research papers. The maintainer is responsible for all of the code.
