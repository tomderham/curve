# Der Master

Der Master ist ein zweiter Graph, der nach deinem Preset läuft. Er hat eigene Presets, die du unabhängig von deinen Presets wählst. Verwende ihn für alles, was beim Wechseln der Presets bleiben soll oder was du wechseln möchtest, ohne das Preset zu ändern, statt es jedem Preset hinzuzufügen. Zum Beispiel:

- **Kopfhörer- oder Lautsprecherkorrektur oder ein Limiter:** Lege ein Master-Preset für deine Kopfhörer und ein anderes für deine Studiolautsprecher an, und wähle eines davon zu deinen Gitarren-, Klavier- oder Backing-Track-Presets.
- **Werkzeuge, die du immer zur Hand haben möchtest:** ein Audio Recorder, der alles aufnimmt, was du spielst, oder ein Meter.
- **Ein Instrument neben deinem Preset:** Mit einem Master-Preset, das ein Klavier enthält, kannst du kurz Klavier spielen, ohne das Preset mit deinem Gitarren-Rig anzurühren.
- **Der Ton deines Macs:** Ein [Interface Loopback (In)](loopback.md)-Node im Master holt herein, was andere Apps wiedergeben, egal welches Preset du verwendest.

Kombiniere jedes Preset mit jedem Master-Preset. Beim Wechsel zwischen Presets, die an den Master senden, werden seine Plug-ins nicht neu geladen, und er spielt während des Wechsels weiter.

## So funktioniert es

- Ein Preset sendet über einen **Master**-Node an den Master. Verbinde damit alles, was der Master bearbeiten soll, so wie du es mit Audio Output tun würdest.
- Im Master gibt der Node **From Preset** aus, was das Preset gesendet hat. Ein neues Master-Preset beginnt mit From Preset, verbunden mit Audio Output.
- Der Master sendet über sein eigenes Audio Output an dein Interface, er entscheidet also, welche Ausgänge welche Korrektur bekommen. Er kann zum Beispiel einen Stereomix vom Preset nehmen und ihn mit einem EQ an deine Kopfhörer auf den Ausgängen 1–2 senden und mit einem anderen an deine Lautsprecher auf den Ausgängen 3–4.
- Ein Preset ohne Master-Node nutzt den Master gar nicht: Es spielt genau wie vorher, und der Master braucht keine Rechenleistung.
- Ein Preset kann neben dem Master-Node auch direkt an Audio Output senden. Ein Klicktrack kann zum Beispiel ohne die Korrektur des Masters direkt an einen Cue-Ausgang gehen. Curve verzögert ihn um die Latenz des Masters, damit beide im Takt bleiben.

## Ein Preset an den Master senden

1. Klicke im Editor mit der rechten Maustaste auf den Graphen und wähle Master. Ein Preset kann einen haben.
2. Verbinde, was du senden möchtest. Meist ist das, was mit Audio Output verbunden war.
3. Sichere das Preset.

Um ein Preset umzustellen, das schon mit Audio Output verbunden ist, klicke mit der rechten Maustaste auf Audio Output und wähle Send to Master Instead. Master nimmt seinen Platz ein und übernimmt die Verbindungen. Verbindungen zu Ausgängen, die der Bus des Masters nicht hat, bleiben an Audio Output. Send to Audio Output Instead im Menü des Master-Nodes macht das rückgängig.

Der Master-Node zeigt, welches Master-Preset geladen ist, zum Beispiel Master: Headphones.

![Ein Gitarren-Rig im Editor, das über seinen Master-Node an den Master geht](images/editor@2x.png)

## Den Master bearbeiten

Doppelklicke auf den Master-Node, oder klicke mit der rechten Maustaste darauf und wähle Show Master. Der Editor zeigt dann den Graphen des Masters statt den des Presets, oben mit Master und dem Namen des Master-Presets. Füge Plug-ins hinzu und verbinde sie wie in einem Preset. Um eine Kopfhörerkorrektur hinzuzufügen, klicke mit der rechten Maustaste auf den Graphen und wähle Parametric EQ (import from AutoEQ...). Siehe [Kopfhörer-EQ und Korrektur](eq-and-autoeq.md).

Um zum Preset zurückzukehren, klicke oben links auf Preset oder drücke Esc.

Hat das aktuelle Preset keinen Master-Node, kannst du den Master trotzdem bearbeiten, hörst ihn aber nicht. Das Menü des Masters weist darauf hin.

## Master-Presets

Klicke im Editor des Masters oben links auf das Menüsymbol für:

- **New Master Preset**: beginnt wieder mit From Preset, verbunden mit Audio Output.
- **Save** und **Save Master Preset As...**: Master-Presets werden in einem Ordner Master in deinem Preset-Ordner gespeichert, getrennt von deinen Presets. Save As öffnet das Fenster Save Master Preset, das deine Master-Presets auflistet. Klicke dort mit der rechten Maustaste auf eines, um es umzubenennen oder in den Papierkorb zu legen. Im Editor des Masters speichert ⌘S, ⇧⌘S speichert unter neuem Namen, und ⌘N beginnt ein neues Master-Preset.
- **Master Presets**: deine Master-Presets. Wähle eines, um darauf umzuschalten. Der Master wird beim Wechsel aus- und wieder eingeblendet. Wähle das aktuelle erneut aus, um zum gesicherten Stand zurückzukehren und deine Änderungen zu verwerfen.
- **Show Master Presets in Finder**.
- **Bus from Presets**: wie viele Kanäle der Master-Node und From Preset haben. Das gilt für jedes Preset gleich, standardmäßig Stereo. Eine Änderung entfernt Verbindungen zu Kanälen, die es nicht mehr gibt.

Curve merkt sich das zuletzt gewählte Master-Preset und lädt es, sobald es gebraucht wird. Wenn du zu einem Preset ohne Master-Node wechselst, werden die Plug-ins des Masters entladen, damit ein aufwendiger Master, etwa einer mit einem Instrument, keinen Speicher belegt, während nichts durch ihn spielt. Nicht gesicherte Änderungen am Master gehen dabei verloren, wie bei einem Preset, wenn du zu einem anderen wechselst. Beim Wechsel zwischen Presets, die beide einen Master-Node haben, bleibt der Master, wie er ist.

## Master-Presets wechseln

Solange das aktuelle Preset einen Master-Node hat, zeigt das [Menüleisten-Panel](menu-bar-panel.md) neben deinen Presets eine Spalte Master. Klicke auf ein Master-Preset, um darauf umzuschalten. Bei einem Preset ohne Master-Node wird die Spalte nicht angezeigt.

Du kannst Master-Presets auch mit einem MIDI-Controller durchschalten. Siehe [MIDI-Steuerung](midi-control.md).

## Gut zu wissen

- Der Master folgt dem Tempo und dem Transport des Presets. Er hat keine eigenen.
- MIDI von deinen Controllern erreicht den MIDI-Eingang des Masters ebenso wie den des Presets.
- MIDI Learn funktioniert auch mit den Nodes des Masters, zum Beispiel um einen Regler auf den Gain deiner Lautsprecherkorrektur zu legen. Diese Zuweisungen werden mit dem Master-Preset gespeichert. Sie funktionieren also mit jedem Preset, das an den Master sendet, und MIDI Mappings... listet sie unter der Überschrift Master auf. Ein Bedienelement, das im Preset und im Master zugewiesen ist, ändert beides. Tempo, Tap und Start/Stop gehören zum Preset, auch wenn du sie in einem Transport-Fenster im Master anklickst.
- Show/Hide Plug-in Windows und Restore Window Layout in der Menüleiste wirken auf die Fenster des Presets, nicht auf die des Masters.
- Der Master hat ein eigenes Fensterlayout: Öffne seine Plug-in-Fenster und wähle dann Save Window Layout im Editor des Masters. Seine Fenster öffnen sich, wenn du das Master-Preset wählst und wenn du von einem Preset ohne Master-Node zu einem mit Master-Node wechselst. Sie schließen sich, wenn du zu einem Preset ohne Master-Node wechselst.
- Die Plug-in-Fenster des Masters haben eine eigene Sperre, die mit dem Master-Preset gesichert wird: Klicke auf das Schloss im Editor des Masters. Gesperrt haben sie einen eigenen Hintergrund, und der Teil des Displays, den sie einnehmen, bleibt für sie reserviert: Die Fenster des Presets richten sich an seinem Rand aus, und neue Fenster und Arrange Plug-in Windows nutzen den Platz daneben, sofern er reicht. Bereits gesicherte Fensterlayouts bleiben, wo sie sind.
- Ein Master-Preset hat keinen Node Audio Input: Hole diesen Klang über das Preset herein.
- Ein Master-Preset kann einen Node [Interface Loopback (In)](loopback.md) haben, über Audio I/O im Rechtsklickmenü. Er kann zum Beispiel das, was dein Mac wiedergibt, direkt an deine Lautsprecherkorrektur senden, und du kannst Presets für Instrumente verwenden. Er funktioniert nur, solange das Preset einen Master-Node hat: Bei anderen Presets geht der Ton deines Mac ohne die Korrektur direkt an das Interface, es sei denn, das Preset hat selbst einen verbundenen Node Interface Loopback (In). Hat auch das Preset einen verbundenen Node Interface Loopback (In), sind beide zu hören, der Klang ist also doppelt vorhanden, wenn beide dieselben Ausgänge erreichen.
- Master-Presets haben keine Szenen.
- Ungesicherte Änderungen am Master werden beim Beenden von Curve zusammen mit denen am Preset aufbewahrt und gespeichert (siehe [Einstellungen im Überblick](settings.md)). Beim Laden eines anderen Master-Presets werden sie verworfen.
