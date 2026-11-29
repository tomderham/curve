<img src="docs/images/curve-icon.png" width="128" height="128" alt="Curve app icon">

# Curve

[Website](https://tomderham.github.io/curve/) · [Download](https://github.com/tomderham/curve/releases/latest) · [Help](https://tomderham.github.io/curve/help/)

Curve is a free, lightweight, background audio plugin host for macOS (Sonoma 14.2 and above), running natively on both Apple Silicon and Intel-based Macs.
It runs in the macOS system menu bar and provides a stable way to run a chain of audio plugins (effects and/or instruments) with a focus on a fast, preset-based workflow and audio device resilience.

A primary use case for this app is to host equalizer (EQ) plugins for real-time headphone and/or speaker calibration, allowing you to apply system-wide audio correction without needing hardware-based solutions or additional loopback drivers. Other use cases include always-active host for instrument plugins, which might be MIDI enabled. See the examples below.

## Curve Help

[Curve Help](https://tomderham.github.io/curve/help/) explains how to use everything in Curve, from your first preset to loopback, AutoEQ and MIDI control. It's also in the app: select Settings -> 'Curve Help'.

## Features

- Supported external plugin formats: Audio Units (AU) and VST3.
- Universal 2 Binary, natively supporting both Apple Silicon and Intel based macOS Macs.
- Stable plugin hosting based on JUCE 8.0.16, with backported fixes.
- Discrete menu bar app with quick preset change control; create, load and save presets comprising an arbitrary chain of plugins.
- Menu bar panel to switch presets, bypass and open plugins, and set Mono, Dim, Mute and the output volume, without opening the editor.
- Fast preset switching from the menu bar panel, a global keyboard shortcut and number keys, or a MIDI controller, and scenes that switch between variations of a preset without reloading its plugins.
- Plugin window layouts saved with each preset: lock them in place with their title bars hidden, snap them into line, crop a plugin's window to the part you need, and keep any window on top.
- Automatic handling of preferred audio interfaces, recovery after audio interface disconnect/reconnect and device sleep, etc.
- Full control over audio device settings, including channel selection on input and output interfaces, sample rate, and buffer latency.
- Native bit-perfect loopback support (without additional drivers); also an (optional) feature to force system audio output to the loopback.
- Headphone EQ from the AutoEQ database, or imported from AutoEQ, Squig.link and REW files.
- Native (internal) plugins for headphone crosstalk and studio monitor emulation when using headphones.
- Native (internal) utility plugins for gain, safety clipping, phase inversion, panning, stereo/mid-side processing, sample-accurate delay and metering (levels, VU, loudness and spectrum).
- Native (internal) plugins to record to WAV, AIFF or FLAC with pre-roll, loop and overdub, play audio files from a playlist, and click a metronome, with a preset tempo, time signature and transport for host-synced plugins.
- Tools for a stage layout: a Transport window, a Score Viewer that turns pages from MIDI or a page-turner pedal, and a Music Remote that controls the Music app or Spotify.
- MIDI Learn: control plugin parameters, node bypass and preset switching from a MIDI controller.
- Optional release of the audio interface when idle, which allows AirPods automatic switching.
- Optional control of Curve's output volume, or only the system audio from the Interface Loopback (In) node, from the keyboard's volume keys, for interfaces without a volume control of their own, with an on-screen volume overlay.
- Dock icon while a window is open (or always, or never), open at login and automatic update checks.


## Quick start

Download the pre-built `Curve.app` from the latest [GitHub Release](https://github.com/tomderham/curve/releases), copy it to your Applications folder and open it. Curve needs macOS Sonoma 14.2 or later.

Curve's icon is added to the macOS menu bar as shown below. The editor window opens on first use, but after that Curve starts with no windows open, and has a Dock icon only while a window is open. Click the menu bar icon to open the menu bar panel, or, when the editor is open, use the burger icon at the top left of its window for Curve's menu.
</br>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/menu-bar-icon-white.png">
  <img src="docs/images/menu-bar-icon-black.png" width="22" height="22" alt="Curve's menu bar icon, a disc with a curve cut out of it">
</picture>

1. If you use third-party plugins, select Settings -> 'Plug-in Manager', click Options... and scan for AU and VST3 plugins.
2. Select Settings -> 'Audio Settings' and choose your interfaces, channels, sample rate and buffer size.
3. In the editor, right-click the background to add plugins, then drag between the gray pins to connect them.
4. Select 'Save As Preset...' from Curve's menu. Your presets then appear in the menu bar panel, ready to switch between.

The [Getting started](https://tomderham.github.io/curve/help/getting-started.html) page has the full walkthrough.

<img width="282" height="338" alt="MainMenu" src="https://github.com/user-attachments/assets/899a10a6-071f-45e0-ab74-0988ea2d8695" />
<img width="282" height="338" alt="AudioSettings" src="https://github.com/user-attachments/assets/09f7eace-a963-40a3-9709-a286135bab95" />
<br>
<img width="740" height="610" alt="Preset 1" src="docs/images/preset-1.png" />
<img width="740" height="610" alt="Preset 2" src="docs/images/preset-2.png" />
<img width="740" height="610" alt="Preset 3" src="docs/images/preset-3.png" />


# Building from source code on macOS

Please note that this project is licensed under the AGPLv3, as it is derived from the JUCE framework. Ensure that your use of this code and any derivative works complies with the terms of this license and includes the necessary copyright notices.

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
    In an existing clone, run `git submodule update --init` instead.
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

