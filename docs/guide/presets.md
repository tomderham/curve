# Presets

A preset stores a whole graph: its plug-ins and their settings, connections, audio channel routing, and MIDI mappings. Switching presets lets you change the settings of the same plug-ins, swap to different plug-ins, or change channel routing.

## Save a preset

1. Click Save... in the [menu bar panel](menu-bar-panel.md), or select Save As Preset... from Curve's menu. In the editor, press ⇧⌘S.
2. Enter a name and click Save.

Changes aren't saved to the preset automatically. Use Save As Preset... whenever you want to keep them. When the current preset has unsaved changes, the panel's Presets heading says modified, and the editor's title says Edited after the preset's name, with a dot in its close button. Any change counts, including a plug-in's settings, by hand or by MIDI, and bypassing or muting it. Where a Player, Score Viewer or Loop Player has got to doesn't. Some third-party plug-ins don't report every change made in their own window, so it may not be marked until Curve next opens, but it's saved with the preset.

In the editor, press ⌘S, or select Save from the editor's menu, to save the current preset under its own name. A [scene](#scenes) opens the Save Preset window instead, which says which other scenes the save updates.

⌘S doesn't save where your plug-in windows are unless you say so. The preset keeps the window layout it already has, so windows you've opened or moved for a moment don't change how it opens next time. To save the windows as they are now, click the window layout button, beside the lock in the editor's top bar, and select Save Window Layout to, followed by the preset's name. If they differ from the saved layout, the button has a dot, and ⌘S asks whether to save the layout too. If you choose Save Preset Only, Curve won't ask again until you next load the preset. Or use Save As Preset... and tick Save window layout: it's already ticked when you save under a new name, but not when you save over the current preset. See [Window layouts](editor.md#window-layouts).

By default, if you quit Curve with unsaved changes, it keeps them and restores them when it opens again, without changing the preset file. Loading another preset discards them. You can also have Curve back them up every 5 minutes, so they can be restored after an unexpected quit. See [Settings reference](settings.md).

## Change an existing preset

1. Load the preset by clicking it in the menu bar panel.
2. Make your changes.
3. In the editor, press ⌘S. Or select Save As Preset..., choose the existing name, then confirm that you want to replace it.

## Switch presets

Your presets are listed in the [menu bar panel](menu-bar-panel.md), in alphabetical order, with each group of scenes together, and the current one has a check mark. Click one to switch to it straight away. Curve doesn't ask first, so save any changes you want to keep before you switch. They're also listed in Curve's menu.

When Curve is the active app, for example with a plug-in window in front, the loaded preset's name is in the macOS menu bar, just after Curve. Click it and choose Show Presets to open what the menu bar icon opens, the panel or its menu, where you can switch, or Show Editor. A preset that isn't saved yet shows as Untitled. The [Transport](tools-and-playback.md#transport) window shows the name too, which is useful in a stage layout. If the preset has a Master node, both also show the master preset's name, after a dot.

You can also switch presets [from the keyboard](keyboard-shortcuts.md) or [from a MIDI controller](midi-control.md). To load a preset file directly, drag it onto the editor window.

## Start a new preset

To start again, click the menu icon at the top left of the editor window and select New Preset, or press ⌘N. Choose what the new preset starts with:

- **Blank**: Audio Input, Interface Loopback (In) and Audio Output, which aren't connected, so there's no sound until you connect them.
- **Blank, with Master**: the same, with a Master node in place of Audio Output, for a preset that sends to [the master](master.md). It's already selected if the current preset does.
- **System Sound with EQ**: Interface Loopback (In) through a Parametric EQ to Audio Output, to correct what your Mac plays for your headphones or room. Your Mac's sound goes through Curve as soon as it's created, and the EQ's window opens for you to set it. See [Headphone EQ and Correction](eq-and-autoeq.md).

Every node in the current graph is replaced. Unless it has only the nodes a new preset starts with, Curve warns you, because settings changed in a plug-in's window aren't tracked as changes. Select Save As Preset... to keep the current setup first, or Discard and Create.

## Scenes

If several presets have parts in common, you can make them scenes. For example, a guitar rig could have scenes for the clean, crunch and lead sounds of a song, with the same amp and pedals but different ones turned on, or set differently. Or the scenes of a live set could share a guitar, a piano and a synth, with a different one playing in each. Scenes share their plug-ins and connections, so you only make a change once to update them all. Each scene stays in Curve's menu like any other preset, and you switch to it the same way.

To have the same plug-ins with presets that have nothing else in common, use [the master](master.md) instead. What's in it stays in place whichever preset you switch to, and has presets of its own that you choose separately. It suits headphone or speaker correction, a recorder, or a piano you want at hand beside any of your presets. You can use both: scenes for the parts of a rig that change together, and the master for what stays the same.

Scenes that share with each other are marked in the same color in the menu bar panel, Curve's menu and the Save Preset window.

Switching to another scene is quick: Curve doesn't load its plug-ins again, but sets each one as the scene has it, including any shared setting you've changed since loading, so you get the scene as saved. If you've added or removed nodes or connections since saving, or a plug-in is missing, the scene loads in full instead.

What each scene keeps for itself:

- Its tempo and time signature. See [Tempo and transport](editor.md).
- Whether each node is bypassed or muted. A bypassed node passes its input straight through. A muted node passes on nothing, so it cuts the path it's on. See [Mute a node](editor.md).
- The settings of nodes set to Vary by Scene. Right-click a node and select Vary by Scene, and it shows a small stacked-cards badge.
- Its window layout: which plug-in windows open with it, where they are, whether each is kept on top, and how each is cropped. A node you add to a scene doesn't open with the others. See [Plug-in windows](editor.md).
- Whether its plug-in windows are locked.

Everything else is shared: the other nodes and their settings, connections, channel routing and MIDI mappings. Change a shared node in any scene, save it, and every scene gets the change. A node set to Vary by Scene still shares its channels and connections.

To make a scene:

1. Load the preset the new scene should start from.
2. For each plug-in that should be set differently in the new scene, right-click it and select Vary by Scene.
3. Make the changes for the new scene. To leave out a path, mute a node on it.
4. Select Save As Preset..., enter a new name, choose the Scene option, and click Save.

![The Save Preset window, saving a new scene of a guitar rig](images/save-preset@2x.png)

Before you save, the Save Preset window says which other scenes the save updates, and names any shared nodes whose settings will change in them. If a change is meant for this scene only, cancel, right-click the node and select Vary by Scene, then save again. Each scene then keeps its own settings for that node. It stays a scene, and the scenes still share everything else.

To change a scene, load it, make your changes, then save it under the same name. Saving over another scene it shares with replaces that scene, and it stays a scene. A node you add appears in the other scenes too, bypassed, so they sound the same until you turn it on there. A bypassed node still passes its input on, so to keep a new path silent in the other scenes, mute one of its nodes there.

To stop a scene sharing with the others, right-click it in the Save Preset window and select Convert to Standalone Preset. It keeps its current settings.

## Keys and program numbers

Each preset has a key that selects it while the panel or Curve's menu is open, and a MIDI program number. By default they follow the presets' order, so they change as you add or rename presets. To fix a preset's key, right-click it in the menu bar panel or the Save Preset window and select Key. You can also give presets keys in Settings > Preferences..., in the Keyboard tab: click Keys... next to Preset Keys. To fix its program number, select Settings > Preferences..., then the MIDI tab, and click Program Numbers.... See [Keyboard shortcuts](keyboard-shortcuts.md) and [MIDI control](midi-control.md).

## Rename or delete a preset

In the Save Preset window, right-click a preset to rename it, move it to the Trash or reveal it in Finder. A preset's key and program number go with it when you rename it.

Presets are `.filtergraph` files in `~/Library/Application Support/Curve/Presets/`, so you can also manage them in Finder.

## Share a preset

In the Save Preset window, right-click the preset to reveal it in Finder. That file is the whole preset, so you can send it to someone or post it on the [Curve Forum](https://tomderham.github.io/curve/forum/). To use someone else's, put it in `~/Library/Application Support/Curve/Presets/`. Turn the volume down before you load it, as it was made for other equipment.

A preset doesn't include third-party plug-ins, or the files it uses, such as impulse responses, NAM models, scores and backing tracks. Say which ones it needs. Whoever uses it installs the plug-ins, and chooses the files again in the plug-ins that use them.
