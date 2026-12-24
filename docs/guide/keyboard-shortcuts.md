# Keyboard shortcuts

## Open the menu bar panel from anywhere

The global shortcut opens the [menu bar panel](menu-bar-panel.md), or Curve's menu if you use the legacy menu, even when another app is in front. It's off until you set it up.

1. Select Settings > Preferences..., then the Keyboard tab, and click Change... next to Global Menu Shortcut.
2. Click Record Shortcut, then press a key combination that includes Command, Option or Control. Press Esc to cancel.
3. Click Save.

Click Reset to Default to use ⌥⇧C, or Disable to turn the shortcut off.

## Show or hide plug-in windows from anywhere

The Plug-in Windows Shortcut shows or hides the current preset's plug-in windows together, even when another app is in front. It's off until you set it up: click Change... next to Plug-in Windows Shortcut in the Keyboard tab, then record a shortcut as above. It has no default. See [Plug-in windows](editor.md).

## Restore the window layout from anywhere

The Window Layout Shortcut puts the current preset's plug-in windows back as its window layout has them, even when another app is in front. It's off until you set it up: click Change... next to Window Layout Shortcut in the Keyboard tab, then record a shortcut as above. It has no default. See [Plug-in windows](editor.md).

## Set Curve's volume with the volume keys

Some audio interfaces have no volume control that macOS can use, so the keyboard's volume keys do nothing. Curve can use the keys to set its own output volume instead.

1. Select Settings > Preferences..., then the Keyboard tab. Set Volume Keys to When macOS Can't Control the Interface's Volume.
2. When macOS asks, give Curve Accessibility access in System Settings > Privacy & Security > Accessibility. Curve needs it to catch the keys.

Curve then shows its own volume overlay under the Sound icon in the menu bar, as macOS does.

- The volume keys step through 16 levels, as in macOS. Hold Shift and Option with a volume key for finer steps.
- The mute key turns Curve's output off and on.

Curve only takes the keys if macOS's output is Curve's output interface and macOS can't set the volume of the channels Curve plays through. This includes interfaces with no volume control at all, and interfaces whose macOS volume control covers only some of their channels, not the ones Curve plays through. Otherwise the keys work as usual in macOS. To make the keys always set Curve's volume, select Always instead.

By default, Curve's volume applies to everything Curve outputs, after your plug-ins. To set only the volume of the audio from macOS and other apps, select Control Interface Loopback Volume in the menu below Volume Keys. The keys then turn down only the [Interface Loopback (In)](loopback.md) node, so audio from Audio Input and from instrument plug-ins in Curve keeps its level. If the preset has no connected Interface Loopback (In) node, the keys work as usual in macOS. Select Control Curve's Output Volume to go back.

Curve's volume applies when the keys set it, and when the interface has no volume that macOS can set, as the slider in the [menu bar panel](menu-bar-panel.md) sets it then. Otherwise Curve plays at full level. Curve remembers it when you quit. At full volume the audio is left untouched.

To hide the overlay, turn off Show Volume Overlay in the Keyboard tab.

## Switch presets from the keyboard

With the menu bar panel or Curve's menu open, press a key to select a preset. The key is shown beside each preset.

| Presets | Keys |
|---|---|
| 1 to 10 | 1 thru 0 |
| 11 to 20 | Option with 1 thru 0 |
| 21 to 30 | Shift with 1 thru 0 |

For example, press the global shortcut and then 2 to switch to your second preset from any app.

By default, keys go down the list in the order the panel shows the presets, so a preset's key changes when presets are added or renamed. To give a preset a key of its own, right-click it in the menu bar panel or the Save Preset window, select Key, then choose a key. The other presets take the keys that are left. Select Automatic, from Its Place in the List to go back. To see and set every preset's key in one list, select Settings > Preferences..., then the Keyboard tab, and click Keys... next to Preset Keys.

## In the editor

| Key | Action |
|---|---|
| ⌘N | New preset, or a new master preset if you're editing the master |
| ⌘S | Save the preset, or the master preset, under its own name |
| ⇧⌘S | Save As Preset..., or Save Master Preset As... |
| Esc | Go back from the master to the preset |

## In the editor during MIDI Learn or cropping

| Key | Action |
|---|---|
| Esc | Finish MIDI Learn, or finish cropping a plug-in window |
| Delete | Remove the mapping for the selected control, during MIDI Learn |

Esc or Return also finishes cropping in the plug-in window itself, unless the plug-in takes the key. See [Plug-in windows](editor.md).
