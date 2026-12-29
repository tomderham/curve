# Fehlerbehebung

## Kein Ton oder einige Kanäle sind stumm

- Zeigt die Statusleiste unten im Editor eine Meldung in Orange, klicke darauf. Sie öffnet, was es behebt, zum Beispiel die Seite der Systemeinstellungen, auf der du Curve das Mikrofon oder die Aufnahme von Systemaudio erlaubst. Das Menüleisten-Panel zeigt dieselbe Warnung unter seiner Kopfzeile.
- Prüfe, ob die Nodes durchgehend bis zu Audio Output verbunden sind.
- Wenn sich der Node Interface Loopback (In) in einem Preset befindet, du ihn aber nicht verwendest, entferne ihn oder lass seine Pins unverbunden. Siehe [Loopback](loopback.md).
- Wenn du dein ausgewähltes Interface getrennt hast, bleibt Curve stumm, bis es wieder da ist, statt einen anderen Ausgang zu verwenden. Um ein anderes zu verwenden, wähle es in Audio Settings aus.
- Wenn der Ton bei einem aufwendigen Preset aussetzt, warte ein paar Sekunden: Wenn macOS von Curve kein Audio mehr anfordert, startet Curve das Interface neu und meldet das in der Statusleiste. Passiert es erneut, umgehe einige Plug-ins oder wähle in Audio Settings einen größeren Puffer.
- Prüfe, ob kein Node umgangen oder stummgeschaltet ist und ob die richtigen Kanäle in [Audio Settings](audio-settings.md) aktiviert sind.

## Curve Help meldet, dass der Inhalt nicht verfügbar ist

Curve Help öffnet sich nur, wenn sich Curve im Ordner „Programme“ befindet. Verschiebe die App dorthin und versuche es erneut.

## Ich finde Curve nach dem Öffnen nicht

Curve läuft in der Menüleiste und öffnet normalerweise keine Fenster. Klicke auf das Symbol in der Menüleiste und dann unten im Panel auf Show Editor. Standardmäßig erscheint Curve nur im Dock, solange der Editor oder ein Plug-in-Fenster geöffnet ist. Damit es dort bleibt, wähle Settings > Preferences... und stelle Show Dock Icon auf Always.

## Ein Klick auf Curves Menüleistensymbol bringt mich in einen anderen Space

Ist Show Dock Icon auf Never gestellt, hat Curve keine eigene Menüleiste. Solange es die aktive App ist, gehört die Menüleiste daher noch der App, die du zuvor verwendet hast. Ein Klick auf die Menüleiste aktiviert diese App wieder, und wenn unter Systemeinstellungen > Schreibtisch & Dock „Beim Programmwechsel Space auswählen, der geöffnete Fenster des Programms enthält“ aktiviert ist, wechselt macOS in den Space dieser App. Stelle Show Dock Icon unter Settings > Preferences... auf While a Window Is Open oder Always.

## Meine Änderungen an einem Preset sind weg

Curve speichert Änderungen nicht automatisch im Preset. Verwende Save As Preset... und ersetze das vorhandene Preset. Curve behält ungespeicherte Änderungen beim Beenden, aber beim Laden eines anderen Presets werden sie verworfen. Siehe [Presets](presets.md).

## Ein Plug-in fehlt im Menü

Wähle Settings > Plug-in Manager und klicke auf Scan for New Plug-ins. Siehe [Erste Schritte](getting-started.md).

Wird es rot am Ende der Liste im Plug-in Manager angezeigt, mit Scan failed als Kategorie, ist das Plug-in abgestürzt oder hat länger als 30 Sekunden zum Laden gebraucht, und Scans überspringen es nun. Klicke mit der rechten Maustaste darauf und wähle Retry Scan, oder wähle Remove from List, um den Eintrag zu entfernen. Um alle fehlgeschlagenen Plug-ins erneut zu versuchen, klicke auf More... und wähle Retry Failed Plug-ins.

## Ein Plug-in hat die falsche Anzahl an Pins

Klicke mit der rechten Maustaste auf seinen Node und wähle Configure Audio I/O.

## Die Samplerate ändert sich ständig

Möglicherweise ändert eine andere App die Samplerate der Hardware. Damit Curve sie zurücksetzt, aktiviere Always enforce sample rate in [Audio Settings](audio-settings.md).

## Die Statusleiste zeigt Released while idle

Release audio interface when idle ist aktiviert, und Curve hat das Interface freigegeben, weil nichts abgespielt wurde. Sobald Ton beginnt, übernimmt Curve das Interface wieder. Siehe [Audioeinstellungen und Geräte](audio-settings.md).

## Ein Plug-in bleibt aktiv, obwohl es umgangen ist

Manche Plug-ins haben einen eigenen Bypass, den die Bypass-Taste an ihrem Node verwendet, reagieren aber nicht darauf. Die Taste zeigt das Plug-in dann als umgangen an, während es weiter verarbeitet. Klicke mit der rechten Maustaste auf den Node und wähle Use Curve's Bypass: Curve umgeht das Plug-in dann selbst. Siehe [Node-Menü](editor.md).

## Der Ton knackt bei einem aufwendigen Preset

Klicke mit der rechten Maustaste auf den Hintergrund des Editors und wähle Show Processing Load, um zu sehen, welche Plug-ins am meisten beanspruchen. Prüfe, ob Multi-Core Processing in den Preferences auf Automatic steht. Es verteilt Plug-ins auf getrennten Zweigen auf mehrere Kerne, doch Plug-ins, die in einer Kette aufeinander folgen, wechseln sich weiterhin auf einem Kern ab. Eine lange Kette aufwendiger Plug-ins kann also trotzdem zu viel sein. Eine größere Puffergröße in den [Audio Settings](audio-settings.md) gibt jedem Plug-in mehr Zeit, auf Kosten der Latenz. Siehe [Sehen, wie viel jeder Node beansprucht](editor.md).

## Ein Plug-in knackt oder stürzt nur mit Multi-Core Processing ab

Einige ältere Plug-ins funktionieren nicht, wenn zwei Kopien von ihnen gleichzeitig laufen. Klicke mit der rechten Maustaste auf den Node des Plug-ins und wähle Exclude from Multi-Core Processing. Damit bleibt jede Kopie davon auf einem Kern. Hilft das nicht, stelle Multi-Core Processing in den Preferences auf Off.

## Ich finde die Ursache von Knacksern, Aussetzern oder Latenz nicht

Schalte in den Preferences Record audio diagnostics for 24 hours ein, verwende Curve, bis das Problem auftritt, und notiere dir die Uhrzeit. Klicke auf Show Log in Finder, um das Protokoll zu sehen. Es führt jeden Block auf, den Curve nicht rechtzeitig fertigstellte, mit den Plug-ins, die am längsten brauchten, außerdem jedes Mal, wenn macOS Curve zu spät aufrief oder dem [Loopback](loopback.md) die Daten ausgingen, die Latenz des Interfaces und jedes Plug-ins sowie die Verteilung der Arbeit auf die Kerne. Ist zu dieser Zeit nichts aufgeführt, kam Curve mit. Prüfe dann die Plug-ins selbst, das Interface und seine Kabel sowie andere Apps.

Das Protokoll bleibt auf deinem Mac, sofern du es niemandem sendest. Es nennt deine Audiogeräte, Presets und Plug-ins, enthält aber kein Audio. Wenn du ein Problem meldest, hänge das Protokoll an und gib an, wann das Problem auftrat.

## Ein Plug-in schaltet sich mit Bypass Effects nicht aus

Bypass Effects umgeht nur Effekte. Audioquellen wie Instrumente, der Player und der Looper sowie Meter laufen weiter, da sie beim Umgehen nur verstummen würden. Um eines davon auszuschalten, verwende seinen eigenen Schalter.

## AirPods schalten nicht automatisch um

Prüfe, ob in deinem Preset etwas mit einem Node Audio Input verbunden ist. macOS schaltet AirPods nicht um, solange Curve einen Audioeingang geöffnet hat. Trenne die Verbindung also, wenn du sie nicht brauchst. Um zu hören, was dein Mac abspielt, verwende stattdessen den Node Interface Loopback (In). Wenn du Audio Input mit einem virtuellen Gerät wie BlackHole brauchst, wähle Settings > Preferences... und aktiviere Release audio interface when idle. Siehe [Audioeinstellungen und Geräte](audio-settings.md).

## Die Lautstärketasten ändern Curves Lautstärke nicht

- Prüfe, dass Volume Keys im Tab Keyboard von Settings > Preferences... nicht auf Off steht.
- Wenn der Tab Keyboard Allow Accessibility Access... anzeigt, klicke darauf und schalte Curve unter Bedienungshilfen ein. Ist Curve dort schon eingeschaltet, schalte es aus und wieder ein.
- Mit When macOS Can't Control the Interface's Volume behält macOS die Tasten, wenn macOS die Lautstärke der Kanäle, über die Curve spielt, einstellen kann oder wenn der Ausgang von macOS nicht Curves Ausgabe-Interface ist. Schalte in Audio Settings Force macOS system output to this interface ein oder wähle Always. Siehe [Tastaturkurzbefehle](keyboard-shortcuts.md).
- Mit Control Interface Loopback Volume übernimmt Curve die Tasten nur, solange das Preset einen verbundenen Node Interface Loopback (In) hat. Siehe [Loopback](loopback.md).

## Curve reagiert nicht auf meinen MIDI-Controller

Prüfe, ob der Controller unter den MIDI-Eingängen in Audio Settings aktiviert ist und ob die Zuweisung mit dem Preset gespeichert wurde. Siehe [MIDI-Steuerung](midi-control.md).

## Nichts davon hilft

Frage im [Curve Forum](https://tomderham.github.io/curve/forum/). Du findest es auch im Menü Settings unter Curve Forum. Beschreibe, was passiert ist, welche Versionen von Curve und macOS du hast und welches Audiointerface und welche Plug-ins du verwendest. Lesen kann das Forum jeder. Zum Schreiben brauchst du ein kostenloses Konto.
