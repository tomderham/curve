# Erste Schritte mit Curve

Curve benötigt macOS Sonoma 14.2 oder neuer auf Apple Silicon oder Intel.

## Curve installieren

1. Lade Curve von der [neuesten Version](https://github.com/tomderham/curve/releases/latest/download/Curve_Installer.dmg) herunter.
2. Öffne das Disk-Image und ziehe `Curve.app` auf den Ordner „Programme“ daneben.
3. Öffne Curve aus deinem Ordner „Programme“. Öffnest du die App stattdessen aus dem Disk-Image, bietet Curve an, sich selbst dorthin zu verschieben: Klicke auf Move to Applications.

Curve läuft in der Menüleiste. Das Editorfenster öffnet sich beim ersten Start. Danach startet Curve ohne geöffnete Fenster und erscheint nur im Dock, solange der Editor oder ein Plug-in-Fenster geöffnet ist.

Klicke auf Curves Symbol in der Menüleiste, um das [Menüleisten-Panel](menu-bar-panel.md) zu öffnen. Dort wechselst du Presets und öffnest den Editor. Curves Menü ist das Menüsymbol oben links im Editorfenster. Die Einstellungen wie Audio Settings... und Preferences... findest du im Untermenü Settings und im Zahnradmenü oben rechts im Panel.

## Nach Plug-ins suchen

Überspringe diesen Schritt, wenn du nur die integrierten Plug-ins von macOS wie AUNBandEQ oder [Curves eigene Plug-ins](curve-plugins.md) verwenden möchtest.

Beim ersten Öffnen bietet Curve an, die Plug-ins zu scannen, die schon auf deinem Mac sind: Klicke auf Scan Now. Um später oder erneut zu scannen:

1. Wähle Settings > Plug-in Manager.
2. Klicke auf Scan for New Plug-ins. Damit wird nach AU-, VST3- und LV2-Plug-ins gesucht, wobei ein Format übersprungen wird, wenn davon keine installiert sind. Das kann eine Weile dauern, und macOS fragt möglicherweise, ob Curve auf Ordner zugreifen darf, die von Plug-ins verwendet werden.
3. Schließe das Fenster.

Daneben bietet More... weitere Optionen, etwa das Leeren der Liste. Unter Plug-in Formats kannst du ein Format abwählen, das du nicht verwendest, zum Beispiel VST3, wenn du nur AU-Plug-ins nutzt: Seine Plug-ins werden aus der Liste entfernt, und bei der Suche wird es ausgelassen. Presets, die eines davon verwenden, laden es weiterhin, und die integrierten AUs von macOS bleiben immer erhalten. Wähle es wieder an, um danach zu suchen.

Wenn Plug-ins installiert, aktualisiert oder entfernt werden, auch während Curve läuft, fragt Curve, ob die Liste aktualisiert werden soll, damit sie nicht veraltet. Klicke auf Update List, um nur die geänderten zu durchsuchen. Ist darunter ein Plug-in, das du seit dem Start von Curve verwendet hast, bietet Curve anschließend einen Neustart an, denn macOS führt bis zum Beenden von Curve die zuerst geladene Version weiter aus. Damit Curve nicht mehr fragt, wähle in More... die Option Ask When Plug-ins Change ab.

## Audiogeräte auswählen

1. Wähle Settings > Audio Settings...
2. Wähle das Ausgabe-Interface und, sofern du kein [Loopback](loopback.md) verwendest, das Eingabe-Interface. Solange es kein Ausgabe-Interface gibt, steht in der Statusleiste unten im Editor No audio interface: Klicke darauf, um Audio Settings zu öffnen.
3. Wähle die gewünschten Kanäle sowie Samplerate und Puffergröße.
4. Wenn du MIDI verwendest, wähle deine MIDI-Interfaces aus.
5. Schließe das Fenster.

## Dein erstes Preset erstellen

Ein Preset ist eine Kette verbundener Nodes im Editor. Wenn der Editor nicht geöffnet ist, klicke unten im Menüleisten-Panel auf Show Editor.

1. Du siehst die Nodes Audio Input, Interface Loopback (In) und Audio Output mit grauen Pins für die aktivierten Kanäle.
2. Klicke mit der rechten Maustaste auf den Hintergrund des Editors und wähle ein Plug-in aus. Sein Node erscheint mit Eingängen oben und Ausgängen unten. Oder klicke oben links im Editor auf das + und suche eins.
3. Ziehe von einem grauen Pin des Eingangs-Nodes zu einem Eingangs-Pin des Plug-ins.
4. Ziehe von den Ausgangs-Pins des Plug-ins zum Node Audio Output.
5. Doppelklicke auf den Plug-in-Node, um sein Fenster zu öffnen und es anzupassen.
6. Wähle Save As Preset... in Curves Menü und gib dem Preset einen Namen.

Mehr braucht ein Preset nicht. Wenn du nach jedem Preset dieselbe Kopfhörer- oder Lautsprecherkorrektur oder andere Plug-ins haben möchtest, kannst du deine Presets später mit einem Master-Node statt direkt mit Audio Output verbinden. Siehe [Der Master](master.md).

Wenn ein Preset den Node Interface Loopback (In) nicht verwendet, entferne ihn oder lass zumindest seine Pins unverbunden. Sonst kann er deinen Ton stummschalten.

Sei vorsichtig mit ungewöhnlichem Routing. Curve bietet einen gewissen Schutz vor Rückkopplungen, aber eine falsche Konfiguration kann trotzdem Geräte oder dein Gehör schädigen.

## Einrichtung abschließen

- Beim ersten Öffnen fragt Curve, ob es bei der Anmeldung geöffnet werden soll. Um das später zu ändern, wähle Settings > Preferences... und schalte Open at Login ein oder aus.
- Die automatische Suche nach Updates ist standardmäßig aktiviert. Um sie auszuschalten, wähle Settings > Preferences... und deaktiviere Auto-Check for App Updates.

## Nächste Schritte

- [Das Menüleisten-Panel](menu-bar-panel.md)
- [Presets](presets.md)
- [Der Master](master.md)
- [Kopfhörer-EQ und Korrektur](eq-and-autoeq.md)
- [Loopback und Systemaudio](loopback.md)
