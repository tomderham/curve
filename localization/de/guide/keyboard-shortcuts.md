# Tastaturkurzbefehle

## Das Menüleisten-Panel von überall öffnen

Der globale Kurzbefehl öffnet das [Menüleisten-Panel](menu-bar-panel.md), oder Curves Menü, wenn du das klassische Menü verwendest, auch dann, wenn eine andere App im Vordergrund ist. Er ist deaktiviert, bis du ihn einrichtest.

1. Wähle Settings > Preferences..., öffne den Tab Keyboard und klicke auf Change... neben Global Menu Shortcut.
2. Klicke auf Record Shortcut und drücke dann eine Tastenkombination mit Command, Option oder Control. Drücke Esc, um abzubrechen.
3. Klicke auf Save.

Klicke auf Reset to Default, um ⌥⇧C zu verwenden, oder auf Disable, um den Kurzbefehl auszuschalten.

## Plug-in-Fenster von überall ein- oder ausblenden

Der Plug-in Windows Shortcut blendet die Plug-in-Fenster des aktuellen Presets gemeinsam ein oder aus, auch wenn eine andere App im Vordergrund ist. Er ist deaktiviert, bis du ihn einrichtest: Klicke im Tab Keyboard auf Change... neben Plug-in Windows Shortcut und nimm dann wie oben einen Kurzbefehl auf. Er hat keinen Standardwert. Siehe [Plug-in-Fenster](editor.md).

## Das Fensterlayout von überall wiederherstellen

Der Window Layout Shortcut setzt die Plug-in-Fenster des aktuellen Presets wieder so, wie sein Fensterlayout sie hat, auch wenn eine andere App im Vordergrund ist. Er ist deaktiviert, bis du ihn einrichtest: Klicke im Tab Keyboard auf Change... neben Window Layout Shortcut und nimm dann wie oben einen Kurzbefehl auf. Er hat keinen Standardwert. Siehe [Plug-in-Fenster](editor.md).

## Curves Lautstärke mit den Lautstärketasten einstellen

Manche Audio-Interfaces haben keine Lautstärkeregelung, die macOS nutzen kann, daher bewirken die Lautstärketasten der Tastatur nichts. Curve kann die Tasten stattdessen für seine eigene Ausgangslautstärke verwenden.

1. Wähle Settings > Preferences..., öffne den Tab Keyboard und stelle Volume Keys auf When macOS Can't Control the Interface's Volume.
2. Wenn macOS fragt, gib Curve unter Systemeinstellungen > Datenschutz & Sicherheit > Bedienungshilfen Zugriff. Curve braucht ihn, um die Tasten abzufangen.

Curve zeigt dann wie macOS seine eigene Lautstärkeanzeige unter dem Ton-Symbol in der Menüleiste.

- Die Lautstärketasten schalten wie in macOS durch 16 Stufen. Halte Umschalt und Option zusammen mit einer Lautstärketaste für feinere Stufen.
- Die Stummtaste schaltet Curves Ausgang aus und wieder ein.

Curve übernimmt die Tasten nur, solange der Ausgang von macOS Curves Ausgabe-Interface ist und macOS die Lautstärke der Kanäle, über die Curve spielt, nicht einstellen kann. Dazu gehören Interfaces ganz ohne Lautstärkeregelung und Interfaces, deren Lautstärkeregelung in macOS nur einige ihrer Kanäle umfasst, nicht die, über die Curve spielt. Andernfalls funktionieren die Tasten wie gewohnt in macOS. Damit die Tasten immer Curves Lautstärke einstellen, wähle stattdessen Always.

Standardmäßig gilt Curves Lautstärke für alles, was Curve ausgibt, nach deinen Plug-ins. Um nur die Lautstärke des Audios von macOS und anderen Apps einzustellen, wähle im Menü unter Volume Keys Control Interface Loopback Volume. Die Tasten regeln dann nur den Node [Interface Loopback (In)](loopback.md), sodass Audio von Audio Input und von Instrument-Plug-ins in Curve seinen Pegel behält. Hat das Preset keinen verbundenen Node Interface Loopback (In), funktionieren die Tasten wie gewohnt in macOS. Wähle Control Curve's Output Volume, um zurückzuwechseln.

Curves Lautstärke gilt, wenn die Tasten sie einstellen, und wenn das Interface keine Lautstärke hat, die macOS einstellen kann, denn dann stellt der Regler im [Menüleisten-Panel](menu-bar-panel.md) sie ein. Sonst spielt Curve mit vollem Pegel. Curve merkt sie sich, wenn du es beendest. Bei voller Lautstärke bleibt das Audio unverändert.

Um die Anzeige auszublenden, schalte Show Volume Overlay im Tab Keyboard aus.

## Presets über die Tastatur wechseln

Solange das Menüleisten-Panel oder Curves Menü geöffnet ist, drücke eine Taste, um ein Preset auszuwählen. Die Taste wird neben jedem Preset angezeigt.

| Presets | Tasten |
|---|---|
| 1 bis 10 | 1 bis 0 |
| 11 bis 20 | Option mit 1 bis 0 |
| 21 bis 30 | Umschalt mit 1 bis 0 |

Drücke zum Beispiel den globalen Kurzbefehl und dann 2, um aus jeder App zu deinem zweiten Preset zu wechseln.

Standardmäßig folgen die Tasten der Reihenfolge, in der das Panel die Presets zeigt, sodass sich die Taste eines Presets ändert, wenn Presets hinzugefügt oder umbenannt werden. Um einem Preset eine eigene Taste zu geben, klicke im Menüleisten-Panel oder im Fenster Save Preset mit der rechten Maustaste darauf, wähle Key und dann eine Taste. Die übrigen Presets erhalten die restlichen Tasten. Wähle Automatic, from Its Place in the List, um zurückzuwechseln. Um die Tasten aller Presets in einer Liste zu sehen und festzulegen, wähle Settings > Preferences..., öffne den Tab Keyboard und klicke auf Keys... neben Preset Keys.

## Im Editor

| Taste | Aktion |
|---|---|
| ⌘N | Neues Preset, oder ein neues Master-Preset, während du den Master bearbeitest |
| ⌘S | Das Preset oder das Master-Preset unter seinem eigenen Namen speichern |
| ⇧⌘S | Save As Preset... oder Save Master Preset As... |
| Esc | Vom Master zurück zum Preset |

## Im Editor während MIDI Learn oder beim Zuschneiden

| Taste | Aktion |
|---|---|
| Esc | MIDI Learn beenden oder das Zuschneiden eines Plug-in-Fensters abschließen |
| Delete | Während MIDI Learn die Zuweisung für das ausgewählte Bedienelement entfernen |

Esc oder Return schließt das Zuschneiden auch im Plug-in-Fenster selbst ab, sofern das Plug-in die Taste nicht selbst verwendet. Siehe [Plug-in-Fenster](editor.md).
