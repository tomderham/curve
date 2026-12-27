# The master

The master is a second graph that runs after your preset. It has presets of its own, which you choose separately from your presets. Use it for anything you want to keep as you switch presets, or to switch without changing the preset, instead of adding it to every preset. For example:

- **Headphone or speaker correction, or a limiter:** have a master preset for your headphones and another for your studio speakers, and choose either one with your guitar, piano or backing track presets.
- **Tools you always want at hand:** an Audio Recorder that records whatever you play, or a Meter.
- **An instrument beside your preset:** a master preset with a piano in it lets you play the piano for a moment without touching the preset that has your guitar rig.
- **Your Mac's own sound:** an [Interface Loopback (In)](loopback.md) node in the master brings in what other apps play, whichever preset you're using.

Choose any preset with any master preset. Switching between presets that send to the master doesn't reload its plug-ins, and it keeps playing through the switch.

## How it works

- A preset sends to the master through a **Master** node. Connect whatever you want processed by the master to it, as you would to Audio Output.
- In the master, the **From Preset** node gives out what the preset sent. A new master preset starts with From Preset connected to Audio Output.
- The master sends to your interface through its own Audio Output, so it decides which outputs get which correction. For example, it can take a stereo mix from the preset and send it to your headphones on outputs 1–2 with one EQ, and to your speakers on outputs 3–4 with another.
- A preset without a Master node doesn't use the master at all: it plays exactly as before, and the master uses no processing power.
- A preset can also send to Audio Output directly, alongside the Master node. For example, a click track can go straight to a cue output, without the master's correction. Curve delays it by the master's latency, so the two stay in time.

## Send a preset to the master

1. In the editor, right-click the graph and select Master. A preset can have one.
2. Connect what you want to send. Usually that's what was connected to Audio Output.
3. Save the preset.

To change a preset that's already connected to Audio Output, right-click Audio Output and select Send to Master Instead. Master takes its place, with its connections. Connections to outputs the master's bus doesn't have stay on Audio Output. Send to Audio Output Instead, in the Master node's menu, changes it back.

The Master node shows which master preset is loaded, for example Master: Headphones.

![A guitar rig in the editor, sent to the master by its Master node](images/editor@2x.png)

## Edit the master

Double-click the Master node, or right-click it and select Show Master. The editor shows the master's graph instead of the preset's, with Master and the master preset's name at the top. Add plug-ins and connect them as you would in a preset. To add headphone correction, right-click the graph and select Parametric EQ (import from AutoEQ...). See [Headphone EQ and Correction](eq-and-autoeq.md).

To go back to the preset, click Preset at the top left, or press Esc.

If the preset you're on has no Master node, you can still edit the master, but you won't hear it. The master's menu says so.

## Master presets

In the master's editor, click the menu icon at the top left for:

- **New Master Preset**: starts again from From Preset connected to Audio Output.
- **Save** and **Save Master Preset As...**: master presets are saved in a Master folder inside your presets folder, so they're kept apart from your presets. Save As opens the Save Master Preset window, which lists your master presets. Right-click one there to rename it or move it to the Trash. In the master's editor, ⌘S saves, ⇧⌘S saves as, and ⌘N starts a new master preset.
- **Master Presets**: your master presets. Select one to switch to it. The master fades out and in again around the switch. Select the current one again to go back to it as saved, discarding your changes.
- **Show Master Presets in Finder**.
- **Bus from Presets**: how many channels the Master node and From Preset have. It's the same for every preset, stereo by default. Changing it removes connections to channels that no longer exist.

Curve remembers the master preset you chose last, and loads it when it's needed. When you switch to a preset without a Master node, the master's plug-ins are unloaded, so a heavy master, such as one with an instrument, doesn't use memory while nothing plays through it. Unsaved changes to the master are discarded, as they are for a preset when you switch to another. Switching between presets that both have a Master node keeps the master as it is.

## Switch master presets

If the current preset has a Master node, the [menu bar panel](menu-bar-panel.md) shows a Master column beside your presets. Click a master preset to switch to it. The column isn't shown for a preset without a Master node.

You can also step through master presets from a MIDI controller. See [MIDI control](midi-control.md).

## Things to know

- The master follows the preset's tempo and transport. It doesn't have its own.
- MIDI from your controllers reaches the master's MIDI input as well as the preset's.
- MIDI Learn works on the master's nodes too, for example to put a knob on the gain of your speaker correction. Those mappings are saved with the master preset, so they work with every preset that sends to it, and MIDI Mappings... lists them under a Master heading. A control mapped in both the preset and the master changes both. The tempo, Tap and Start/Stop belong to the preset, even when you click them in a Transport window in the master.
- Show/Hide Plug-in Windows and Restore Window Layout in the menu bar act on the preset's windows, not the master's.
- The master has a window layout of its own: open its plug-in windows, then choose Save Window Layout in the master's editor. Its windows open when you choose the master preset, and when you switch to a preset with a Master node from one without. They close when you switch to a preset without a Master node.
- The master's plug-in windows have a lock of their own, saved with the master preset: click the lock in the master's editor. Locked, they have a backdrop of their own, and the part of the display they take up is kept for them: the preset's windows line up with its edge, and new ones and Arrange Plug-in Windows use the space beside it, if there's room. Window layouts you've already saved stay where they are.
- A master preset has no Audio Input node: bring that sound in through the preset.
- A master preset can have an [Interface Loopback (In)](loopback.md) node, from Audio I/O in the right-click menu. For example, it can send what your Mac plays straight to your speaker correction, and you can use presets for instruments. It works only if the preset has a Master node: with other presets, your Mac's audio goes straight to the interface, without the correction, unless the preset has a connected Interface Loopback (In) node of its own. If the preset has a connected Interface Loopback (In) node too, both are heard, so the sound is doubled if both reach the same outputs.
- Master presets have no scenes.
- Unsaved changes to the master are kept when Curve quits, and backed up, along with the preset's (see [Settings reference](settings.md)). Loading another master preset discards them.
