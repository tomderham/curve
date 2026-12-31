# Der Editor

Der Editor zeigt dein Preset als Graph aus Nodes. Der Ton fließt von den Ausgängen eines Nodes, unten am Node, zu den Eingängen des nächsten Nodes, oben am Node. Um ihn zu öffnen, klicke im [Menüleisten-Panel](menu-bar-panel.md) auf Show Editor. Um ihn zu schließen, klicke auf die Schließen-Taste oder auf Hide Editor. Die Audioverarbeitung läuft in beiden Fällen weiter.

Die Statusleiste unten im Editor gibt Hinweise und beschreibt, was sich gerade unter dem Mauszeiger befindet. Bei einem Plug-in zeigt sie auch Hersteller und Format, zum Beispiel AudioUnit oder VST3. Links zeigt sie Ausgabe-Interface, Samplerate, Puffergröße und Plug-in-Latenz und weist darauf hin, wenn Mono, Dim, Mute oder Bypass Effects aktiv ist oder wenn Curve das Interface freigegeben hat, weil nichts abgespielt wird. Hält etwas Curve davon ab, zu hören, was es hören soll, steht das dort stattdessen in Orange: zum Beispiel kein Audio-Interface, oder macOS erlaubt Curve das Mikrofon oder die Aufnahme von Systemaudio nicht. Klicke darauf, um zu öffnen, was es behebt: Audio Settings oder die Seite der Systemeinstellungen, auf der du Curve erlaubst. Der betroffene Node Audio Input oder Interface Loopback (In) ist orange umrandet, und wenn du auf ihn zeigst, steht dort, warum.

## Einen Node hinzufügen

Klicke oben links im Editor auf das +, oder klicke mit der rechten Maustaste auf den Hintergrund des Editors und wähle Search Plug-ins..., um ein Plug-in nach Namen zu suchen. Tippe einen Teil seines Namens, seines Herstellers oder seiner Gruppe ein, etwa reverb oder Effects. Klicke auf ein Plug-in in der Liste oder drücke den Zeilenschalter, um das ausgewählte hinzuzufügen. Mit den Pfeiltasten nach oben und unten bewegst du dich durch die Liste, mit Esc schließt du sie. Über das + wird der Node an einer freien Stelle im Graphen platziert, über das Kontextmenü dort, wo du geklickt hast.

Klicke mit der rechten Maustaste auf den Hintergrund des Editors und wähle dann aus:

- **Audio I/O:** die Nodes für Audioeingang, Audioausgang und Interface Loopback (In).
- **MIDI I/O:** die Nodes für MIDI-Eingang und -Ausgang.
- **Curve Plug-ins:** [Curves integrierte Plug-ins](curve-plugins.md).
- **Deine gescannten Plug-ins:** unter diesen Menüs aufgeführt, nach Hersteller geordnet.

Du kannst auch eine Plug-in-Datei oder eine [Kopfhörer-EQ und Korrektur](eq-and-autoeq.md) auf das Editorfenster ziehen.

## Werkzeuge (Tools)

Curves Tools, also Transport, Score Viewer und Music Remote, verarbeiten kein Audio und sind daher keine Nodes, die du verbindest. Die Tools des Presets erscheinen als Chips in einer Leiste unterhalb der oberen Leiste. Doppelklicke auf eines oder klicke auf seine Fenstertaste, um sein Fenster zu öffnen, und klicke erneut auf die Taste, um es zu schließen. Klicke mit der rechten Maustaste darauf für sein Menü. Siehe [Curve Plug-ins](curve-plugins.md).

## Nodes verbinden

Ziehe von einem Pin eines Nodes zu einem Pin eines anderen. Audio-Pins sind grau, MIDI-Pins bernsteinfarben. Du kannst beliebige Ketten aufbauen.

Um einen Klang aufzuteilen, verbinde einen Ausgang mit mehreren Eingängen: Jeder bekommt denselben Klang. Um Klänge zu mischen, verbinde mehrere Ausgänge mit demselben Eingang: Sie werden addiert. Der Graph gleicht die Eingänge eines Nodes zeitlich an und verzögert die früheren Wege, um die Latenz jedes Plug-ins auszugleichen, sodass parallele Wege im Takt bleiben, wo sie zusammenkommen. Was du live spielst, über Audio Input oder auf einem MIDI-Instrument, wartet nicht auf die Latenz anderer Klänge, etwa eines Backing-Tracks durch Pitch, und wird davon nicht verzögert. Curve zeigt dann zwei Plug-in-Latenzen: die deines Live-Klangs und die längste aller anderen Klänge. Zeige auf ein Plug-in, um zu sehen, wie viel Latenz es hinzufügt und wie spät der Klang bis zu dieser Stelle der Kette ist (total). Zeige auf einen Audio Output, um zu sehen, wie spät der Klang dort ankommt. Klänge, die an getrennte Audio-Output-Nodes gehen, werden nicht aneinander angeglichen. Soll er warten, klicke mit der rechten Maustaste auf das Plug-in mit der Latenz und wähle Delay Live Sound to Match. Um eine Mischung mit einem Fader und einer Stummschaltung zu steuern oder viele Quellen über einen Punkt mit vielen Zielen zu verbinden, verbinde sie alle mit einem [Gain](curve-plugins.md)-Node und verbinde dessen Ausgang weiter. Bei 0 dB gibt er die Mischung unverändert weiter.

Ist bei einem Stereo-Eingang nur einer der Pins verbunden, geben NAM Loader, IR Loader, Reverb, Digital Delay, Granular, Rotary, Resonator und Widener diesen Klang auf beiden Seiten wieder; für eine Gitarre genügt also eine Verbindung. Verbinde für Stereo auch den anderen Pin. Andere Plug-ins geben ihn nur auf seiner eigenen Seite wieder.

Aufeinanderfolgende Kanäle zwischen denselben zwei Nodes, etwa ein Stereopaar, werden als eine dickere Linie dargestellt, die sich zu jedem Pin hin verzweigt. Die Kanäle bleiben getrennt, es wird nichts heruntergemischt. Ziehe die Linie, um jeweils einen Kanal neu zu verbinden.

## Nodes anordnen

Ziehe einen Node, um ihn zu verschieben. Nodes rasten in einem Raster ein, sodass ausgerichtete Nodes gerade Verbindungen erhalten. Halte beim Ziehen die Option-Taste gedrückt, um einen Node frei zu platzieren. Ziehst du ihn danach ohne Option erneut, rastet er wieder im Raster ein.

Um in einer Kette Platz zu schaffen, zum Beispiel für einen neuen Node, halte beim Ziehen eines Nodes die Umschalttaste gedrückt: Die Nodes, die er speist, bewegen sich mit, sodass der Rest der Kette seine Abstände behält. In welche Richtung die Kette auch verläuft, es kommen nur Nodes mit, die über ihre Haupteingänge gespeist werden. Ein Node, den die Kette über einen Sidechain-Eingang speist, und alles, was danach kommt, bleibt an seinem Platz.

Um den gesamten Graphen nach Signalfluss anzuordnen, klicke mit der rechten Maustaste auf den Hintergrund und wähle Tidy Up Layout. Braucht der Graph mehr Platz, wird das Fenster passend vergrößert, bis zur Größe deines Bildschirms. Undo Tidy Up stellt dann dein Layout und die Fenstergröße wieder her, bis du das nächste Mal einen Node verschiebst.

## Sehen, wie viel jeder Node beansprucht

Klicke mit der rechten Maustaste auf den Hintergrund und wähle Show Processing Load. Jeder Node zeigt dann, wie viel von der Pufferzeit des Audio-Interfaces seine Verarbeitung beansprucht, als Zahl und als Balken an seiner Unterkante. Grün steht für weniger als ein Viertel, Orange für weniger als die Hälfte und Rot für mehr. Die Statusleiste zeigt die Last des Presets, die Last seiner längsten Kette, also das Mindeste, was das Preset beansprucht, und auf wie vielen Kernen es läuft. Während du den Master bearbeitest, zeigt sie stattdessen die des Masters. Wähle Show Processing Load erneut, um die Anzeige auszublenden.

Wenn der Ton bei einem aufwendigen Preset knackt, siehst du so, welche Plug-ins du dir ansehen solltest. Mit eingeschaltetem Multi-Core Processing teilen sich Plug-ins auf getrennten Zweigen die Arbeit auf mehreren Kernen. Ein Preset kann so mehr als einen Kern auslasten, solange keine einzelne Kette mehr als einen beansprucht. Siehe [Einstellungen im Überblick](settings.md).

Wenn Plug-ins innerhalb weniger Sekunden mehrere Aussetzer verursachen, nennt die Statusleiste das Plug-in, das die meiste Zeit braucht. Bei Guitar Amp, Bass Amp, Drive und Saturation kannst du dort auf **Set Oversampling to Low** klicken. Wähle bei anderen einen größeren Puffer in Audio Settings oder umgehe das Plug-in.

## Einen Node umgehen

Klicke auf die Ein/Aus-Taste am Node. Klicke erneut darauf, um den Node wieder zu aktivieren. Du kannst auch mit der rechten Maustaste auf den Node klicken und Bypass wählen.

Ein umgangener Node reicht sein Eingangssignal direkt durch und blendet dabei über 15 ms über, damit es nicht knackt. Hat ein Plug-in einen eigenen Bypass, wird stattdessen dieser verwendet. Bleibt ein solches Plug-in beim Umgehen aktiv, klicke mit der rechten Maustaste auf seinen Node und wähle Use Curve's Bypass.

## Einen Node stummschalten

Klicke mit der rechten Maustaste auf den Node und wähle Mute. Ein stummgeschalteter Node gibt nichts weiter und wird nicht verarbeitet. Er unterbricht so den Signalweg, auf dem er liegt, während ein umgangener Node sein Eingangssignal direkt durchreicht. Er ist abgeblendet, mit gestricheltem Rahmen und roten Kreuzen an seinen Ausgängen. Um die Stummschaltung aufzuheben, klicke auf seine Ein/Aus-Taste oder wähle erneut Mute. In [Szenen](presets.md) hat jede Szene ihren eigenen Zustand.

## Obere Leiste

Oben im Editor findest du:

- **Curves Menü** ganz links.
- **Das Schloss**, das die Plug-in-Fenster des Presets sperrt. Siehe Plug-in-Fenster weiter unten.
- **Tempo und Transport**, siehe unten.
- **Mono, Dim, Mute und die Lautstärke** rechts, wie im Bereich Output des Panels. Siehe [Das Menüleisten-Panel](menu-bar-panel.md).

## Tempo und Transport

Mit den Tempo- und Transportreglern in der oberen Leiste des Editors legst du das Tempo fest, dem tempo-synchronisierte Plug-ins wie Delays folgen, und startest und stoppst den Transport für Plug-ins, die mit dem Host mitspielen, etwa Drumcomputer.

- Um das Tempo festzulegen, klicke darauf und gib einen Wert ein, oder klicke mindestens zweimal im Takt auf Tap.
- Um die Taktart festzulegen, klicke neben dem Tempo darauf und wähle eine aus, von 2/2 bis 15/8. Sie ist 4/4, solange du keine andere wählst.
- Klicke auf die Wiedergabetaste, um den Transport am Anfang von Takt 1 zu starten, und erneut, um ihn zu stoppen.

Tempo und Taktart werden mit dem Preset gespeichert, und in [Szenen](presets.md) hat jede Szene ihre eigenen. Plug-ins, die den Takten des Hosts folgen, verwenden die Taktart, und der Looper und das Metronome zählen ihre Schläge darin. Der Transport wird nicht gespeichert und ist beim Start von Curve gestoppt.

## Das Fenster eines Plug-ins öffnen

Doppelklicke auf den Node oder klicke auf seine Fenstertaste. Die Taste ist blau, solange das Fenster geöffnet ist: Klicke erneut darauf, um das Fenster zu schließen.

Welche Fenster sich beim Laden des Presets öffnen, auch wenn der Editor geschlossen ist, und wo, ist das Fensterlayout des Presets. Siehe Fensterlayouts weiter unten.

## Plug-in-Fenster

Die Plug-in-Fenster eines Presets kommen gemeinsam nach vorn, wenn es geladen wird oder die Szene wechselt.

- **Gemeinsam aus- und einblenden:** Klicke im [Menüleisten-Panel](menu-bar-panel.md) auf Hide Plug-in Windows oder verwende den Plug-in Windows Shortcut ([Tastaturkurzbefehle](keyboard-shortcuts.md)) oder eine [MIDI-Steuerung](midi-control.md).
- **Anordnen:** Klicke auf die Fensterlayout-Taste neben dem Schloss in der oberen Leiste des Editors und wähle Arrange Plug-in Windows, um sie auf ihrem Bildschirm ordentlich in Reihen anzuordnen.
- **Ausrichten:** Lässt du ein Fenster wenige Punkte von einer Ausrichtung entfernt los, rastet es ein: bündig am Fenster daneben, darüber oder darunter, auf einer Linie mit dessen Kanten oder an den Bildschirmrändern bzw. direkt unter der Menüleiste. Wenn du die Größe eines Fensters änderst, rasten die gezogenen Kanten genauso ein, sofern das Plug-in diese Größe haben kann. Fenster richten sich mit ihren Titelleisten aus, die gesperrte Fenster behalten, um ihre Namen zu zeigen, sodass ein Layout nach dem Sperren genauso aussieht. Ist eingestellt, dass die Titelleisten gesperrter Fenster nichts zeigen (Nothing), richten sich Fenster stattdessen nach ihrem Inhalt aus, sodass ein Layout bündig ist, sobald es gesperrt ist, und du kannst die Titelleiste eines Fensters unter das Fenster darüber schieben.
- **Eines im Vordergrund halten:** Klicke mit der rechten Maustaste auf seinen Node und wähle Keep Plug-in Window on Top. Es bleibt über den Fenstern anderer Apps. Das gehört zum Fensterlayout.
- **Eines zuschneiden:** Um nur einen Teil eines Plug-ins zu zeigen, etwa um auf der Bühne seinen Preset-Browser wegzulassen, klicke mit der rechten Maustaste auf seinen Node und wähle Crop Plug-in Window. Ziehe die Fensterkanten nach innen, um das Plug-in zuzuschneiden, das an seinem Platz bleibt, oder nach außen, um mehr davon zu zeigen. Während des Zuschneidens hat der Editor einen farbigen Rahmen und der Node ist umrandet, wie bei MIDI Learn. Zum Abschließen drücke Esc im Editor oder wähle Done Cropping Plug-in Window. Das Plug-in selbst ändert sich nicht. Um den Zuschnitt später zu ändern, wähle Change Plug-in Window Crop. Um ihn rückgängig zu machen, wähle Remove Plug-in Window Crop. Der Zuschnitt gehört wie die Position des Fensters zum Fensterlayout. Ein Plug-in, dessen Größe sich ändern lässt, bleibt in der Größe veränderbar, mit demselben zugeschnittenen Anteil. Gesperrte Fenster lassen sich nicht zuschneiden: Entsperre sie zuerst.
- **Nur ausgewählte Bedienelemente zeigen:** Die Fenster mancher Plug-ins, etwa von Verstärkersimulationen, sind zu groß, um sie live neben anderen zu verwenden. Klicke mit der rechten Maustaste auf den Node und wähle Plug-in Window Shows und dann Custom Controls. Das Fenster zeigt dann nur wenige Bedienelemente als Curves eigene Regler, Schalter und Listen, neben einem Fußschalter, der das Plug-in umgeht.
  - **Bedienelemente auswählen:** Curve wählt für den Anfang einige aus, etwa Pegel, Klangregler oder die Makros eines Instruments. Um sie zu ändern, klicke auf das + hinter den Bedienelementen, oder klicke mit der rechten Maustaste auf das Fenster und wähle Choose Controls..., und hake dann bis zu acht an. Du kannst die Liste nach Namen durchsuchen.
  - **Umordnen oder umbenennen:** Klicke mit der rechten Maustaste auf ein Bedienelement und wähle Move Left oder Move Right. Um es unter einem anderen Namen zu zeigen, gib ihn in der Spalte Name Shown der Liste ein; lass sie leer für den eigenen Namen des Bedienelements.
  - **Presets durchgehen:** Hat ein Plug-in Bedienelemente für das nächste und vorherige Preset, erscheinen sie als Tasten. Hat es Programme, etwa die Klänge eines Instruments, kann eine Programmauswahl sie zeigen. Sie erscheint standardmäßig bei Instrumenten und bei Plug-ins, deren Programme eigene Namen haben. Um sie ein- oder auszublenden, hake Program selector in der Liste der Bedienelemente an, oder wähle Show Program Selector im Kontextmenü des Fensters.
  - **Einen MIDI-Controller verwenden:** Schalte [MIDI Learn](midi-control.md) ein, bewege einen Regler im Fenster und dann das Bedienelement an deinem Controller. Der Fußschalter wählt den Bypass des Nodes.
  - **Das eigene Fenster des Plug-ins sehen:** Klicke auf die grüne Taste in der Titelleiste des Fensters, oder wähle Show Native UI in seinem Kontextmenü. Klicke erneut auf den grünen Knopf, um zur Grafik zurückzukehren. Um dauerhaft zum eigenen Fenster des Plug-ins zurückzukehren, wähle Native UI unter Plug-in Window Shows.
  - Die ausgewählten Bedienelemente gehören zum Fensterlayout, und das Fenster öffnet sich immer mit ihnen. Ein Fenster, das Custom Controls zeigt, lässt sich nicht zuschneiden.
- **Sperren:** Klicke auf das Schloss in der oberen Leiste des Editors oder wähle Lock Plug-in Windows for This Preset im Zahnradmenü des Panels. Gesperrte Fenster lassen sich nicht verschieben oder an ihren Kanten in der Größe ändern, ein Plug-in kann seine Größe aber weiterhin selbst ändern. Ihre Titelleisten zeigen nur den Namen jedes Fensters, ohne die Tasten. Das ist der Name des Nodes, wenn du ihn umbenannt hast, sonst der des Plug-ins, bei Curves eigenen Effekten das Modell, etwa Rodent oder Optical Filter. Stellst du die Titelleisten auf Nothing, sind nur die Plug-ins zu sehen. Die Sperre wird mit dem Preset gespeichert, und in [Szenen](presets.md) hat jede Szene ihre eigene. Klicke erneut auf das Schloss, um sie zu entsperren. Fenster, die du in einen anderen Space verschoben hast, bleiben beim Sperren dort, und ihr Hintergrund erscheint, wenn du zu diesem Space wechselst. Weichen die Fenster beim Sperren vom Layout des Presets ab, bietet Curve an, das Layout zu speichern. Save Layout Only speichert die Fenster und die Sperre, aber keine deiner anderen Änderungen. Wählst du Don't Save, fragt Curve erst wieder, wenn du das Preset das nächste Mal lädst.
- **Bei gesperrten Fenstern eines hinzufügen:** Das Fenster eines Plug-ins, das du gerade hinzugefügt oder noch nie geöffnet hast, öffnet sich entsperrt. Du kannst es also verschieben, in der Größe ändern oder zuschneiden, während die anderen gesperrt bleiben. Das Schloss hat einen Punkt, bis du darauf klickst, um auch das neue Fenster dort zu sperren, wo es ist. Im Zahnradmenü des Panels wählst du dafür Lock New Plug-in Windows Too. Ersetzt du ein Plug-in, ist das Fenster des neuen dort gesperrt, wo das des alten war.

Im Tab General der Preferences kannst du wählen, was die Titelleisten gesperrter Fenster zeigen, ob hinter ihnen ein Hintergrund den Schreibtisch verdeckt und ob Plug-in-Fenster in allen Spaces erscheinen. Siehe [Einstellungen im Überblick](settings.md).

## Fensterlayouts

Das Fensterlayout eines Presets legt fest, welche Plug-in-Fenster sich beim Laden öffnen, und für jedes seine Position, Größe und seinen Bildschirm, ob es im Vordergrund bleibt, seinen Zuschnitt und was es zeigt. In [Szenen](presets.md) hat jede Szene ihren eigenen Zustand.

Fenster zu öffnen, zu schließen, zu verschieben oder zuzuschneiden ändert das Preset nicht. So behältst du die Fenster, wie sie gerade sind:

- **Nur das Layout speichern:** Klicke auf die Fensterlayout-Taste neben dem Schloss in der oberen Leiste des Editors und wähle Save Window Layout to, gefolgt vom Namen des Presets. Das speichert die Fenster direkt im Preset und sonst nichts, andere Änderungen bleiben also ungespeichert. Ein Preset, das du noch nicht gespeichert hast, hat kein Layout, speichere es also zuerst. Curve fragt dich vorher, ob du das willst.
- **Mit dem Preset speichern:** Das Fenster Save Preset hat die Option Save window layout. Sie ist eingeschaltet, wenn du ein neues Preset oder eine neue Szene speicherst oder unter einem anderen Namen speicherst, und ausgeschaltet, wenn du über das aktuelle Preset speicherst, das dann sein Layout behält. Bei ⌘S fragt Curve, ob auch das Layout gespeichert werden soll, wenn die Fenster davon abweichen.

Solange die Fenster vom Layout des Presets abweichen, zeigt die Fensterlayout-Taste einen blauen Punkt.

Um die Fenster wieder so anzuordnen, wie das Layout sie hat, wähle Restore Window Layout über die Fensterlayout-Taste, in Curves Menü oder im Zahnradmenü des Menüleisten-Panels, oder verwende den Window Layout Shortcut ([Tastenkurzbefehle](keyboard-shortcuts.md)) oder ein [MIDI-Bedienelement](midi-control.md). Das öffnet die Fenster des Layouts, setzt sie zurück an ihren Platz und schließt alle anderen. Sonst ändert sich nichts, auch nicht an ungespeicherten Änderungen.

Beim Laden eines Presets schließen sich die Fenster des vorherigen Presets und sein Layout öffnet sich. Beim Wechseln der Szene wandern die Fenster dorthin, wo die neue Szene sie hat.

Presets, die mit früheren Versionen von Curve gespeichert wurden, öffnen dieselben Fenster wie zuvor: die, die mit dem Preset geöffnet werden sollten.

## Node-Menü

Klicke mit der rechten Maustaste auf einen Node, um diese Optionen zu sehen:

| Eintrag | Funktion |
|---|---|
| Bypass | Schaltet den Bypass ein oder aus. Nicht für I/O-Nodes und Meter. |
| Mute | Schaltet den Node stumm oder hebt die Stummschaltung auf. Ein stummgeschalteter Node gibt nichts weiter. Siehe oben. Bei einem Node, der nichts weitergibt, etwa einem Meter, heißt der Eintrag Turn Off. |
| Replace With | Setzt ein anderes Plug-in an die Stelle des Nodes und behält seine Verbindungen. Wird bei Eingangs-, Ausgangs- und Master-Nodes sowie bei Werkzeugen nicht angezeigt. |
| Send to Master Instead, Send to Audio Output Instead | Wird bei den Nodes Audio Output und Master eines Presets angezeigt. Setzt den jeweils anderen an die Stelle des Nodes, mit seinen Verbindungen. Siehe [Der Master](master.md). |
| Delete This Node | Entfernt den Node. |
| Disconnect All Pins | Entfernt alle Verbindungen des Nodes. |
| Rename This Node | Ändert den auf dem Node angezeigten Namen. |
| Clear MIDI Mappings | Entfernt die MIDI-Zuweisungen des Nodes. Wird nur angezeigt, wenn es welche gibt. |
| Vary by Scene | Gibt jeder [Szene](presets.md) eigene Einstellungen für den Node. |
| Keep Plug-in Window on Top | Hält das Fenster des Plug-ins über den Fenstern anderer Apps. Gehört zum Fensterlayout. |
| Crop Plug-in Window | Zeigt nur einen Teil des Plug-in-Fensters. Ziehe seine Kanten nach innen und wähle dann Done Cropping Plug-in Window. Sobald es zugeschnitten ist, heißt der Eintrag Change Plug-in Window Crop. Siehe oben. |
| Remove Plug-in Window Crop | Entfernt den Zuschnitt. Wird nur angezeigt, wenn das Fenster zugeschnitten ist. |
| Plug-in Window Shows | Legt fest, was das Fenster des Plug-ins zeigt. Für Curves eigene Plug-ins mit Fußschalter: Native UI, Live Controls, Custom Controls (die, die du auswählst) oder Footswitch Only; siehe [Curves eigene Plug-ins](curve-plugins.md). Für andere Plug-ins: Native UI, das eigene Fenster des Plug-ins, oder Custom Controls, nur die Regler, die du live spielst, mit einem Fußschalter; siehe oben. Beim Parametric EQ tritt EQ Graph an die Stelle von Custom Controls; siehe [Kopfhörer-EQ und Korrektur](eq-and-autoeq.md). |
| Show in Menu Bar Panel | Führt das Plug-in im [Menüleisten-Panel](menu-bar-panel.md) auf. Standardmäßig an, für Plug-ins im Master aus. |
| Import EQ from AutoEQ... | Wird bei Nodes vom Typ Parametric EQ angezeigt. Siehe [Kopfhörer-EQ und Korrektur](eq-and-autoeq.md). |
| Import EQ from file... | Wird bei Nodes vom Typ Parametric EQ angezeigt. Siehe [Kopfhörer-EQ und Korrektur](eq-and-autoeq.md). |
| Configure Audio I/O | Ändert die Kanal-Layouts eines Plug-ins und schaltet seine Pins aus oder blendet sie aus. Siehe unten. |
| Exclude from Multi-Core Processing | Wird bei Plug-ins angezeigt. Hält das Plug-in von den weiteren Kernen fern, die Multi-Core Processing nutzt, für ein Plug-in, das nur dann knackt oder abstürzt, wenn es eingeschaltet ist. Gilt für jede Instanz des Plug-ins und macht nichts schneller. Siehe [Einstellungen im Überblick](settings.md). |
| Use Curve's Bypass | Wird bei Plug-ins mit eigenem Bypass angezeigt, den die Bypass-Taste verwendet. Manche Plug-ins reagieren nicht auf ihren eigenen: Schalte diese Option ein, dann umgeht Curve das Plug-in selbst und reicht sein Eingangssignal direkt durch. Solange Curve es umgeht, verzögert ein Plug-in mit Latenz den Klang nicht, und andere Wege warten nicht darauf, sodass sich ihr Timing beim Umschalten verschiebt. Schalte die Option auch ein, wenn der Klang eines umgangenen Plug-ins nicht mehr verspätet ist, Curve seine Latenz aber noch mitzählt. |
| Delay Live Sound to Match | Wird bei Plug-ins mit Latenz angezeigt, durch die dein Live-Klang nicht läuft. Verzögert deinen Live-Klang, damit er dort, wo beide zusammenkommen, zeitlich zu dem dieses Plug-ins passt. Standardmäßig aus. |
| Apps Excluded from Loopback... | Wird bei Nodes vom Typ Interface Loopback (In) angezeigt. Legt Apps fest, die stattdessen direkt über das Ausgabe-Interface spielen. Siehe [Loopback und Systemaudio](loopback.md). |
| Audio Settings... | Wird bei Audioeingangs- und -ausgangs-Nodes angezeigt. Öffnet Audio Settings. |
| Save Plug-in State | Speichert die Einstellungen des Plug-ins in einer Datei. |
| Load Plug-in State | Lädt die Einstellungen des Plug-ins aus einer Datei. |

## Die Ein- und Ausgänge eines Plug-ins konfigurieren

Klicke mit der rechten Maustaste auf den Node eines Plug-ins und wähle Configure Audio I/O. Die Pins eines Plug-ins sind in Busse gruppiert, etwa einen Stereo-Haupteingang und einen Sidechain-Eingang. Wähle einen Bus über seine Nummer und verwende dann:

- **Channel Layout:** legt fest, wie viele Kanäle der Bus hat. Layouts mit mehr als zwei Kanälen sind nach Kanalanzahl gruppiert. Ein Surround- oder Ambisonics-Plug-in kann zwei Layouts mit derselben Kanalanzahl unterschiedlich behandeln, wähle also das, das zu deinem Audio passt.
- **Enabled:** schaltet den Bus aus, wodurch seine Pins verschwinden. Die Option ist ausgegraut, wenn das Plug-in ohne den Bus nicht laufen kann.
- **Shown:** blendet die Pins des Busses im Graphen aus, der Bus läuft aber weiter. Damit räumst du einen Bus weg, den du nicht verwendest und der sich nicht ausschalten lässt. Beim Ausblenden werden die Verbindungen des Busses entfernt, und ein ausgeblendeter Eingang erhält Stille. Shown ist ausgegraut, solange der Bus aus ist.

Ein Plug-in mit mehreren Ausgängen, etwa ein Multi-Out-Instrument, startet wie in den meisten DAWs nur mit eingeschaltetem Hauptausgang. Schalte die anderen hier ein. Kann ein Plug-in sie nicht ausschalten, werden sie stattdessen ausgeblendet. Eingänge, etwa ein Sidechain, sind anfangs alle eingeschaltet.

Wenn das Plug-in einen MIDI-Pin hat, hat MIDI Port eine eigene Shown-Einstellung. Eine Seite, die nur MIDI hat, etwa der Eingang eines Instruments, hat nur diese Einstellung.

Wenn du ein Layout änderst oder einen Bus ein- oder ausschaltest, werden alle Pins des Nodes getrennt. Die Einstellungen werden mit dem Preset gespeichert. Wenn du auf einen Node mit ausgeblendeten Pins zeigst, weist die Statusleiste darauf hin.
