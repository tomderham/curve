# Settings reference

The Settings menu is the gear at the top right of the [menu bar panel](menu-bar-panel.md), and the Settings submenu of Curve's menu, at the top left of the editor.

| Item | What it does |
|---|---|
| Audio Settings... | Choose audio and MIDI devices. See [Audio settings and devices](audio-settings.md). |
| Plug-in Manager | Scan for and manage plug-ins. See [Getting started](getting-started.md). |
| Preferences... | Opens the Preferences window, below. |
| Restore Window Layout | In the panel's menu. Puts the preset's plug-in windows back as its layout has them. See [Window layouts](editor.md). |
| Lock Plug-in Windows for This Preset | In the panel's menu. Locks the preset's plug-in windows in place. See [Plug-in windows](editor.md). |
| Curve Help | Opens this guide. |
| Curve Forum | Opens the Curve Forum in your browser, to ask for help, share presets and suggest ideas. |
| About Curve | Shows version and license details. |
| Quit Curve | Quits Curve and stops its audio processing. |

## Preferences

The Preferences window has five tabs. It can stay open while you use Curve.

### General

| Item | What it does | Default |
|---|---|---|
| Open at Login | Starts Curve when you log in. | |
| Prevent macOS from automatically sleeping | Stops your Mac idle sleeping while Curve's audio is running. | Off |
| Release audio interface when idle | Releases the interface after 5 seconds of silence, so that AirPods can switch automatically even if your preset uses a virtual audio input. See [Audio settings](audio-settings.md). | Off |
| Protect against sudden loud output | Right after the audio is interrupted, holds Curve's output to about as loud as it was before, and mutes it for a moment if it stays much louder, as feedback would. It can't catch everything at once, so keep the volume sensible, above all on headphones. | On |
| Show plug-in windows on all Spaces | Shows plug-in windows on every Space, rather than only the one they're on. | Off |
| Show Dock Icon | Never, While a Window Is Open, or Always. While a Window Is Open covers the editor and plug-in windows, including hidden ones. With a Dock icon, Curve is also in the Command-Tab switcher, and clicking the icon brings its plug-in windows to the front, showing them if they're hidden, and the editor if it's open. If no window is open, it opens the editor. Right-click the icon for the editor and plug-in window buttons at the bottom of the menu bar panel. | While a Window Is Open |
| Multi-Core Processing | Automatic or Off. When a preset is heavy, Automatic processes plug-ins on separate branches at the same time, on other cores: instruments with effects of their own, for example. Plug-ins one after another in a chain still take turns on one core. Off processes everything on one core. See [See how much each node takes](editor.md). | Automatic |
| When a preset's plug-in windows are locked: Title bars show | Only the Name: each locked window's title bar shows its name, without the buttons, so the windows stay as they were arranged. Nothing: locked plug-in windows show only the plug-in. See [Plug-in windows](editor.md). | Only the Name |
| When a preset's plug-in windows are locked: Show a backdrop behind them | Covers the desktop behind locked plug-in windows. | On |
| Unsaved changes to current preset: Save when Curve quits and restore on re-open | Keeps changes to the loaded preset that haven't been saved, plug-in settings included, and restores them the next time Curve opens. The preset file isn't changed unless you save it, and the changes are discarded if another preset is loaded. Curve asks before restoring if it didn't shut down cleanly, if it was asked to open another preset, or if the interface in use has a different default preset. | On |
| Unsaved changes to current preset: Save backup every 5 minutes and restore on re-open after unexpected quit | Also saves them while Curve runs, so they can be restored after a crash. A few plug-ins hold up their audio briefly while their settings are saved. | Off |
| Auto-Check for App Updates | Checks for new versions automatically. | On |
| Check for Updates... | Checks for a new version now. | |
| Record audio diagnostics for 24 hours | Logs how the audio is running, to help find what's behind clicks, dropouts or latency. Turns itself off after 24 hours. Show Log in Finder shows the file. See [Troubleshooting](troubleshooting.md). | Off |

### Menu Bar

| Item | What it does | Default |
|---|---|---|
| Use legacy menu | Clicking the menu bar icon opens Curve's menu instead of the panel. | Off |
| Menu Bar Panel Shows | Which sections the panel shows: Tools, Plug-ins, Output controls, Output volume, Output level meter, and Tempo and transport. | All except Tools, and Tempo and transport |
| Panel Background | Frosted (same as macOS menus), Liquid Glass, which follows the Liquid Glass setting in System Settings > Appearance, or Solid. | Frosted |
| Panel Appearance | Follow System, Light or Dark. | Follow System |

See [The menu bar panel](menu-bar-panel.md).

### Files

| Item | What it does | Default |
|---|---|---|
| Recordings | Where the Audio Recorder saves recordings, and the Looper first offers to save loops. | Desktop |
| Scores | Where the Score Viewer looks first when you open a score. | Documents |
| Backing Tracks | Where the Player looks first when you add tracks. | Music |
| Impulse Responses | Where the IR Loader looks first when you open an IR, and the IRs it steps through before one is open. | Documents |
| NAM Models | Where the NAM Loader looks first when you open a model, and the models it steps through before one is open. | Documents |

Click Choose... to pick a folder. If a chosen folder is no longer there, Curve uses the default. See [Curve Plug-ins](curve-plugins.md).

### Keyboard

| Item | What it does | Default |
|---|---|---|
| Volume Keys | Lets the keyboard's volume keys set Curve's output volume, or only the Interface Loopback (In) volume, for interfaces without a volume control of their own. See [Keyboard shortcuts](keyboard-shortcuts.md). | Off |
| Show Volume Overlay | Shows Curve's volume under the Sound icon in the menu bar when the volume keys change it. | On |
| Global Menu Shortcut | Sets a key combination that opens the menu bar panel from anywhere. See [Keyboard shortcuts](keyboard-shortcuts.md). | Off |
| Plug-in Windows Shortcut | Sets a key combination that shows or hides the preset's plug-in windows from anywhere. | Off |
| Window Layout Shortcut | Sets a key combination that puts the preset's plug-in windows back as its window layout has them, from anywhere. | Off |
| Preset Keys | Click Keys... to see the key that selects each preset while the panel or Curve's menu is open, and give presets keys of their own. See [Keyboard shortcuts](keyboard-shortcuts.md). | Automatic |

### MIDI

| Item | What it does | Default |
|---|---|---|
| Program Change Selects Preset | Program changes from a controller load presets. See [MIDI control](midi-control.md). | Off |
| Program Numbers... | Gives presets program numbers of their own. | Automatic |
| Next Preset Control, Previous Preset Control | Buttons on a controller that step through the presets. | |
| Clear Preset Controls | Removes both of those button assignments. | |
| Show/Hide Windows, Restore Layout, Mono, Dim, Mute Output | Buttons on a controller that show or hide the plug-in windows, put them back as the window layout has them, or switch Curve's output switches. See [App-wide controls](midi-control.md). | |
| Next Master, Previous Master | Buttons on a controller that switch to the next or previous [master preset](master.md). | |

The loaded preset's own MIDI mappings are in MIDI Mappings..., in the editor's menu. See [MIDI control](midi-control.md).
