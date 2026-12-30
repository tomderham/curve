# MIDI-Steuerung

Ein MIDI-Controller oder -Keyboard kann Instrument-Plug-ins spielen, Plug-in-Parameter ändern, Nodes umgehen oder stummschalten und Presets wechseln. Aktiviere ihn unter den MIDI-Eingängen in [Audio Settings](audio-settings.md).

## Wählen, wie du ein Plug-in steuerst

Es gibt zwei Wege, ein Plug-in mit deinem Controller zu steuern:

- **MIDI mit dem Plug-in verbinden.** Ein Node MIDI Input sendet MIDI direkt an den bernsteinfarbenen Eingangs-Pin des Plug-ins, und das Plug-in entscheidet, was damit geschieht. Nutze das, um ein Instrument zu spielen und um eine im Plug-in eingebaute MIDI-Zuweisung zu verwenden.
- **Curves MIDI Learn verwenden.** Curve liest den Controller selbst und ändert dann für dich die Parameter, den Bypass oder die Stummschaltung des Plug-ins. Dafür sind weder ein Node MIDI Input noch Verbindungen nötig. Nutze das für Plug-ins ohne bernsteinfarbenen Eingangs-Pin und für Bypass und Stummschaltung.

MIDI Learn erreicht nur die Parameter, die ein Plug-in seinem Host zur Verfügung stellt. Manche Plug-ins, vor allem große Instrumente, stellen nur einen Teil ihrer Regler bereit. Wenn das Bewegen eines Reglers im Plug-in-Fenster während MIDI Learn nichts bewirkt, kann Curve diesen Regler nicht zuweisen.

Hat ein Plug-in einen bernsteinfarbenen Eingangs-Pin und eine eigene MIDI-Learn-Funktion, ist das oft die einfachere Wahl, weil sie meist jeden Regler erreicht. Verbinde einen Node MIDI Input mit dem Plug-in und richte die Zuweisung dann im Fenster des Plug-ins ein. Wie das geht, steht in seinem Handbuch.

Verwende für jeden Regler oder Taster nur eine Methode. Ein mit Curves MIDI Learn zugewiesenes Bedienelement erreicht Plug-ins nicht über den Node MIDI Input, das Plug-in reagiert also nicht darauf.

## Ein Instrument-Plug-in spielen

1. Klicke mit der rechten Maustaste auf den Hintergrund des Editors und füge dein Instrument-Plug-in hinzu.
2. Klicke mit der rechten Maustaste auf den Hintergrund des Editors und wähle MIDI I/O > MIDI Input.
3. Ziehe vom bernsteinfarbenen Pin des Nodes MIDI Input zum bernsteinfarbenen Pin oben am Instrument. MIDI-Pins und -Verbindungen sind bernsteinfarben, Audio-Pins und -Verbindungen grau.
4. Ziehe von den grauen Ausgangs-Pins des Instruments zum Node Audio Output.
5. Wähle Save As Preset..., um das Setup zu behalten.

Effekt-Plug-ins, die auf MIDI reagieren, werden genauso verbunden. Um MIDI von einem Plug-in an ein externes Gerät zu senden, aktiviere das Gerät in Audio Settings als MIDI-Ausgang und verbinde dann den bernsteinfarbenen Ausgangs-Pin des Plug-ins mit einem Node MIDI Output.

## Ein Bedienelement mit MIDI Learn zuweisen

1. Klicke auf das Menüsymbol oben links im Editor und wähle MIDI Learn. Der Editor erhält einen hervorgehobenen Rahmen, und die Statusleiste führt dich durch die Schritte.
2. Wähle aus, was gesteuert werden soll:
   - Für einen Plug-in-Parameter öffne das Fenster des Plug-ins und bewege das Bedienelement. Bei Curves eigenen Plug-ins wie dem Looper klicke auf die Taste.
   - Für den Bypass eines Nodes klicke auf dessen Ein/Aus-Taste.
   - Zum Stummschalten eines Nodes klicke mit der rechten Maustaste darauf und wähle Mute.
   - Für Tempo, Tap oder Start/Stop klicke in der oberen Leiste des Editors oder im Fenster des Tools Transport darauf.
3. Bewege einen Regler, Fader oder Taster an deinem Controller. Die Zuweisung erfolgt sofort, und du kannst weitere Bedienelemente zuweisen.
4. Drücke Esc oder wähle erneut MIDI Learn, um den Vorgang zu beenden.

Zuweisungen werden mit dem Preset gespeichert. Verwende also Save As Preset..., um sie zu behalten.

Die Nodes des Masters kannst du genauso zuweisen. Diese Zuweisungen werden mit dem Master-Preset gespeichert. Siehe [Der Master](master.md).

## Eine Zuweisung entfernen

- Um die Zuweisung für den ausgewählten Parameter, Bypass oder die Stummschaltung zu entfernen, drücke während MIDI Learn die Taste Delete.
- Um alle Zuweisungen eines Nodes zu entfernen, klicke mit der rechten Maustaste darauf und wähle Clear MIDI Mappings.
- Um ein Bedienelement einem anderen Ziel zuzuweisen, entferne seine alte Zuweisung, denn eine erneute Zuweisung fügt ein Ziel hinzu.

## So verhalten sich zugewiesene Bedienelemente

- Regler und Fader (CC) decken den gesamten Bereich eines Parameters ab. In MIDI Mappings... kannst du ihn eingrenzen (siehe unten).
- Noten und Program Changes schalten das Ziel um.
- Bei Bypass und Stummschaltung und bei Ein/Aus-Parametern wie Record erkennt Curve, ob ein CC-Taster als Taster arbeitet, bei dem jeder Druck umschaltet, oder als Schalter, bei dem der Zustand des Tasters übernommen wird.
- Ein Bedienelement kann mehrere Ziele steuern: Weise es mit MIDI Learn erneut zu, um ein weiteres hinzuzufügen. Ein Bedienelement mit mehreren Zielen lässt die Parameter stummgeschalteter Nodes unverändert, sodass in [Szenen](presets.md) ein Regler das Instrument steuern kann, das die jeweilige Szene verwendet.
- Ein Regler oder Fader für das Tempo deckt 40 bis 240 BPM ab. Du kannst den Bereich in MIDI Mappings... eingrenzen. Eine Taste für Tap tippt das Tempo, eine für Start/Stop startet und stoppt den Transport.

Nodes mit Zuweisungen zeigen ein kleines MIDI-Buchsensymbol. Bewege den Mauszeiger über den Node, um seine Zuweisungen in der Statusleiste zu sehen.

Zugewiesene MIDI-Nachrichten werden nicht über den Node MIDI Input an Plug-ins weitergegeben. Alle anderen MIDI-Daten schon.

## Eine Zuweisung anpassen

Klicke auf das Menüsymbol oben links im Editorfenster und wähle MIDI Mappings..., um die Zuweisungen des geladenen Presets und des Masters zu sehen. Das Fenster kann geöffnet bleiben, während du MIDI Learn verwendest oder Presets wechselst. Für jede Zuweisung kannst du Folgendes einstellen:

- **Mode:** Range, bei dem ein Regler oder Fader den Wert setzt; Toggle, bei dem jeder Druck zwischen zwei Werten wechselt; oder Follow, bei dem das Ziel einer Taste folgt und eingeschaltet ist, solange sie gedrückt oder eingerastet ist.
- **Input:** die Werte, die ein Regler, Fader oder Pedal von einem Ende seines Wegs bis zum anderen sendet, 0–127, wenn du nichts änderst. Erreicht ein Expression-Pedal 0 oder 127 nicht, sodass der Parameter From oder To nie ganz erreicht, klicke auf Learn, bewege das Pedal ganz von einem Ende zum anderen und klicke auf Done. Oder gib die beiden Werte ein, zum Beispiel 5–120. Input gibt es nur im Modus Range.
- **From und To:** die Werte, zwischen denen sich ein Regler oder Fader bewegt. Ein engerer Bereich ergibt feinere Schritte, zum Beispiel -20 dB bis +6 dB bei einem Gain-Node. Bei Toggle und Follow sind es der Aus- und der Ein-Wert. Gib einen Wert in der Einheit des Parameters ein oder einen Prozentwert wie 25%.
- **Invert:** kehrt die Steuerung um.

Zuweisungen für Bypass und Stummschaltung haben kein From und To. Klicke auf ×, um eine Zuweisung zu entfernen. Zuweisungen werden mit dem Preset gespeichert, verwende also Save As Preset..., um deine Änderungen zu behalten.

## Presets über einen Controller wechseln

Wähle Settings > Preferences... und öffne den Tab MIDI. Diese Einstellungen gelten für alle Presets:

- **Program Change Selects Preset:** standardmäßig deaktiviert. Program Changes wählen Presets in alphabetischer Reihenfolge: Programm 1 lädt das erste Preset, 2 das zweite und so weiter. Die Nummern sind so angegeben, wie die meisten Controller sie anzeigen, ab 1. MIDI selbst sendet eins weniger, ein Controller, der 0 bis 127 anzeigt, wählt das erste Preset also mit 0.
- **Program Numbers...:** gibt einem Preset eine eigene Nummer, damit sie sich nicht ändert, wenn Presets hinzugefügt oder umbenannt werden. Die übrigen Presets erhalten die restlichen Nummern.
- **Next Preset Control** und **Previous Preset Control:** Klicke neben einer der beiden auf MIDI Learn... und drücke dann die gewünschte Taste an deinem Controller. Sie schalten die Presets in der Reihenfolge durch, in der das [Menüleisten-Panel](menu-bar-panel.md) sie aufführt, jede Gruppe von Szenen beisammen.
- **Clear Preset Controls:** entfernt diese beiden Tastenzuweisungen.

Wenn das geladene Preset oder der Master dasselbe Bedienelement selbst zuweist, wird stattdessen diese Zuweisung verwendet. Solange ein Fenster wie Save As Preset... oder Audio Settings geöffnet ist, wechselt MIDI keine Presets.

## App-weite Bedienelemente

Unter Plug-in Windows, Output und Master im selben Tab kannst du Tasten zuweisen, die in jedem Preset funktionieren:

- **Show/Hide Windows:** blendet die Plug-in-Fenster des Presets gemeinsam ein oder aus. Siehe [Plug-in-Fenster](editor.md).
- **Restore Layout:** setzt die Plug-in-Fenster des Presets wieder so, wie sein Fensterlayout sie hat.
- **Mono**, **Dim** und **Mute Output:** die Ausgabeschalter im [Menüleisten-Panel](menu-bar-panel.md).
- **Next Master** und **Previous Master:** wechseln zum nächsten oder vorherigen [Master-Preset](master.md).

Klicke neben einem davon auf MIDI Learn... und drücke dann die Taste an deinem Controller. Jeder Druck schaltet es ein oder aus, bei Next Master und Previous Master wechselt er das Master-Preset. Klicke auf Clear, um die Zuweisung zu entfernen.

## Bedienelemente von Curves eigenen Plug-ins

| Plug-in | Bedienelemente |
|---|---|
| Gain | Gain und Stummschaltung |
| Volume | Mode, Curve, Restart, Position, Min Volume, Rise und Sensitivity |
| Pan | Pan |
| Clipper | Ceiling |
| Tuner | Mute, Reference und Tone |
| Chords | Delay, Capo und Spelling |
| Harmony Ideas | Genre, Ideas, Section, Level, After My Loop, Mute Input, Chords, Bass und Drums |
| Stereo Utility | Modus und Breite |
| Widener | Modell, seine Tasten und seine Regler |
| Headphone Crossfeed | Modell, Amount und Angle |
| Headphone Speaker Emulation | Modell, Finish, Monitors, Console, Hold Level und seine Regler |
| A/B Switch | Select |
| Audio Recorder | Aufnahme starten und stoppen sowie Auto (Start bei Ton) |
| Looper | Loop, Stop/Play, Undo/Redo, Clear, Play Once, Loop Volume, Older Layers, Reverse und Half Speed |
| Player | Play/Pause, Stop, Next Track, Previous und Level |
| Loop Player | Play/Pause, Stop/Play, Play Slot 1–8, Next Slot, Previous Slot, Launch, Pitch, Speed, Sync, Time und Level |
| Metronome | Volume, Accent und Clicks |
| Music Remote | Play/Pause, Next Track, Previous Track und Volume |
| Score Viewer | Next Page und Previous Page |
| IR Loader | Next IR und Previous IR sowie seine Regler |
| NAM Loader | Next Model und Previous Model, Output Mode sowie seine Regler |
| Die übrigen Effekte, etwa Compressor, Drive, Phaser und Reverb | Modell, sofern es eine Auswahl gibt, die Tasten und die Regler |

Invert Phase sowie Mid/Side Encoder und Decoder haben keine Einstellungen, weise daher stattdessen ihren Bypass zu. Sample Delay lässt sich nicht zuweisen.
