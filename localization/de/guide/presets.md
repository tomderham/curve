# Presets

Ein Preset speichert einen ganzen Graphen: seine Plug-ins und deren Einstellungen, Verbindungen, das Audio-Kanalrouting und die MIDI-Zuweisungen. Beim Wechseln von Presets kannst du die Einstellungen derselben Plug-ins ändern, zu anderen Plug-ins wechseln oder das Kanalrouting ändern.

## Ein Preset speichern

1. Klicke im [Menüleisten-Panel](menu-bar-panel.md) auf Save... oder wähle Save As Preset... in Curves Menü. Im Editor drückst du dafür ⇧⌘S.
2. Gib einen Namen ein und klicke auf Save.

Änderungen werden nicht automatisch im Preset gespeichert. Verwende Save As Preset..., wenn du sie behalten möchtest. Solange das aktuelle Preset ungespeicherte Änderungen hat, steht bei der Überschrift Presets im Panel modified. Der Titel des Editors zeigt dann Edited nach dem Namen des Presets, mit einem Punkt im Schließen-Knopf. Jede Änderung zählt, auch die Einstellungen eines Plug-ins, ob von Hand oder per MIDI, und wenn du es umgehst oder stummschaltest. Wo ein Player, Score Viewer oder Loop Player gerade ist, zählt nicht. Manche Plug-ins von Drittanbietern melden nicht jede Änderung in ihrem eigenen Fenster. Sie wird dann eventuell erst beim nächsten Öffnen von Curve markiert, aber mit dem Preset gespeichert.

Drücke im Editor ⌘S oder wähle Save im Menü des Editors, um das aktuelle Preset unter seinem eigenen Namen zu speichern. Bei einer [Szene](#szenen) öffnet sich stattdessen das Fenster Save Preset, das angibt, welche anderen Szenen das Sichern aktualisiert.

⌘S sichert nur dann, wo deine Plug-in-Fenster sind, wenn du es bestätigst. Das Preset behält sein bisheriges Fensterlayout, sodass Fenster, die du kurz geöffnet oder verschoben hast, nichts daran ändern, wie es sich beim nächsten Mal öffnet. Um die Fenster so zu sichern, wie sie jetzt sind, klicke auf die Fensterlayout-Taste neben dem Schloss in der oberen Leiste des Editors und wähle Save Window Layout to, gefolgt vom Namen des Presets. Weichen sie vom gesicherten Layout ab, hat die Taste einen Punkt, und ⌘S fragt, ob auch das Layout gesichert werden soll. Wählst du Save Preset Only, fragt Curve erst wieder, wenn du das Preset das nächste Mal lädst. Oder verwende Save As Preset... und hake Save window layout an: Es ist bereits angehakt, wenn du unter einem neuen Namen sicherst, aber nicht, wenn du das aktuelle Preset überschreibst. Siehe [Fensterlayouts](editor.md#fensterlayouts).

Wenn du Curve mit ungespeicherten Änderungen beendest, behält Curve sie standardmäßig und stellt sie beim nächsten Öffnen wieder her, ohne die Preset-Datei zu ändern. Beim Laden eines anderen Presets werden sie verworfen. Du kannst Curve auch alle 5 Minuten eine Sicherung davon anlegen lassen, damit sie nach einem unerwarteten Beenden wiederhergestellt werden können. Siehe [Einstellungen im Überblick](settings.md).

## Ein vorhandenes Preset ändern

1. Lade das Preset, indem du es im Menüleisten-Panel anklickst.
2. Nimm deine Änderungen vor.
3. Wähle Save As Preset..., wähle den vorhandenen Namen und bestätige, dass du ihn ersetzen möchtest. Oder drücke im Editor ⌘S.

## Presets wechseln

Deine Presets sind im [Menüleisten-Panel](menu-bar-panel.md) alphabetisch aufgeführt, jede Gruppe von Szenen beisammen, und das aktuelle trägt ein Häkchen. Klicke auf eines, um sofort dazu zu wechseln. Curve fragt vorher nicht nach, speichere also alle Änderungen, die du behalten möchtest, bevor du wechselst. Die Presets stehen auch in Curves Menü.

Während Curve die aktive App ist, etwa mit einem Plug-in-Fenster im Vordergrund, steht der Name des geladenen Presets in der macOS-Menüleiste direkt nach Curve. Klicke darauf und wähle Show Presets, um zu öffnen, was das Menüleistensymbol öffnet, das Panel oder sein Menü, wo du wechseln kannst, oder Show Editor. Ein noch nicht gesichertes Preset erscheint als Untitled. Auch das Fenster [Transport](tools-and-playback.md#transport) zeigt den Namen, was in einem Bühnenlayout hilfreich ist. Solange das Preset einen Master-Node hat, zeigen beide nach einem Punkt auch den Namen des Master-Presets.

Du kannst Presets auch [über die Tastatur](keyboard-shortcuts.md) oder [über einen MIDI-Controller](midi-control.md) wechseln. Um eine Preset-Datei direkt zu laden, ziehe sie auf das Editorfenster.

## Ein neues Preset beginnen

Um neu zu beginnen, klicke auf das Menüsymbol oben links im Editorfenster und wähle New Preset, oder drücke im Editor ⌘N. Wähle, womit das neue Preset beginnt:

- **Blank**: Audio Input, Interface Loopback (In) und Audio Output. Sie sind nicht verbunden, du hörst also nichts, bis du sie verbindest.
- **Blank, with Master**: dasselbe, mit einem Master-Node anstelle von Audio Output, für ein Preset, das an [den Master](master.md) sendet. Das ist bereits ausgewählt, wenn das aktuelle Preset das tut.
- **System Sound with EQ**: Interface Loopback (In) über einen Parametric EQ zu Audio Output, um das, was dein Mac wiedergibt, für deine Kopfhörer oder deinen Raum zu korrigieren. Der Ton deines Mac läuft durch Curve, sobald das Preset erstellt ist, und das Fenster des EQ öffnet sich, damit du ihn einstellen kannst. Siehe [Kopfhörer-EQ und Korrektur](eq-and-autoeq.md).

Alle Nodes im aktuellen Graphen werden ersetzt. Sofern er nicht nur die Nodes enthält, mit denen ein neues Preset beginnt, warnt Curve dich, denn im Fenster eines Plug-ins geänderte Einstellungen werden nicht als Änderungen erfasst. Wähle Save As Preset..., um das aktuelle Setup zuerst zu sichern, oder Discard and Create.

## Szenen

Wenn mehrere Presets Teile gemeinsam haben, kannst du sie zu Szenen machen. Ein Gitarren-Rig könnte zum Beispiel Szenen für den Clean-, Crunch- und Lead-Sound eines Songs haben, mit demselben Verstärker und denselben Pedalen, von denen aber jeweils andere eingeschaltet oder anders eingestellt sind. Oder die Szenen eines Live-Sets könnten sich eine Gitarre, ein Klavier und einen Synthesizer teilen, wobei in jeder ein anderes Instrument spielt. Szenen teilen sich ihre Plug-ins und Verbindungen, sodass du eine Änderung nur einmal vornehmen musst, um alle zu aktualisieren. Jede Szene steht wie jedes andere Preset in Curves Menü, und du wechselst auf dieselbe Weise zu ihr.

Um dieselben Plug-ins mit Presets zu verwenden, die sonst nichts gemeinsam haben, nimm stattdessen [den Master](master.md). Was darin ist, bleibt bestehen, egal zu welchem Preset du wechselst, und hat eigene Presets, die du separat wählst. Er eignet sich für Kopfhörer- oder Lautsprecherkorrektur, einen Recorder oder ein Klavier, das du neben jedem deiner Presets zur Hand haben möchtest. Du kannst beides verwenden: Szenen für die Teile eines Rigs, die sich gemeinsam ändern, und den Master für das, was gleich bleibt.

Szenen, die miteinander teilen, sind im Menüleisten-Panel, in Curves Menü und im Fenster Save Preset mit derselben Farbe markiert.

Der Wechsel zu einer anderen Szene geht schnell: Curve lädt ihre Plug-ins nicht neu, sondern stellt jedes so ein, wie die Szene es vorsieht, einschließlich gemeinsamer Einstellungen, die du seit dem Laden geändert hast. So erhältst du die Szene wie gespeichert. Hast du seit dem Speichern Nodes oder Verbindungen hinzugefügt oder entfernt, oder fehlt ein Plug-in, wird die Szene stattdessen vollständig geladen.

Was jede Szene für sich behält:

- Ihr Tempo und ihre Taktart. Siehe [Tempo und Transport](editor.md).
- Ob jeder Node umgangen oder stummgeschaltet ist. Ein umgangener Node reicht sein Eingangssignal direkt durch. Ein stummgeschalteter Node gibt nichts weiter und unterbricht so den Signalweg, auf dem er liegt. Siehe [Einen Node stummschalten](editor.md).
- Die Einstellungen von Nodes, die auf Vary by Scene gesetzt sind. Klicke mit der rechten Maustaste auf einen Node und wähle Vary by Scene. Er zeigt dann ein kleines Symbol mit gestapelten Karten.
- Ihr Fensterlayout: welche Plug-in-Fenster mit ihr geöffnet werden, wo sie liegen, ob jedes im Vordergrund bleibt und wie jedes zugeschnitten ist. Ein Node, den du einer Szene hinzufügst, öffnet sich nicht mit den anderen. Siehe [Plug-in-Fenster](editor.md).
- Ob ihre Plug-in-Fenster gesperrt sind.

Alles andere wird geteilt: die übrigen Nodes und ihre Einstellungen, Verbindungen, Kanalrouting und MIDI-Zuweisungen. Ändere einen gemeinsamen Node in einer beliebigen Szene, speichere sie, und jede Szene übernimmt die Änderung. Ein Node mit Vary by Scene teilt weiterhin seine Kanäle und Verbindungen.

So erstellst du eine Szene:

1. Lade das Preset, von dem die neue Szene ausgehen soll.
2. Klicke für jedes Plug-in, das in der neuen Szene anders eingestellt sein soll, mit der rechten Maustaste darauf und wähle Vary by Scene.
3. Nimm die Änderungen für die neue Szene vor. Um einen Signalweg wegzulassen, schalte einen Node darauf stumm.
4. Wähle Save As Preset..., gib einen neuen Namen ein, wähle die Option Scene und klicke auf Save.

![Das Fenster Save Preset beim Sichern einer neuen Szene eines Gitarren-Rigs](images/save-preset@2x.png)

Vor dem Speichern zeigt das Fenster Save Preset an, welche anderen Szenen durch das Speichern aktualisiert werden, und nennt alle gemeinsamen Nodes, deren Einstellungen sich darin ändern. Ist eine Änderung nur für diese Szene gedacht, brich ab, klicke mit der rechten Maustaste auf den Node, wähle Vary by Scene und speichere erneut. Jede Szene behält dann ihre eigenen Einstellungen für diesen Node. Sie bleibt eine Szene, und die Szenen teilen weiterhin alles andere.

Um eine Szene zu ändern, lade sie, nimm deine Änderungen vor und speichere sie unter demselben Namen. Speicherst du über eine andere Szene, mit der sie teilt, wird diese Szene ersetzt und bleibt eine Szene. Ein Node, den du hinzufügst, erscheint auch in den anderen Szenen, dort umgangen, sodass sie gleich klingen, bis du ihn dort einschaltest. Ein umgangener Node reicht sein Eingangssignal weiterhin durch. Damit ein neuer Signalweg in den anderen Szenen still bleibt, schalte dort einen seiner Nodes stumm.

Damit eine Szene nicht mehr mit den anderen teilt, klicke im Fenster Save Preset mit der rechten Maustaste darauf und wähle Convert to Standalone Preset. Sie behält ihre aktuellen Einstellungen.

## Tasten und Programmnummern

Jedes Preset hat eine Taste, die es auswählt, solange das Panel oder Curves Menü geöffnet ist, und eine MIDI-Programmnummer. Standardmäßig folgen sie der Reihenfolge der Presets und ändern sich daher, wenn du Presets hinzufügst oder umbenennst. Um die Taste eines Presets festzulegen, klicke im Menüleisten-Panel oder im Fenster Save Preset mit der rechten Maustaste darauf und wähle Key. Um seine Programmnummer festzulegen, wähle Settings > Preferences..., dann den Tab MIDI, und klicke auf Program Numbers.... Siehe [Tastaturkurzbefehle](keyboard-shortcuts.md) und [MIDI-Steuerung](midi-control.md). Tasten kannst du Presets auch unter Settings > Preferences... im Tab Keyboard geben: Klicke auf Keys... neben Preset Keys.

## Ein Preset umbenennen oder löschen

Klicke im Fenster Save Preset mit der rechten Maustaste auf ein Preset, um es umzubenennen, in den Papierkorb zu legen oder im Finder anzuzeigen. Taste und Programmnummer eines Presets bleiben beim Umbenennen erhalten.

Presets sind `.filtergraph`-Dateien in `~/Library/Application Support/Curve/Presets/`, du kannst sie also auch im Finder verwalten.

## Ein Preset teilen

Klicke im Fenster Save Preset mit der rechten Maustaste auf das Preset, um es im Finder anzuzeigen. Diese Datei ist das ganze Preset. Du kannst sie also jemandem senden oder im [Curve Forum](https://tomderham.github.io/curve/forum/) veröffentlichen. Um ein Preset von jemand anderem zu verwenden, lege es in `~/Library/Application Support/Curve/Presets/`. Stelle vor dem Laden die Lautstärke leiser, da es für andere Geräte erstellt wurde.

Ein Preset enthält weder Plug-ins anderer Hersteller noch die Dateien, die es verwendet, etwa Impulsantworten, NAM-Modelle, Noten und Backing-Tracks. Gib an, welche es braucht. Wer es verwendet, installiert die Plug-ins und wählt die Dateien in den jeweiligen Plug-ins neu aus.
