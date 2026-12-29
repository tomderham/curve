# Einstellungen im Überblick

Das Menü Settings ist das Zahnrad oben rechts im [Menüleisten-Panel](menu-bar-panel.md) sowie das Untermenü Settings in Curves Menü oben links im Editor.

| Eintrag | Funktion |
|---|---|
| Audio Settings... | Audio- und MIDI-Geräte auswählen. Siehe [Audioeinstellungen und Geräte](audio-settings.md). |
| Plug-in Manager | Nach Plug-ins suchen und sie verwalten. Siehe [Erste Schritte](getting-started.md). |
| Preferences... | Öffnet das Fenster Preferences (siehe unten). |
| Restore Window Layout | Im Menü des Panels. Setzt die Plug-in-Fenster des Presets wieder so, wie sein Layout sie hat. Siehe [Fensterlayouts](editor.md). |
| Lock Plug-in Windows for This Preset | Im Menü des Panels. Sperrt die Plug-in-Fenster des Presets an ihrem Platz. Siehe [Plug-in-Fenster](editor.md). |
| Curve Help | Öffnet diese Anleitung. |
| Curve Forum | Öffnet das Curve Forum im Browser. Dort kannst du um Hilfe bitten, Presets teilen und Ideen vorschlagen. |
| About Curve | Zeigt Version und Lizenzangaben an. |
| Quit Curve | Beendet Curve und stoppt die Audioverarbeitung. |

## Einstellungen (Preferences)

Das Fenster Preferences hat fünf Tabs. Es kann geöffnet bleiben, während du Curve verwendest.

### Allgemein (General)

| Eintrag | Funktion | Standard |
|---|---|---|
| Open at Login | Startet Curve bei der Anmeldung. | |
| Prevent macOS from automatically sleeping | Verhindert, dass dein Mac bei Inaktivität in den Ruhezustand wechselt, solange Curve Audio verarbeitet. | Aus |
| Release audio interface when idle | Gibt das Interface nach 5 Sekunden Stille frei, damit AirPods auch dann automatisch umschalten können, wenn dein Preset einen virtuellen Audioeingang verwendet. Siehe [Audioeinstellungen](audio-settings.md). | Aus |
| Protect against sudden loud output | Begrenzt direkt nach einer Unterbrechung des Tons die Ausgabe von Curve auf etwa die vorherige Lautstärke und schaltet sie kurz stumm, wenn sie deutlich lauter bleibt, wie bei einer Rückkopplung. Nicht alles lässt sich sofort abfangen: Stell die Lautstärke daher vernünftig ein, vor allem mit Kopfhörern. | Ein |
| Show plug-in windows on all Spaces | Zeigt Plug-in-Fenster in jedem Space statt nur in dem, in dem sie liegen. | Aus |
| Show Dock Icon | Never, While a Window Is Open oder Always. While a Window Is Open umfasst den Editor und Plug-in-Fenster, auch ausgeblendete. Mit Dock-Symbol erscheint Curve auch im Befehl-Tab-Umschalter, und ein Klick auf das Symbol holt seine Plug-in-Fenster nach vorn, blendet sie ein, falls sie ausgeblendet sind, und ebenso den Editor, wenn er geöffnet ist. Ist kein Fenster geöffnet, öffnet es den Editor. Klicke mit der rechten Maustaste auf das Symbol für die Tasten für Editor und Plug-in-Fenster, die unten im Menüleisten-Panel stehen. | While a Window Is Open |
| Multi-Core Processing | Automatic oder Off. Bei einem aufwendigen Preset verarbeitet Automatic Plug-ins auf getrennten Zweigen gleichzeitig auf weiteren Kernen, zum Beispiel Instrumente mit eigenen Effekten. Plug-ins, die in einer Kette aufeinander folgen, wechseln sich weiterhin auf einem Kern ab. Off verarbeitet alles auf einem Kern. Siehe [Sehen, wie viel jeder Node beansprucht](editor.md). | Automatic |
| When a preset's plug-in windows are locked: Title bars show | Only the Name: Die Titelleiste jedes gesperrten Fensters zeigt seinen Namen, ohne die Tasten, sodass die Fenster bleiben, wie sie angeordnet wurden. Nothing: Gesperrte Plug-in-Fenster zeigen nur das Plug-in. Siehe [Plug-in-Fenster](editor.md). | Only the Name |
| When a preset's plug-in windows are locked: Show a backdrop behind them | Verdeckt den Schreibtisch hinter gesperrten Plug-in-Fenstern. | Ein |
| Unsaved changes to current preset: Save when Curve quits and restore on re-open | Behält ungespeicherte Änderungen am geladenen Preset, einschließlich Plug-in-Einstellungen, und stellt sie beim nächsten Öffnen von Curve wieder her. Die Preset-Datei wird nur geändert, wenn du sie speicherst, und die Änderungen werden verworfen, wenn ein anderes Preset geladen wird. Curve fragt vor dem Wiederherstellen nach, wenn es nicht sauber beendet wurde, wenn es ein anderes Preset öffnen sollte oder wenn das verwendete Interface ein anderes Standard-Preset hat. | Ein |
| Unsaved changes to current preset: Save backup every 5 minutes and restore on re-open after unexpected quit | Speichert sie zusätzlich, während Curve läuft, damit sie nach einem Absturz wiederhergestellt werden können. Einige wenige Plug-ins halten ihr Audio kurz an, während ihre Einstellungen gespeichert werden. | Aus |
| Auto-Check for App Updates | Sucht automatisch nach neuen Versionen. | Ein |
| Check for Updates... | Sucht jetzt nach einer neuen Version. | |
| Record audio diagnostics for 24 hours | Protokolliert, wie die Audioverarbeitung läuft, um die Ursache von Knacksern, Aussetzern oder Latenz zu finden. Schaltet sich nach 24 Stunden selbst aus. Show Log in Finder zeigt die Datei. Siehe [Fehlerbehebung](troubleshooting.md). | Aus |

### Menüleiste (Menu Bar)

| Eintrag | Funktion | Standard |
|---|---|---|
| Use legacy menu | Ein Klick auf das Menüleistensymbol öffnet Curves Menü statt des Panels. | Aus |
| Menu Bar Panel Shows | Welche Bereiche das Panel zeigt: Tools, Plug-ins, Output controls, Output volume, Output level meter sowie Tempo and transport. | Alle außer Tools sowie Tempo and transport |
| Panel Background | Frosted (same as macOS menus), Liquid Glass, das der Einstellung für Liquid Glass unter Systemeinstellungen > Erscheinungsbild folgt, oder Solid. | Frosted |
| Panel Appearance | Follow System, Light oder Dark. | Follow System |

Siehe [Das Menüleisten-Panel](menu-bar-panel.md).

### Dateien (Files)

| Eintrag | Funktion | Standard |
|---|---|---|
| Recordings | Wo der Audio Recorder Aufnahmen speichert und der Looper zuerst anbietet, Loops zu speichern. | Schreibtisch |
| Scores | Wo der Score Viewer zuerst sucht, wenn du Noten öffnest. | Dokumente |
| Backing Tracks | Wo der Player zuerst sucht, wenn du Titel hinzufügst. | Musik |
| Impulse Responses | Wo der IR Loader zuerst sucht, wenn du eine IR öffnest, und die IRs, durch die er springt, solange keine geöffnet ist. | Dokumente |
| NAM Models | Wo der NAM Loader zuerst sucht, wenn du ein Modell öffnest, und die Modelle, durch die er springt, solange keines geöffnet ist. | Dokumente |

Klicke auf Choose..., um einen Ordner auszuwählen. Gibt es einen gewählten Ordner nicht mehr, verwendet Curve den Standardordner. Siehe [Curve Plug-ins](curve-plugins.md).

### Tastatur (Keyboard)

| Eintrag | Funktion | Standard |
|---|---|---|
| Volume Keys | Lässt die Lautstärketasten der Tastatur Curves Ausgangslautstärke oder nur die Lautstärke von Interface Loopback (In) einstellen, für Interfaces ohne eigene Lautstärkeregelung. Siehe [Tastaturkurzbefehle](keyboard-shortcuts.md). | Aus |
| Show Volume Overlay | Zeigt Curves Lautstärke unter dem Ton-Symbol in der Menüleiste an, wenn die Lautstärketasten sie ändern. | Ein |
| Global Menu Shortcut | Legt eine Tastenkombination fest, die das Menüleisten-Panel von überall öffnet. Siehe [Tastaturkurzbefehle](keyboard-shortcuts.md). | Aus |
| Plug-in Windows Shortcut | Legt eine Tastenkombination fest, die die Plug-in-Fenster des Presets von überall ein- oder ausblendet. | Aus |
| Window Layout Shortcut | Legt eine Tastenkombination fest, die die Plug-in-Fenster des Presets von überall wieder so setzt, wie sein Fensterlayout sie hat. | Aus |
| Preset Keys | Klicke auf Keys..., um die Taste zu sehen, die jedes Preset auswählt, während das Panel oder Curves Menü offen ist, und um Presets eigene Tasten zu geben. Siehe [Tastaturkurzbefehle](keyboard-shortcuts.md). | Automatisch |

### MIDI

| Eintrag | Funktion | Standard |
|---|---|---|
| Program Change Selects Preset | Program Changes von einem Controller laden Presets. Siehe [MIDI-Steuerung](midi-control.md). | Aus |
| Program Numbers... | Gibt Presets eigene Programmnummern. | Automatisch |
| Next Preset Control, Previous Preset Control | Tasten an einem Controller, mit denen du durch die Presets schaltest. | |
| Clear Preset Controls | Entfernt beide Tastenzuweisungen. | |
| Show/Hide Windows, Restore Layout, Mono, Dim, Mute Output | Tasten an einem Controller, die die Plug-in-Fenster ein- oder ausblenden, sie wieder so setzen, wie das Fensterlayout sie hat, oder Curves Ausgabeschalter umschalten. Siehe [App-weite Bedienelemente](midi-control.md). | |
| Next Master, Previous Master | Tasten an einem Controller, die zum nächsten oder vorherigen [Master-Preset](master.md) wechseln. | |

Die MIDI-Zuweisungen des geladenen Presets findest du unter MIDI Mappings... im Menü des Editors. Siehe [MIDI-Steuerung](midi-control.md).
