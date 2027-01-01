# Curves Plug-ins in einer DAW

Viele von Curves Plug-ins gibt es auch als Audio Units und VST3s, zur Verwendung in einer DAW wie Logic Pro, Ableton Live oder Cubase. Sie sind kostenlos, und es sind dieselben Plug-ins: derselbe Klang, dieselben Regler und dieselben Presets. In Curve sind sie bereits eingebaut, du brauchst diese Versionen dort also nicht, und Curve lässt sie in seinen Menüs weg.

## Installieren

Sie benötigen macOS 14.2 oder neuer auf einem Mac mit Apple Chip oder Intel-Prozessor.

1. Lade [Curve_FX_Installer.pkg](https://github.com/tomderham/curve/releases/latest/download/Curve_FX_Installer.pkg) und öffne die Datei. Sie installiert alle Plug-ins in beiden Formaten. Um einige wegzulassen, wähle sie in der Liste ab, bevor du auf „Installieren“ klickst.
2. Öffne deine DAW, oder beende sie und öffne sie erneut. Die Namen der Plug-ins beginnen alle mit Curve, und ihr Hersteller ist Curve FX.

Zu jeder Version von Curve gibt es ein Installationsprogramm mit derselben Versionsnummer. Führe zum Aktualisieren das neue aus.

Um sie zu entfernen, beende deine DAW und lösche dann in `/Library/Audio/Plug-Ins/Components` und `/Library/Audio/Plug-Ins/VST3` alle, deren Name mit Curve beginnt.

## Welche es gibt

- [Verstärker und Boxen](amps-and-cabinets.md): Guitar Amp, Bass Amp, IR Loader
- [Drive und Saturation](drive-and-saturation.md): Drive, Saturation
- [EQ und Dynamik](eq-and-dynamics.md): Graphic EQ, Exciter, Noise Gate, Compressor, De-Esser
- [Modulation und Filter](modulation-and-filters.md): BBD Modulation, Phaser, Tremolo, Rotary, Envelope Filter
- [Delay und Reverb](delay-and-reverb.md): Digital Delay, Tape Echo, Granular, Reverb
- [Stimmen und Pitch](tuning-and-pitch.md): Chords, Harmony Ideas, Pitch, Resonator
- [Stereo](stereo.md): Widener
- [Kopfhörer-EQ und Korrektur](eq-and-autoeq.md): Headphone Speaker Emulation
- [Loops](loops.md): Looper

## Was in einer DAW anders ist

- **Das Fenster** zeigt immer alle Regler. Ziehe an der unteren rechten Ecke, um es zu vergrößern oder zu verkleinern. Die Größe wird mit deinem Projekt gespeichert.
- **Automation** funktioniert für die Regler und Schalter, aber nicht für die Wahl von Modell, Schaltung, Modus oder Genre und auch nicht für den Charakter von Reverb. Dein Projekt speichert diese trotzdem.
- **MIDI Learn**, Szenen und Fußschalter gehören zu Curve selbst. Verwende in einer DAW stattdessen deren Automation und Controller-Zuweisungen. Die Tasten des Looper lassen sich automatisieren, du kannst sie also einem Fußcontroller zuweisen.
- **Presets**, die du für ein Plug-in speicherst, stehen in Curve und in deiner DAW zur Verfügung.
- **Chords** hält den Ton wie in Curve einige Sekunden zurück, und deine DAW verzögert die anderen Spuren entsprechend. Schalte es aus, während du aufnimmst oder live spielst.
- **Harmony Ideas** gehört auf die Spur, die den Loop spielt. Um ihm Akkorde von einem MIDI-Keyboard zu geben, muss deine DAW MIDI an einen Audioeffekt senden können.
- **Der Looper** speichert seinen Loop nicht mit deinem Projekt. Um einen zu behalten, klicke auf **Save as File...**.
