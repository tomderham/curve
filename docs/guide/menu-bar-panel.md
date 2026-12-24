# The menu bar panel

Click Curve's icon in the menu bar to open the panel. It's where you switch presets, turn plug-ins on and off, and set Curve's output, without opening the editor. Click anywhere outside it, or press Esc, to close it.

To open Curve's menu instead, as earlier versions did, select Settings > Preferences..., then the Menu Bar tab, and turn on Use legacy menu.

## Header

The header shows the output interface and its sample rate. Point at it to see the buffer size and plug-in latency. If Curve has released the interface while nothing is playing, it says Released while idle. See [AirPods and automatic switching](audio-settings.md). If something keeps Curve from hearing its input or the loopback, such as macOS not allowing it the microphone, a warning below the header says so, with a button that opens what fixes it.

Click the gear for the Settings menu: Audio Settings..., Plug-in Manager, Preferences..., Restore Window Layout, Lock Plug-in Windows for This Preset, Curve Help, About Curve and Quit Curve.

## Presets

Your presets are listed in alphabetical order, with each group of [scenes](presets.md) together on one card, marked with its color down the edge. The current preset has a check mark. Click a preset to switch to it.

The key beside each preset selects it while the panel is open. Right-click a preset and select Key to give it a key of its own. See [Switch presets from the keyboard](keyboard-shortcuts.md).

When the current preset has unsaved changes, the heading says Presets • modified. Click Save... to save it. See [Presets](presets.md).

## Master

While the current preset has a Master node, a Master column beside your presets lists your master presets. The current one has a check mark. Click one to switch the master to it. An orange dot beside the heading means the master preset has unsaved changes. See [The master](master.md).

## Tools

Off by default. Turn it on in the Menu Bar tab of Preferences. If the preset has tools, such as the Transport or Score Viewer, there's a button for each. It's lit while the tool's window is open. Click it to open or close the window. To leave one out, right-click its chip in the editor and turn off Show in Menu Bar Panel. See [Curve Plug-ins](curve-plugins.md).

## Plug-ins

The current preset's plug-ins are listed with a switch to turn each one on or off, and a button to open or close its window. Bypassed and muted plug-ins are dimmed, and muted ones say so. A Meter plug-in shows its level. Click the arrow beside it to show its readings, as its window shows them. A Tuner shows the note it hears, and a dot for how far off it is. Click the arrow beside it for a needle and the strings, and use its switch to mute the output while you tune.

While the preset has a Master node, plug-ins in the [master](master.md) can be listed too, under a Master heading after the preset's. They're left out unless you ask: right-click a plug-in's node in the master's editor and select Show in Menu Bar Panel. Bypass Effects doesn't bypass them.

Right-click a plug-in for more options: open or close its window, Keep Window on Top, Crop Window, and Change Window Crop and Remove Window Crop once it's cropped (see [Plug-in windows](editor.md)), Bypass, Mute, or Hide from Menu Bar Panel. To show a hidden plug-in again, right-click its node in the editor and select Show in Menu Bar Panel.

Click Bypass Effects to bypass all the effects in the preset at once, to compare with and without them. Audio sources, such as instruments, the Player and the Looper, keep running, as do Meters, Tuners and Chords. Click Turn Effects On to turn them back on. This doesn't change the preset.

## Tempo

Off by default. Turn it on in the Menu Bar tab of Preferences. It shows the preset's tempo, which you can click to type, the time signature, Tap, and Play/Stop for the transport. See [Tempo and transport](editor.md).

## Output

These apply to everything Curve plays, in every preset:

- **Mono:** mixes each pair of outputs to mono.
- **Dim:** turns Curve's output down by 20 dB.
- **Mute:** mutes Curve's output.

They stay on until you turn them off, and the editor's status bar says when one is on. You can also map them to a MIDI controller. See [MIDI control](midi-control.md).

The slider sets the output interface's own volume, as macOS's volume menu does. While the volume keys set Curve's own volume instead, it sets that. See [Set Curve's volume with the volume keys](keyboard-shortcuts.md). If there's no volume it can set, it isn't shown. The meter at the right shows Curve's output level.

## Footer

- **Show Editor:** opens the editor. When it's open, the button hides it, or brings it to the front if it's behind other windows or on another Space.
- **Hide Plug-in Windows:** hides the preset's open plug-in windows together, and Show Plug-in Windows brings them back. See [Plug-in windows](editor.md).

While Curve has a Dock icon, these are also in the icon's menu: right-click it.

## Customize the panel

Select Settings > Preferences..., then the Menu Bar tab:

| Item | What it does | Default |
|---|---|---|
| Use legacy menu | Clicking the menu bar icon opens Curve's menu instead of the panel. | Off |
| Menu Bar Panel Shows | Choose which sections to show: Tools, Plug-ins, Output controls, Output volume, Output level meter, and Tempo and transport. | All except Tools, and Tempo and transport |
| Panel Background | Frosted (same as macOS menus), Liquid Glass, which follows the Liquid Glass setting in System Settings > Appearance, or Solid. | Frosted |
| Panel Appearance | Follow System, Light or Dark. | Follow System |
