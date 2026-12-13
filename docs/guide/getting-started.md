# Getting started with Curve

Curve needs macOS Sonoma 14.2 or later, on Apple silicon or Intel.

## Install Curve

1. Download Curve from the [latest release](https://github.com/tomderham/curve/releases).
2. Open the disk image and drag `Curve.app` onto the Applications folder beside it.
3. Open Curve from your Applications folder. If you open it from the disk image instead, Curve offers to move itself there: click Move to Applications.

Curve runs in the menu bar. The editor window opens on first use. After that Curve starts with no windows open, and it's in the Dock only while the editor or a plug-in window is open.

Click Curve's menu bar icon to open the [menu bar panel](menu-bar-panel.md), where you switch presets and open the editor. Curve's menu is the menu icon at the top left of the editor window. The Settings items, such as Audio Settings... and Preferences..., are in its Settings submenu, and in the gear menu at the top right of the panel.

## Scan for plug-ins

Skip this if you only want macOS's built-in plug-ins, such as AUNBandEQ, or [Curve's own plug-ins](curve-plugins.md).

1. Select Settings > Plug-in Manager.
2. Click Scan for New Plug-ins. It scans for both AudioUnit and VST3 plug-ins, skipping a format with none installed. This can take a while, and macOS may ask you to allow Curve to access folders that plug-ins use.
3. Close the window.

More..., beside it, has the other options, such as scanning a single format or clearing the list.

## Choose your audio devices

1. Select Settings > Audio Settings...
2. Select the output interface and, unless you're using [loopback](loopback.md), the input interface.
3. Select the channels you want, plus the sample rate and buffer size.
4. If you use MIDI, select your MIDI interfaces.
5. Close the window.

## Build your first preset

A preset is a chain of connected nodes in the editor. If the editor isn't open, click Show Editor at the bottom of the menu bar panel.

1. You'll see the Audio Input, Interface Loopback (In) and Audio Output nodes, with gray pins for the channels you enabled.
2. Right-click the editor background and select a plug-in. Its node appears with inputs at the top and outputs at the bottom.
3. Drag from a gray pin on the input node to an input pin on the plug-in.
4. Drag from the plug-in's output pins to the Audio Output node.
5. Double-click the plug-in node to open its window and adjust it.
6. Select Save As Preset... from Curve's menu and give the preset a name.

If a preset doesn't use the Interface Loopback (In) node, remove it, or at least leave its pins unconnected. Otherwise it can mute your audio.

Take care with unusual routing. Curve has some protection against feedback loops, but a bad configuration can still damage equipment or your hearing.

## Finish setting up

- To start Curve at login, select Settings > Preferences... and turn on Open at Login.
- Automatic update checks are on by default. To turn them off, select Settings > Preferences... and turn off Auto-Check for App Updates.

## Next steps

- [The menu bar panel](menu-bar-panel.md)
- [Presets](presets.md)
- [Headphone EQ and AutoEQ](eq-and-autoeq.md)
- [Loopback and system audio](loopback.md)
