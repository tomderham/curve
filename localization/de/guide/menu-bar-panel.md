# Das Menüleisten-Panel

Klicke auf Curves Symbol in der Menüleiste, um das Panel zu öffnen. Hier wechselst du Presets, schaltest Plug-ins ein und aus und legst Curves Ausgabe fest, ohne den Editor zu öffnen. Klicke irgendwo außerhalb des Panels oder drücke Esc, um es zu schließen.

![Das Menüleisten-Panel mit Presets, Master-Presets, Plug-ins und Ausgabe](images/menu-bar-panel@2x.png)

Wenn du das einfache Menü bevorzugst, das frühere Versionen von Curve über das Symbol öffneten, wähle Settings > Preferences..., dann den Tab Menu Bar, und schalte Use legacy menu ein.

## Kopfzeile

Die Kopfzeile zeigt das Ausgabe-Interface und seine Samplerate. Zeige mit der Maus darauf, um Puffergröße und Plug-in-Latenz zu sehen. Wenn Curve das Interface freigegeben hat, weil nichts abgespielt wird, steht dort Released while idle. Siehe [AirPods und automatisches Umschalten](audio-settings.md). Hält etwas Curve davon ab, seinen Eingang oder das Loopback zu hören, etwa weil macOS ihm das Mikrofon nicht erlaubt, weist eine Warnung unter der Kopfzeile darauf hin, mit einer Taste, die öffnet, was es behebt.

Klicke auf das Zahnrad für das Menü Settings: Audio Settings..., Plug-in Manager, Preferences..., Restore Window Layout, Lock Plug-in Windows for This Preset, Curve Help, Curve Forum, About Curve und Quit Curve.

## Presets

Deine Presets sind alphabetisch aufgelistet. Jede Gruppe von [Szenen](presets.md) steht zusammen auf einer Karte, die am Rand mit ihrer Farbe markiert ist. Das aktuelle Preset hat ein Häkchen. Klicke auf ein Preset, um zu ihm zu wechseln.

Die Taste neben jedem Preset wählt es aus, solange das Panel geöffnet ist. Klicke mit der rechten Maustaste auf ein Preset und wähle Key, um ihm eine eigene Taste zuzuweisen. Siehe [Presets über die Tastatur wechseln](keyboard-shortcuts.md).

Wenn das aktuelle Preset ungesicherte Änderungen hat, lautet die Überschrift Presets • modified. Klicke auf Save..., um es zu speichern. Siehe [Presets](presets.md).

## Master

Solange das aktuelle Preset einen Master-Node hat, listet eine Spalte Master neben deinen Presets deine Master-Presets auf. Das aktuelle hat ein Häkchen. Klicke auf eines, um den Master darauf umzuschalten. Ein orangefarbener Punkt neben der Überschrift bedeutet, dass das Master-Preset ungesicherte Änderungen hat. Siehe [Der Master](master.md).

## Werkzeuge (Tools)

Standardmäßig aus. Schalte diesen Bereich im Tab Menu Bar der Preferences ein. Wenn das Preset Tools wie Transport oder Score Viewer enthält, gibt es für jedes eine Taste. Sie leuchtet, solange das Fenster des Tools geöffnet ist. Klicke darauf, um das Fenster zu öffnen oder zu schließen. Um ein Tool auszulassen, klicke im Editor mit der rechten Maustaste auf seinen Chip und deaktiviere Show in Menu Bar Panel. Siehe [Curve Plug-ins](curve-plugins.md).

## Plug-ins

Die Plug-ins des aktuellen Presets sind mit einem Schalter zum Ein- und Ausschalten und einer Taste zum Öffnen oder Schließen ihres Fensters aufgelistet. Umgangene und stummgeschaltete Plug-ins sind abgedunkelt, und stummgeschaltete sind als solche gekennzeichnet. Ein Meter-Plug-in zeigt seinen Pegel. Klicke auf den Pfeil daneben, um seine Messwerte so anzuzeigen, wie sein Fenster sie zeigt. Ein Tuner zeigt den Ton, den er hört, und einen Punkt dafür, wie weit er danebenliegt. Klicke auf den Pfeil daneben für eine Nadel und die Saiten, und schalte mit seinem Schalter den Ausgang beim Stimmen stumm.

Solange das Preset einen Master-Node hat, können auch Plug-ins im [Master](master.md) aufgeführt werden, unter der Überschrift Master nach denen des Presets. Sie fehlen, bis du sie anforderst: Klicke im Editor des Masters mit der rechten Maustaste auf den Node eines Plug-ins und wähle Show in Menu Bar Panel. Bypass Effects umgeht sie nicht.

Klicke mit der rechten Maustaste auf ein Plug-in für weitere Optionen: sein Fenster öffnen oder schließen, Keep Window on Top (siehe [Plug-in-Fenster](editor.md)), Bypass, Mute oder Hide from Menu Bar Panel. Um ein ausgeblendetes Plug-in wieder anzuzeigen, klicke im Editor mit der rechten Maustaste auf seinen Node und wähle Show in Menu Bar Panel.

Klicke auf Bypass Effects, um alle Effekte im Preset auf einmal zu umgehen und so mit und ohne sie zu vergleichen. Audioquellen wie Instrumente, der Player und der Looper laufen weiter, ebenso Meter, Tuner und Chords. Klicke auf Turn Effects On, um sie wieder einzuschalten. Das Preset wird dadurch nicht verändert.

## Tempo

Standardmäßig aus. Schalte diesen Bereich im Tab Menu Bar der Preferences ein. Er zeigt das Tempo des Presets, das du anklicken und eintippen kannst, die Taktart, Tap sowie Play/Stop für den Transport. Siehe [Tempo und Transport](editor.md).

## Ausgabe (Output)

Diese Regler gelten für alles, was Curve abspielt, in jedem Preset:

- **Mono:** mischt jedes Ausgangspaar zu Mono.
- **Dim:** senkt Curves Ausgabe um 20 dB ab.
- **Mute:** schaltet Curves Ausgabe stumm.

Sie bleiben aktiv, bis du sie ausschaltest, und die Statusleiste des Editors zeigt an, wenn einer davon aktiv ist. Du kannst sie auch einem MIDI-Controller zuweisen. Siehe [MIDI-Steuerung](midi-control.md).

Der Schieberegler stellt die Lautstärke des Ausgabe-Interface selbst ein, wie das Lautstärkemenü von macOS. Hat das Interface keine Lautstärke, die macOS einstellen kann, stellt der Regler stattdessen Curves eigene Lautstärke ein. Damit auch die Lautstärketasten deiner Tastatur Curves Lautstärke einstellen, schalte sie unter Volume Keys im Tab Keyboard von Settings > Preferences... ein. Siehe [Curves Lautstärke mit den Lautstärketasten einstellen](keyboard-shortcuts.md). Gibt es keine Lautstärke, die er einstellen kann, wird er nicht angezeigt. Die Anzeige rechts zeigt Curves Ausgangspegel.

## Fußzeile

- **Show Editor:** öffnet den Editor. Ist er geöffnet, blendet die Taste ihn aus oder holt ihn nach vorn, wenn er hinter anderen Fenstern oder in einem anderen Space liegt.
- **Hide Plug-in Windows:** blendet die geöffneten Plug-in-Fenster des Presets gemeinsam aus, und Show Plug-in Windows holt sie zurück. Siehe [Plug-in-Fenster](editor.md).

Wenn Curve im Dock ist, kannst du dort auch mit der rechten Maustaste auf sein Symbol klicken, um dieselben zwei Befehle zu erhalten.

## Das Panel anpassen

Wähle Settings > Preferences..., dann den Tab Menu Bar:

| Eintrag | Funktion | Standard |
|---|---|---|
| Use legacy menu | Ein Klick auf das Menüleistensymbol öffnet Curves Menü statt des Panels. | Aus |
| Menu Bar Panel Shows | Wähle, welche Bereiche angezeigt werden: Tools, Plug-ins, Output controls, Output volume, Output level meter sowie Tempo and transport. | Alle außer Tools sowie Tempo and transport |
| Panel Background | Frosted (same as macOS menus), Liquid Glass, das der Einstellung für Liquid Glass unter Systemeinstellungen > Erscheinungsbild folgt, oder Solid. | Frosted |
| Panel Appearance | Follow System, Light oder Dark. | Follow System |
