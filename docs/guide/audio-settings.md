# Audio settings and devices

Select Settings > Audio Settings... to choose your audio and MIDI devices.

## Choose interfaces and channels

Select an output interface, and an input interface if your preset uses one. Then enable the channels you want. They appear as gray pins on the Audio Input and Audio Output nodes.

If you're using Curve's [Interface Loopback (In) node](loopback.md), you don't need an input interface.

Curve opens the input interface only while something is connected to an Audio Input node in your preset. The sound may stop briefly as the input opens, and again as it closes a few seconds after you disconnect it. The input doesn't open or close during a recording.

Curve remembers the sample rate, buffer size and enabled output channels for each output interface, and restores them when you switch back to it.

A preset's connections to channels the interface doesn't have, or that you've turned off, are kept, and are silent until the channels are there again. Turning all inputs off, for example, silences what the Audio Input node fed, and turning them back on restores it.

## Follow macOS's output

Turn on **Use output interface selected in macOS** to let macOS choose Curve's output. When you choose an output in System Settings, Control Center or the menu bar, Curve moves its processing to it within about a second. If your preset uses the loopback, other apps are muted until the move is done. If that interface is disconnected, Curve moves to the output macOS uses next. Curve's Output menu is grayed out when this is on.

Your preset's connections to outputs the new interface doesn't have are kept, but they're silent until you switch back to an interface that has them. Correction made for one interface, such as EQ for particular headphones, is applied to whatever macOS switches to.

When it's on, you can select **Default Presets for each output interface...** to choose a preset for each interface. When macOS switches to an interface, Curve loads its default preset. Interfaces set to None keep the preset that's loaded. Turn on **Also load at launch** to load the default preset of the interface macOS is using when Curve starts, instead of the preset used last. If a default preset can't be found, Curve keeps the current preset and says so in the editor's status bar.

## Keep macOS on Curve's interface

**Force macOS system output to this interface** is on by default. It keeps macOS's system output set to Curve's output interface, so that the [Interface Loopback (In) node](loopback.md) receives all system audio. Turn it off if you want to choose the system output yourself. It's grayed out when Use output interface selected in macOS is on, because macOS's output is then always Curve's.

Select **Apps Excluded from Loopback...** to choose apps that play straight to the output interface instead of through the loopback. See [Loopback and system audio](loopback.md).

## Sample rate and buffer size

Select the sample rate and buffer size here. A smaller buffer means lower latency, but it puts more load on your Mac and can cause dropouts.

**Always enforce sample rate** is off by default. When it's off, Curve adapts if the audio interface or another app changes the hardware's sample rate. When it's on, Curve forces the rate back to the one you chose.

## MIDI devices

Enable the MIDI inputs and output you want to use. Use a MIDI Input or MIDI Output node to connect them to plug-ins. A controller used for [MIDI control](midi-control.md) needs to be enabled here.

## When devices change

Curve handles common device changes for you:

- It stays on the interface you selected, unless Use output interface selected in macOS is on. If that interface is disconnected, Curve goes silent rather than falling back to another output, such as your Mac's speakers.
- It reconnects and restores audio when the interface comes back.
- It restarts audio after your Mac wakes from sleep.

## AirPods and automatic switching

AirPods can switch automatically between your Mac and your other devices while Curve plays, as long as nothing is connected to an Audio Input node in your preset. macOS doesn't switch them while an app has both an audio input and an output open. The Interface Loopback (In) node doesn't prevent switching.

If your preset uses Audio Input with a virtual device such as BlackHole, AirPods can switch only while Curve has released the interface. To allow that, select Settings > Preferences... and turn on Release audio interface when idle.

Curve then releases the interface after 5 seconds of silence, and reopens it when another app starts using it. When it's released, the menu bar panel and the editor's status bar say Released while idle. This only happens if Curve can reliably wake again, so the interface isn't released in these cases:

- A physical microphone or line input is connected through the Audio Input node in your preset. Virtual devices such as BlackHole are fine.
- Another app is using the device.
- Curve is busy, for example recording.
