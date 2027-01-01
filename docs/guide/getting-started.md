# Getting started with Curve

Curve needs macOS Sonoma 14.2 or later, on Apple silicon or Intel.

## Install Curve

1. Download Curve from the [latest release](https://github.com/tomderham/curve/releases/latest/download/Curve_Installer.dmg).
2. Open the disk image and drag `Curve.app` onto the Applications folder beside it.
3. Open Curve from your Applications folder. If you open it from the disk image instead, Curve offers to move itself there: click Move to Applications.

Curve runs in the menu bar. The editor window opens on first use. After that Curve starts with no windows open, and it's in the Dock only while the editor or a plug-in window is open.

Click Curve's menu bar icon to open the [menu bar panel](menu-bar-panel.md), where you switch presets and open the editor. Curve's menu is the menu icon at the top left of the editor window. The Settings items, such as Audio Settings... and Preferences..., are in its Settings submenu, and in the gear menu at the top right of the panel.

## Scan for plug-ins

Skip this if you only want macOS's built-in plug-ins, such as AUNBandEQ, or [Curve's own plug-ins](curve-plugins.md).

The first time Curve opens, it offers to scan the plug-ins already on your Mac: click Scan Now. To scan later, or to scan again:

1. Select Settings > Plug-in Manager.
2. Click Scan for New Plug-ins. It scans for AU, VST3 and LV2 plug-ins, skipping a format with none installed. This can take a while, and macOS may ask you to allow Curve to access folders that plug-ins use.
3. Close the window.

More..., beside it, has the other options, such as clearing the list. Under Plug-in Formats, untick a format you don't use, for example VST3 if you only use AU plug-ins: its plug-ins are taken out of the list, and scans leave it out. Presets that use one still load it, and macOS's built-in AUs always stay. Tick it again to scan it.

When plug-ins are installed, updated or removed, even while Curve is running, Curve asks whether to update the list, so it doesn't go out of date. Click Update List to scan just the ones that changed. If one of them is a plug-in you've used since Curve started, Curve then offers to restart, because macOS keeps running the version it loaded first until Curve quits. To stop being asked, untick Ask When Plug-ins Change in More....

## Choose your audio devices

1. Select Settings > Audio Settings...
2. Select the output interface and, unless you're using [loopback](loopback.md), the input interface. Until there's an output interface, the status bar at the bottom of the editor says No audio interface: click it to open Audio Settings.
3. Select the channels you want, plus the sample rate and buffer size.
4. If you use MIDI, select your MIDI interfaces.
5. Close the window.

## Build your first preset

A preset is a chain of connected nodes in the editor. If the editor isn't open, click Show Editor at the bottom of the menu bar panel.

1. You'll see the Audio Input, Interface Loopback (In) and Audio Output nodes, with gray pins for the channels you enabled.
2. Click the + at the top left of the editor and select a plug-in, or right-click the editor background and select one. Its node appears with inputs at the top and outputs at the bottom.
3. Drag from a gray pin on the input node to an input pin on the plug-in.
4. Drag from the plug-in's output pins to the Audio Output node.
5. Double-click the plug-in node to open its window and adjust it.
6. Select Save As Preset... from Curve's menu and give the preset a name.

This is all a preset needs. If you'd like the same headphone or speaker correction, or other plug-ins, after every preset, you can later connect your presets to a Master node instead of straight to Audio Output. See [The master](master.md).

If a preset doesn't use the Interface Loopback (In) node, remove it, or at least leave its pins unconnected. Otherwise it can mute your audio.

Take care with unusual routing. Curve has some protection against feedback loops, but a bad configuration can still damage equipment or your hearing.

## Finish setting up

- The first time Curve opens, it asks whether to open at login. To change this later, select Settings > Preferences... and turn Open at Login on or off.
- Automatic update checks are on by default. To turn them off, select Settings > Preferences... and turn off Auto-Check for App Updates.

## Next steps

- [The menu bar panel](menu-bar-panel.md)
- [Presets](presets.md)
- [The master](master.md)
- [Headphone EQ and Correction](eq-and-autoeq.md)
- [Loopback and system audio](loopback.md)
