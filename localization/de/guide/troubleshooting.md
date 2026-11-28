# Fehlerbehebung

## Kein Ton oder einige Kanäle sind stumm

- Prüfe, ob die Nodes durchgehend bis zu Audio Output verbunden sind.
- Wenn sich der Node Interface Loopback (In) in einem Preset befindet, du ihn aber nicht verwendest, entferne ihn oder lass seine Pins unverbunden. Siehe [Loopback](loopback.md).
- Wenn du dein ausgewähltes Interface getrennt hast, bleibt Curve stumm, bis es wieder da ist, statt einen anderen Ausgang zu verwenden. Um ein anderes zu verwenden, wähle es in Audio Settings aus.
- Prüfe, ob kein Node umgangen oder stummgeschaltet ist und ob die richtigen Kanäle in [Audio Settings](audio-settings.md) aktiviert sind.

## Curve Help meldet, dass der Inhalt nicht verfügbar ist

Curve Help öffnet sich nur, wenn sich Curve im Ordner „Programme“ befindet. Verschiebe die App dorthin und versuche es erneut.

## Ich finde Curve nach dem Öffnen nicht

Curve läuft in der Menüleiste und öffnet normalerweise keine Fenster. Klicke auf das Symbol in der Menüleiste und dann unten im Panel auf Show Editor. Standardmäßig erscheint Curve nur im Dock, solange der Editor oder ein Plug-in-Fenster geöffnet ist. Damit es dort bleibt, wähle Settings > Preferences... und stelle Show Dock Icon auf Always.

## Ein Klick auf Curves Menüleistensymbol bringt mich in einen anderen Space

Ist Show Dock Icon auf Never gestellt, hat Curve keine eigene Menüleiste. Solange es die aktive App ist, gehört die Menüleiste daher noch der App, die du zuvor verwendet hast. Ein Klick auf die Menüleiste aktiviert diese App wieder, und wenn unter Systemeinstellungen > Schreibtisch & Dock „Beim Wechseln zu einem Programm zu einem Space mit offenen Fenstern des Programms wechseln“ aktiviert ist, wechselt macOS in den Space dieser App. Stelle Show Dock Icon unter Settings > Preferences... auf While a Window Is Open oder Always.

## Meine Änderungen an einem Preset sind weg

Curve speichert Änderungen nicht automatisch im Preset. Verwende Save As Preset... und ersetze das vorhandene Preset. Curve behält ungespeicherte Änderungen beim Beenden, aber beim Laden eines anderen Presets werden sie verworfen. Siehe [Presets](presets.md).

## Ein Plug-in fehlt im Menü

Wähle Settings > Plug-in Manager und klicke auf Scan for New Plug-ins. Siehe [Erste Schritte](getting-started.md).

Wird es rot am Ende der Liste im Plug-in Manager angezeigt, mit Scan failed als Kategorie, ist das Plug-in abgestürzt oder hat länger als 30 Sekunden zum Laden gebraucht, und Scans überspringen es nun. Klicke mit der rechten Maustaste darauf und wähle Retry Scan, oder wähle Remove from List, um den Eintrag zu entfernen.

## Ein Plug-in hat die falsche Anzahl an Pins

Klicke mit der rechten Maustaste auf seinen Node und wähle Configure Audio I/O.

## Die Samplerate ändert sich ständig

Möglicherweise ändert eine andere App die Samplerate der Hardware. Damit Curve sie zurücksetzt, aktiviere Always enforce sample rate in [Audio Settings](audio-settings.md).

## Die Statusleiste zeigt Released while idle

Release audio interface when idle ist aktiviert, und Curve hat das Interface freigegeben, weil nichts abgespielt wurde. Sobald Ton beginnt, übernimmt Curve das Interface wieder. Siehe [Audioeinstellungen und Geräte](audio-settings.md).

## Ein Plug-in bleibt aktiv, obwohl es umgangen ist

Manche Plug-ins haben einen eigenen Bypass, den die Bypass-Taste an ihrem Node verwendet, reagieren aber nicht darauf. Die Taste zeigt das Plug-in dann als umgangen an, während es weiter verarbeitet. Klicke mit der rechten Maustaste auf den Node und wähle Use Curve's Bypass: Curve umgeht das Plug-in dann selbst. Siehe [Node-Menü](editor.md).

## Ein Plug-in schaltet sich mit Bypass Effects nicht aus

Bypass Effects umgeht nur Effekte. Audioquellen wie Instrumente, der Player und der Looper sowie Meter laufen weiter, da sie beim Umgehen nur verstummen würden. Um eines davon auszuschalten, verwende seinen eigenen Schalter.

## AirPods schalten nicht automatisch um

Wähle Settings > Preferences... und aktiviere Release audio interface when idle. Siehe [Audioeinstellungen und Geräte](audio-settings.md).

## Die Lautstärketasten ändern Curves Lautstärke nicht

- Prüfe, dass Volume Keys im Tab Keyboard von Settings > Preferences... nicht auf Off steht.
- Wenn der Tab Keyboard Allow Accessibility Access... anzeigt, klicke darauf und schalte Curve unter Bedienungshilfen ein. Ist Curve dort schon eingeschaltet, schalte es aus und wieder ein.
- Mit When macOS Can't Control the Interface's Volume behält macOS die Tasten, wenn macOS die Lautstärke der Kanäle, über die Curve spielt, einstellen kann oder wenn der Ausgang von macOS nicht Curves Ausgabe-Interface ist. Schalte in Audio Settings Force macOS system output to this interface ein oder wähle Always. Siehe [Tastaturkurzbefehle](keyboard-shortcuts.md).
- Mit Control Interface Loopback Volume übernimmt Curve die Tasten nur, solange das Preset einen verbundenen Node Interface Loopback (In) hat. Siehe [Loopback](loopback.md).

## Curve reagiert nicht auf meinen MIDI-Controller

Prüfe, ob der Controller unter den MIDI-Eingängen in Audio Settings aktiviert ist und ob die Zuweisung mit dem Preset gespeichert wurde. Siehe [MIDI-Steuerung](midi-control.md).
