# Troubleshooting

## There's no sound, or some channels are muted

- If the status bar at the bottom of the editor shows a message in orange, click it. It opens what fixes it, for example the page of System Settings where you allow Curve to use the microphone or record system audio. The menu bar panel shows the same warning below its header.
- Check that the nodes are connected all the way through to Audio Output.
- If the Interface Loopback (In) node is in a preset but you aren't using it, remove it or leave its pins unconnected. See [Loopback](loopback.md).
- If you've unplugged your selected interface, Curve stays silent until it's back, rather than using another output. To use a different one, select it in Audio Settings.
- If the sound stops with a heavy preset, wait a few seconds: when macOS stops asking Curve for audio, Curve restarts the interface and says so in the status bar. If it happens again, bypass some plug-ins, or choose a larger buffer in Audio Settings.
- Check that no node is bypassed or muted, and that the right channels are enabled in [Audio Settings](audio-settings.md).

## Curve Help says the content is unavailable

Curve Help only opens when Curve is in your Applications folder. Move it there and try again.

## I can't find Curve after opening it

Curve runs in the menu bar and normally opens no windows. Click its menu bar icon, then click Show Editor at the bottom of the panel. By default Curve is in the Dock only while the editor or a plug-in window is open. To keep it there, select Settings > Preferences... and set Show Dock Icon to Always.

## Clicking Curve's menu bar icon takes me to another Space

With Show Dock Icon set to Never, Curve has no menu bar of its own, so when it's the active app the menu bar still belongs to the app you used before. Clicking the menu bar makes that app active again, and if "When switching to an application, switch to a Space with open windows for the application" is on in System Settings > Desktop & Dock, macOS goes to that app's Space. Set Show Dock Icon to While a Window Is Open or Always in Settings > Preferences....

## My changes to a preset are gone

Curve doesn't save changes to the preset automatically. Use Save As Preset... and replace the existing preset. Curve keeps unsaved changes when it quits, but loading another preset discards them. See [Presets](presets.md).

## A plug-in is missing from the menu

Select Settings > Plug-in Manager and click Scan for New Plug-ins. See [Getting started](getting-started.md).

If it's shown in red at the bottom of the Plug-in Manager list, with Scan failed as its category, the plug-in crashed or took more than 30 seconds to load, and scans now skip it. Right-click it and select Retry Scan, or select Remove from List to clear it. To retry every plug-in that failed, click More... and select Retry Failed Plug-ins.

## A plug-in has the wrong number of pins

Right-click its node and select Configure Audio I/O.

## The sample rate keeps changing

Another app may be changing the hardware's sample rate. To make Curve force it back, turn on Always enforce sample rate in [Audio Settings](audio-settings.md).

## The status bar says Released while idle

Release audio interface when idle is on, and Curve has let the interface go because nothing was playing. It takes the interface back when sound starts. See [Audio settings and devices](audio-settings.md).

## A plug-in stays on when it's bypassed

Some plug-ins have a bypass of their own, which the bypass button on their node uses, but don't act on it. The button then shows the plug-in as bypassed while it goes on processing. Right-click the node and select Use Curve's Bypass: Curve then bypasses the plug-in itself. See [Node menu](editor.md).

## The audio crackles with a heavy preset

Right-click the editor's background and select Show Processing Load, to see which plug-ins take the most. Check that Multi-Core Processing is set to Automatic in Preferences. It spreads plug-ins on separate branches across cores, but plug-ins one after another in a chain still take turns on one core, so a long chain of heavy plug-ins can still be too much. A larger buffer size in [Audio settings](audio-settings.md) gives each plug-in more time, at the cost of latency. See [See how much each node takes](editor.md).

## A plug-in crackles or crashes only with Multi-Core Processing

A few older plug-ins don't work when two copies of them run at the same time. Right-click the plug-in's node and select Exclude from Multi-Core Processing, which keeps every copy of it on one core. If that doesn't help, set Multi-Core Processing to Off in Preferences.

## I can't tell what's causing clicks, dropouts or latency

In Preferences, turn on Record audio diagnostics for 24 hours, then use Curve until the problem happens, and note the time. Click Show Log in Finder to see the log. It lists each block Curve didn't finish in time and the plug-ins that took longest, each time macOS called Curve late, each time the [loopback](loopback.md) ran dry, the latency of the interface and of each plug-in, and how the work was spread across cores. If nothing is listed at that time, Curve kept up, so check the plug-ins themselves, the interface and its cables, and other apps.

The log stays on your Mac unless you send it to someone. It names your audio devices, presets and plug-ins, but contains no audio. If you report a problem, attach the log and say when the problem happened.

## A plug-in doesn't turn off with Bypass Effects

Bypass Effects only bypasses effects. Audio sources, such as instruments, the Player and the Looper, and Meters keep running, as bypassing them would only make them go silent. To turn one off, use its own switch.

## AirPods won't switch automatically

Check whether anything is connected to an Audio Input node in your preset. macOS doesn't switch AirPods while Curve has an audio input open, so disconnect it if you don't need it. To hear what your Mac plays, use the Interface Loopback (In) node instead. If you need Audio Input with a virtual device such as BlackHole, select Settings > Preferences... and turn on Release audio interface when idle. See [Audio settings and devices](audio-settings.md).

## The volume keys don't change Curve's volume

- Check that Volume Keys, in the Keyboard tab of Settings > Preferences..., isn't set to Off.
- If the Keyboard tab shows Allow Accessibility Access..., click it and turn on Curve in Accessibility. If Curve is already on there, turn it off and on again.
- With When macOS Can't Control the Interface's Volume, macOS keeps the keys if it can set the volume of the channels Curve plays through, or if macOS's output isn't Curve's output interface. Turn on Force macOS system output to this interface in Audio Settings, or select Always. See [Keyboard shortcuts](keyboard-shortcuts.md).
- With Control Interface Loopback Volume, Curve takes the keys only if the preset has a connected Interface Loopback (In) node. See [Loopback](loopback.md).

## Curve doesn't respond to my MIDI controller

Check that the controller is enabled under MIDI inputs in Audio Settings, and that the mapping was saved with the preset. See [MIDI control](midi-control.md).

## Nothing here helps

Ask on the [Curve Forum](https://tomderham.github.io/curve/forum/). It's also in the Settings menu, as Curve Forum. Say what happened, which versions of Curve and macOS you have, and which audio interface and plug-ins you use. Anyone can read the forum. To post, you need a free account.
