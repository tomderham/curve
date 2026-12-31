# The editor

The editor shows your preset as a graph of nodes. Audio flows from each node's outputs, at the bottom of the node, to the inputs of the next node, at the top of the node. To open it, click Show Editor in the [menu bar panel](menu-bar-panel.md). To close it, click its close button or Hide Editor. Audio keeps running either way.

The status bar at the bottom of the editor gives hints, and describes whatever is under the pointer. For a plug-in, that includes its manufacturer and format, such as AudioUnit or VST3. At the left, it shows the output interface, sample rate, buffer size and plug-in latency, and says when Mono, Dim, Mute or Bypass Effects is on, or when Curve has released the interface while nothing is playing. If something keeps Curve from hearing what it should, it says so there in orange instead: for example, no audio interface, or macOS not allowing Curve the microphone or to record system audio. Click it to open what fixes it: Audio Settings, or the page of System Settings to allow Curve. The Audio Input or Interface Loopback (In) node it affects is outlined in orange, and pointing at the node says why.

## Add a node

Click the + at the top left of the editor, or right-click the editor background and select Search Plug-ins..., to search for a plug-in by name. Type part of its name, or of its manufacturer or group, such as reverb or Effects. Click a plug-in in the list, or press Return to add the one selected. Up and Down move through the list, and Esc closes it. From the +, the node is placed in a free space in the graph; from the right-click menu, where you clicked.

Or right-click the editor background, then select from:

- **Audio I/O:** audio input, audio output and Interface Loopback (In) nodes.
- **MIDI I/O:** MIDI input and output nodes.
- **Curve Plug-ins:** [Curve's built-in plug-ins](curve-plugins.md).
- **Your scanned plug-ins:** listed below those menus, organized by manufacturer.

You can also drag a plug-in file, or an [EQ file](eq-and-autoeq.md), onto the editor window.

## Tools

Curve's tools, the Transport, Score Viewer and Music Remote, have no audio, so they aren't nodes to connect. The preset's tools are shown as chips in a strip below the top bar. Double-click one, or click its window button, to open its window, and click the button again to close it. Right-click it for its menu. See [Curve Plug-ins](curve-plugins.md).

## Connect nodes

Drag from a pin on one node to a pin on another. Audio pins are gray and MIDI pins are amber. You can build any chain you like.

To split a sound, connect one output to several inputs: each gets the same sound. To mix sounds, connect several outputs to the same input: they're added together. The graph lines up a node's inputs in time, delaying the earlier paths to make up for any plug-in's latency, so parallel paths stay in time when they meet. What you play live, from Audio Input or on a MIDI instrument, doesn't wait for the latency of other sounds, such as a backing track through Pitch, so it isn't delayed by it. Curve then shows two plug-in latencies: your live sound's, and the longest of any other sound. Point at a plug-in to see the latency it adds, and the total at that point in its chain. Point at an Audio Output to see how late the sound that reaches it is. Sounds sent to separate Audio Output nodes aren't lined up with each other. To have it wait, right-click the plug-in with the latency and select Delay Live Sound to Match. To control a mix with one fader and a mute, or to wire many sources to many destinations through one point, connect them all to a [Gain](curve-plugins.md) node and connect its output on. At 0 dB it passes the mix unchanged.

A stereo input with only one of its pins connected plays that sound on both sides in the NAM Loader, IR Loader, Reverb, Digital Delay, Granular, Rotary, Resonator and Widener, so one wire is enough for a guitar. Connect the other pin too for stereo. Other plug-ins play it only on its own side.

Consecutive channels running between the same two nodes, such as a stereo pair, are drawn as one thicker line that forks out to each pin. The channels stay separate, nothing is mixed down. Drag the line to reconnect one channel at a time.

## Arrange nodes

Drag a node to move it. Nodes snap to a grid, so aligned nodes get straight wires. Hold Option while dragging to place a node freely. Dragging it again without Option puts it back on the grid.

To make room in a chain, for example for a new node, hold Shift while dragging a node: the nodes it feeds move with it, so the rest of the chain keeps its spacing. Whichever way the chain runs, only nodes fed by their main inputs come along. A node the chain feeds by a sidechain input, and what comes after it, stays put.

To arrange the whole graph by signal flow, right-click the background and select Tidy Up Layout. If the graph needs more room, the window grows to fit, up to the size of your screen. Undo Tidy Up then restores your layout and window size, until you next move a node.

## See how much each node takes

Right-click the background and select Show Processing Load. Each node then shows how much of the audio interface's buffer time it takes to process, as a figure and a bar along its bottom edge. Green is under a quarter, orange under a half, and red more. The status bar shows the preset's load, the load of its longest chain, which is the least the preset can take, and how many cores it's on. While you're editing the master, it shows the master's instead. Select Show Processing Load again to hide it.

If the audio crackles with a heavy preset, this shows which plug-ins to look at. With Multi-Core Processing on, plug-ins on separate branches share the work across cores, so a preset can take more than one core's worth, as long as no single chain takes more than one. See [Settings](settings.md).

If plug-ins make the audio drop out several times within a few seconds, the status bar says which one takes the most time. For the Guitar Amp, Bass Amp, Drive and Saturation, you can click **Set Oversampling to Low** there. For others, choose a larger buffer in Audio Settings, or bypass the plug-in.

## Bypass a node

Click the power button on the node. Click it again to re-enable the node. You can also right-click the node and select Bypass.

A bypassed node passes its input straight through, fading over 15 ms so it doesn't click. A plug-in with a bypass of its own is bypassed with that instead. If such a plug-in stays on when bypassed, right-click its node and select Use Curve's Bypass.

## Mute a node

Right-click the node and select Mute. A muted node passes on nothing and isn't processed, so it cuts the path it's on, where a bypassed node passes its input straight through. It's dimmed, with a dashed outline and red crosses on its outputs. To unmute it, click its power button, or select Mute again. In [scenes](presets.md), each scene has its own.

## Top bar

Across the top of the editor are:

- **Curve's menu**, at the left.
- **The lock**, which locks the preset's plug-in windows. See Plug-in windows, below.
- **The tempo and transport**, below.
- **Mono, Dim, Mute and the volume**, at the right, as in the panel's Output section. See [The menu bar panel](menu-bar-panel.md).

## Tempo and transport

The tempo and transport controls in the editor's top bar set the tempo that tempo-synced plug-ins follow, such as delays, and start and stop the transport for plug-ins that play along with the host, such as drum machines.

- To set the tempo, click it and type a value, or click Tap in time at least twice.
- To set the time signature, click it, beside the tempo, and choose one, from 2/2 to 15/8. It's 4/4 unless you choose another.
- Click the play button to start the transport from the beginning of bar 1, and click it again to stop it.

The tempo and time signature are saved with the preset, and in [scenes](presets.md) each scene has its own. Plug-ins that follow the host's bars use the time signature, and the Looper and the Metronome count their beats in it. The transport isn't saved, and is stopped when Curve starts.

## Open a plug-in's window

Double-click the node, or click the window button on it. The button is blue when the window is open: click it again to close the window.

Which windows open when the preset loads, even with the editor closed, and where, is the preset's window layout. See Window layouts, below.

## Plug-in windows

A preset's plug-in windows come to the front together when it loads or switches scene.

- **Hide and show them together:** click Hide Plug-in Windows in the [menu bar panel](menu-bar-panel.md), or use the Plug-in Windows Shortcut ([Keyboard shortcuts](keyboard-shortcuts.md)) or a [MIDI control](midi-control.md).
- **Arrange them:** click the window layout button, beside the lock in the editor's top bar, and select Arrange Plug-in Windows to tidy them into rows on their display.
- **Line them up:** drop a window within a few points of lining up and it snaps into line: flush against the window beside, above or below it, in line with its edges, or against the display's edges or just below the menu bar. Resize a window and the edges you dragged snap into line the same way, if the plug-in can be that size. Windows line up with their title bars, which locked windows keep to show their names, so a layout looks the same once it's locked. If locked windows' title bars are set to show nothing, windows line up by their contents instead, so a layout is flush once it's locked, and you can tuck a window's title bar under the window above it.
- **Keep one on top:** right-click its node and select Keep Plug-in Window on Top. It stays above other apps' windows. This is part of the window layout.
- **Crop one:** to show only part of a plug-in, for example to leave out its preset browser on stage, right-click its node and select Crop Plug-in Window. Drag the window's edges in to crop the plug-in, which stays where it is, or out to show more of it. While you crop, the editor has a colored border and the node is outlined, as in MIDI Learn. To finish, press Esc in the editor or select Done Cropping Plug-in Window. The plug-in itself doesn't change. To change the crop later, select Change Plug-in Window Crop. To undo it, select Remove Plug-in Window Crop. The crop is part of the window layout, as the window's place is. A plug-in that can be resized still can be, with the same amount cropped. Locked windows can't be cropped: unlock them first.
- **Show only the controls you choose:** some plug-ins' windows are too large to play live beside others, such as amp simulators. Right-click the node and select Plug-in Window Shows, then Custom Controls. The window then shows just a few controls, as Curve's own knobs, switches and lists, beside a footswitch that bypasses the plug-in.
  - **Choose the controls:** Curve picks a few to start with, such as levels, tone controls or an instrument's macros. To change them, click the + after the controls, or right-click the window and select Choose Controls..., then tick up to eight. Search the list by name.
  - **Reorder or rename them:** right-click a control and select Move Left or Move Right. To show it by another name, type that in the Name Shown column of the list; leave it empty for the control's own name.
  - **Step through presets:** a plug-in's controls for its next and previous presets, if it has them, show as buttons. If it has programs, such as an instrument's sounds, a program selector can show them. It shows by default for instruments and for plug-ins whose programs have names of their own. To show or hide it, tick Program selector in the list of controls, or select Show Program Selector from the window's right-click menu.
  - **Use a MIDI controller:** turn on [MIDI Learn](midi-control.md), move a knob in the window, then move the control on your controller. The footswitch picks the node's bypass.
  - **See the plug-in's own window:** click the window's green title-bar button, or select Show Native UI from its right-click menu. Click the green button again to go back. To go back to the plug-in's own window for good, select Native UI under Plug-in Window Shows.
  - The controls you choose are part of the window layout, and the window always opens with them. A window that shows Custom Controls can't be cropped.
- **Lock them:** click the lock in the editor's top bar, or select Lock Plug-in Windows for This Preset from the panel's gear menu. Locked windows can't be moved or resized from their edges, though a plug-in can still resize itself, and their title bars show only each window's name, without the buttons. The name is the node's, if you've renamed it, and otherwise the plug-in's, or for Curve's own effects, the model, such as Rodent or Optical Filter. Set the title bars to show nothing, and only the plug-ins show. The lock is saved with the preset, and in [scenes](presets.md) each scene has its own. Click the lock again to unlock them. Windows you've moved to another Space stay there when you lock them, and their backdrop appears when you go to that Space. If the windows differ from the preset's layout when you lock them, Curve offers to save the layout. Save Layout Only saves the windows and the lock, and none of your other changes. If you choose Don't Save, Curve won't ask again until you next load the preset.
- **Add one while they're locked:** the window of a plug-in you've just added, or have never opened, opens unlocked, so you can move, resize or crop it while the others stay locked. The lock has a dot until you click it to lock the new window too, where it is. In the panel's gear menu, select Lock New Plug-in Windows Too. If you replace a plug-in, the new one's window is locked where the old one's was.

In the General tab of Preferences you can choose what locked windows' title bars show, whether they show a backdrop behind them that covers the desktop, and whether plug-in windows show on all Spaces. See [Settings reference](settings.md).

## Window layouts

A preset's window layout is which plug-in windows open when it loads, and for each one its place, size and display, whether it's kept on top, its crop, and what it shows. In [scenes](presets.md), each scene has its own.

Opening, closing, moving or cropping windows doesn't change the preset. To keep the windows as they are now:

- **Save only the layout:** click the window layout button, beside the lock in the editor's top bar, and select Save Window Layout to, followed by the preset's name. This saves the windows straight to the preset and nothing else, so any other changes stay unsaved. A preset you haven't saved yet has no layout, so save it first. Curve asks before it saves the layout.
- **Save it with the preset:** the Save Preset window has a Save window layout option. It's on when you save a new preset or scene, or save under another name, and off when you save over the current preset, which then keeps the layout it has. With ⌘S, Curve asks whether to save the layout too if the windows differ from it.

When the windows differ from the preset's layout, the window layout button shows a blue dot.

To put the windows back as the layout has them, select Restore Window Layout from the window layout button, Curve's menu or the menu bar panel's gear menu, or use the Window Layout Shortcut ([Keyboard shortcuts](keyboard-shortcuts.md)) or a [MIDI control](midi-control.md). It opens the layout's windows, moves them back, and closes any others. Nothing else changes, including changes you haven't saved.

Loading a preset closes the previous preset's windows and opens its layout. Switching scenes moves the windows to where the new scene has them.

Presets saved with earlier versions of Curve open the same windows as before: those that were set to open with the preset.

## Node menu

Right-click a node for these options:

| Item | What it does |
|---|---|
| Bypass | Turns bypass on or off. Not shown for I/O nodes and meters. |
| Mute | Mutes or unmutes the node. A muted node passes on nothing. See above. For a node that passes nothing on, such as a Meter, it's Turn Off. |
| Replace With | Puts another plug-in in the node's place, keeping its connections. Not shown for input, output and master nodes, or for tools. |
| Send to Master Instead, Send to Audio Output Instead | Shown on a preset's Audio Output and Master nodes. Puts the other in the node's place, with its connections. See [The master](master.md). |
| Delete This Node | Removes the node. |
| Disconnect All Pins | Removes all of the node's connections. |
| Rename This Node | Changes the name shown on the node. |
| Clear MIDI Mappings | Removes the node's MIDI mappings. Shown only if it has some. |
| Vary by Scene | Gives each [scene](presets.md) its own settings for the node. |
| Keep Plug-in Window on Top | Keeps the plug-in's window above other apps' windows. Part of the window layout. |
| Crop Plug-in Window | Shows only part of the plug-in's window. Drag its edges in, then select Done Cropping Plug-in Window. Once it's cropped, this is Change Plug-in Window Crop. See above. |
| Remove Plug-in Window Crop | Removes the crop. Shown only if the window is cropped. |
| Plug-in Window Shows | Sets what the plug-in's window shows. For Curve's own plug-ins with a footswitch: Native UI, Live Controls, Custom Controls (the ones you choose) or Footswitch Only; see [Curve's own plug-ins](curve-plugins.md). For other plug-ins: Native UI, the plug-in's own window, or Custom Controls, only the controls you play live, with a footswitch; see above. For the Parametric EQ, EQ Graph takes the place of Custom Controls; see [Headphone EQ and Correction](eq-and-autoeq.md). |
| Show in Menu Bar Panel | Lists the plug-in in the [menu bar panel](menu-bar-panel.md). On by default, and off for plug-ins in the master. |
| Import EQ from AutoEQ... | Shown on Parametric EQ nodes. See [Headphone EQ and Correction](eq-and-autoeq.md). |
| Import EQ from file... | Shown on Parametric EQ nodes. See [Headphone EQ and Correction](eq-and-autoeq.md). |
| Configure Audio I/O | Changes a plug-in's channel layouts, and turns off or hides its pins. See below. |
| Exclude from Multi-Core Processing | Shown for plug-ins. Keeps the plug-in off the other cores that Multi-Core Processing uses, for a plug-in that crackles or crashes only when it's on. It applies to every instance of the plug-in, and doesn't make anything faster. See [Settings](settings.md). |
| Use Curve's Bypass | Shown for plug-ins that have a bypass of their own, which the bypass button uses. Some plug-ins don't act on theirs: turn this on, and Curve bypasses the plug-in itself, passing its input straight through. When Curve bypasses it, a plug-in with latency doesn't delay the sound, and other paths don't wait for it, so their timing shifts as you switch it. Turn this on too if a bypassed plug-in's sound is no longer late but Curve still counts its latency. |
| Delay Live Sound to Match | Shown for plug-ins with latency that what you play live doesn't go through. Delays your live sound to line up with this plug-in's where the two meet. Off by default. |
| Apps Excluded from Loopback... | Shown on Interface Loopback (In) nodes. Chooses apps that play straight to the output interface instead. See [Loopback and system audio](loopback.md). |
| Audio Settings... | Shown on audio input and output nodes. Opens Audio Settings. |
| Save Plug-in State | Saves the plug-in's settings to a file. |
| Load Plug-in State | Loads the plug-in's settings from a file. |

## Configure a plug-in's inputs and outputs

Right-click a plug-in's node and select Configure Audio I/O. A plug-in's pins come in buses, such as a main stereo input and a sidechain input. Select a bus by its number, then use:

- **Channel Layout:** sets how many channels the bus has. Layouts with more than two channels are grouped by channel count. A surround or ambisonic plug-in can treat two layouts with the same number of channels differently, so choose the one that matches your audio.
- **Enabled:** turns the bus off, which removes its pins. It's grayed out if the plug-in can't run without the bus.
- **Shown:** hides the bus's pins from the graph, but the bus keeps running. Use it to tidy away a bus you don't use that can't be turned off. Hiding a bus removes its connections, and a hidden input receives silence. Shown is grayed out when the bus is off.

A plug-in with several outputs, such as a multi-output instrument, starts with only its main output on, as in most DAWs. Turn the others on here. If a plug-in can't turn them off, they're hidden instead. Inputs, such as a sidechain, all start on.

If the plug-in has a MIDI pin, MIDI Port has its own Shown setting. A side with only MIDI, such as an instrument's input, has just that setting.

Changing a layout or turning a bus on or off disconnects all of the node's pins. The settings are saved with the preset. When you point at a node with hidden pins, the status bar says so.
