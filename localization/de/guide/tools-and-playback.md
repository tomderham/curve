# Werkzeuge und Wiedergabe

## Werkzeuge (Tools)

Tools verarbeiten kein Audio, sie haben nur ein Fenster: Transport, Score Viewer und Music Remote. Sie stehen unter Curve Plug-ins an erster Stelle und erscheinen im Editor als Chips in einer Leiste oben, außerhalb des Signalflusses, statt als Nodes, die du verbindest. Doppelklicke auf einen Chip oder klicke auf seine Fenstertaste, um sein Fenster zu öffnen, und klicke erneut auf die Taste, um es zu schließen. Klicke mit der rechten Maustaste darauf für dieselben Optionen wie bei einem Node. Ein Preset hat von jedem höchstens eines: Wählst du eines, das es schon hat und das im Menü abgehakt ist, kommt sein Fenster nach vorn. Das [Menüleisten-Panel](menu-bar-panel.md) kann im Bereich Tools für jedes eine Taste haben. Dieser Bereich ist aus, bis du ihn unter Preferences > Menu Bar einschaltest.

### Transport

Tempo, Taktart, Tap und Play/Stop des Presets sowie Mono, Dim, Mute, die Lautstärke und der Ausgangspegel in einem eigenen Fenster. Es entspricht der oberen Leiste des Editors und den Bereichen Tempo und Output im [Menüleisten-Panel](menu-bar-panel.md), für ein Bühnenlayout, bei dem der Editor nicht geöffnet sein soll. Es verarbeitet kein Audio. Oben steht der Name des geladenen Presets. In einem schmalen Fenster legt es die Ausgabe-Regler in eine zweite Reihe. Seine Bedienelemente skalieren mit dem Fenster, das beim Vergrößern ihre Form behält.

Tempo und Taktart gehören zum Preset und die Ausgabe-Regler zu Curve, sie sind also gleich, egal wo du sie änderst. Sein Fenster öffnet sich mit dem Preset und bleibt dort, wo du es hinlegst, wie die Fenster anderer Plug-ins.

### Score Viewer

Zeigt ein PDF oder ein Bild von Noten, einem Leadsheet oder einem Songtext. Es verarbeitet kein Audio. Klicke auf Open... oder ziehe eine Datei auf sein Fenster. PDF-, PNG-, JPEG-, TIFF-, GIF- und HEIC-Dateien werden unterstützt.

Blättere mit seinen Tasten, mit einer Wischgeste auf dem Trackpad oder, solange Curve die aktive App ist, mit den Pfeiltasten, Bild auf und Bild ab oder der Leertaste, die die meisten Bluetooth-Umblätterpedale senden. Mit [MIDI Learn](midi-control.md) kannst du Next Page und Previous Page auch einem Controller zuweisen. Klicke auf Two Pages, um zwei Seiten nebeneinander anzuzeigen.

Datei und Seite werden mit dem Preset gespeichert. Setze es auf Vary by Scene, damit jede [Szene](presets.md) ihre eigene Seite hat. Wenn die Plug-in-Fenster des Presets [gesperrt](editor.md) sind, zeigt es nur die Noten. Open... beginnt in deinem Ordner „Dokumente“ oder in dem Ordner, der in den Preferences im Tab Files gewählt ist.

### Music Remote

Steuert die App „Musik“ oder Spotify, sodass du zu einem Song mitspielen kannst, ohne Curve zu verlassen. Es hat selbst kein Audio. Um die App über deine Plug-ins zu hören, verwende [Loopback](loopback.md).

Sein Fenster zeigt, was gerade läuft, mit Cover, startet und pausiert die Wiedergabe, springt zum nächsten oder vorherigen Titel und bewegt sich durch den Song.

Der Schieberegler hinter den Bedienelementen stellt die Lautstärke in der App „Musik“ oder in Spotify ein, also die eigene Lautstärke der App, nicht die deines Mac. Weise Volume mit [MIDI Learn](midi-control.md) einem Regler oder einem Expression-Pedal zu, um sie beim Spielen zu ändern. Eine Änderung in der App selbst wird angezeigt, sobald Music Remote die App das nächste Mal fragt, was läuft, was bis zu 15 Sekunden dauern kann. Ein kleines Fenster lässt den Schieberegler weg, wenn kein Platz dafür ist.

- **Musik:** Durchsuche deine Mediathek im Tab Library oder spiele eine deiner Playlists ab. Search Apple Music öffnet die Suche in der App „Musik“, für Songs, die nicht in deiner Mediathek sind.
- **Spotify:** Curve kann Spotify nicht durchsuchen. Wähle in Spotify bei einem Song, Album oder einer Playlist Teilen > Link kopieren, füge den Link dann in Music Remote ein und drücke den Zeilenschalter.

In einem kleineren Fenster teilen sich die Anzeige, was gerade läuft, und die Bedienelemente eine Reihe, die Mediathek bleibt darunter. Noch kleiner, bis etwa 200 Punkte Höhe, teilen sich die Tabs und die Suche eine Reihe neben einem kleineren Bild, mit einer kurzen Ergebnisliste. Ein breites, niedriges Fenster, etwa ein Streifen am unteren Rand eines Bühnenlayouts, zeigt die Mediathek stattdessen neben dem, was gerade läuft. Nur ein sehr niedriges, schmales Fenster zeigt allein, was gerade läuft.

Beim ersten Mal fragt macOS, ob Curve die App „Musik“ oder Spotify steuern darf. Erlaube es, sonst kann Music Remote nicht funktionieren.

## Aufnahme und Wiedergabe (Record and Play)

### Audio Recorder

Nimmt alles auf, was du damit verbindest. Mehrkanalig. Klicke auf die Aufnahmetaste, um zu starten und zu stoppen. Während der Aufnahme zeigt das Fenster die Zeit und eine laufende Wellenform.

- **Name:** wie Aufnahmen heißen. Mit einem Namen wie Verse werden sie als Verse 1, Verse 2 und so weiter nummeriert. Ohne Namen heißen sie Curve Recording mit Datum und Uhrzeit.
- **Format:** WAV 16-bit, WAV 24-bit, WAV 32-bit Float, FLAC 16-bit, FLAC 24-bit oder AIFF 24-bit. FLAC ist verlustfrei und etwa halb so groß wie WAV. Die 16- und 24-Bit-Formate werden gedithert, sodass die leisesten Klänge in ein schwaches, gleichmäßiges Rauschen übergehen, statt körnig zu klingen, und Stille bleibt völlig still.
- **Normalize:** speichert jede Aufnahme so, dass ihr lautester Spitzenpegel bei −1 dBFS liegt, und macht sie dazu lauter oder leiser. Curve nimmt zuerst in eine versteckte Datei auf und speichert die Aufnahme nach dem Stoppen im gewählten Format; währenddessen zeigt das Fenster Normalizing. Eine stille Aufnahme wird nicht lauter gemacht. Lässt sich eine Aufnahme nicht normalisieren, etwa weil die Festplatte voll ist, bleibt sie so erhalten, wie sie aufgenommen wurde, als WAV 32-bit Float-Datei mit (not normalized) im Namen, und das Fenster zeigt Not normalized. Dasselbe geschieht beim nächsten Öffnen mit einer Aufnahme, die Curve gerade aufnahm oder normalisierte, als es unerwartet beendet wurde.
- **Pre-roll:** Off oder die 10, 30 oder 60 Sekunden vor Record. Curve behält dann die letzte Minute dessen, was es hört. Spielst du also etwas, das dir gefällt, bevor du Record drückst, ist es trotzdem in der Aufnahme.
- **Start on sound, stop after:** nimmt von selbst auf, beginnt, sobald Ton anliegt, einschließlich eines etwaigen Pre-roll, und stoppt nach der gewählten Dauer Stille, zwischen 2 und 60 Sekunden.

Die letzte Aufnahme wird unten angezeigt. Doppelklicke darauf, um sie zu öffnen, ziehe sie in eine andere App, oder klicke mit der rechten Maustaste darauf, um sie zu öffnen, im Finder anzuzeigen, umzubenennen oder in den Papierkorb zu legen. Klicke auf Show in Finder, um sie im Aufnahmeordner zu sehen.

Aufnahmen werden auf deinem Schreibtisch gespeichert oder in dem Ordner, der in den Preferences im Tab Files gewählt ist. Kann eine Aufnahme nicht geschrieben werden, etwa weil das Volume voll ist, stoppt sie und zeigt Recording failed an, mit dem Grund, wenn du darauf zeigst. Kann eine nicht starten, etwa weil ihr Ordner nicht mehr existiert, wird das angezeigt, und Start on sound wartet, bis du es aus- und wieder einschaltest.

### Looper

Loopt, was hereinkommt, wie ein Looper-Pedal. Stereo. Weise seine Fußschalter mit [MIDI Learn](midi-control.md) echten Fußschaltern zu, um ihn freihändig zu spielen.

Sein Fenster ist wie ein Pedal aufgebaut: ein Display, das zeigt, was der Looper gerade tut, und den Loop mit der Stelle, an der er spielt; Regler; und eine Reihe Fußschalter, die schon beim Drücken auslösen, nicht erst beim Loslassen.

- **Der Hauptfußschalter** übernimmt der Reihe nach: aufnehmen, den Loop schließen und abspielen, ein Overdub aufnehmen und wieder abspielen. Sein Name sagt, was er als Nächstes tut, und sein Licht zeigt, was der Loop tut: rot bei der Aufnahme, gelb beim Overdub, grün beim Abspielen, blinkend, während er auf die Aufnahme wartet.
- Während er aufnimmt oder ein Overdub aufnimmt, zeigt das Display REC. Beim Overdub schattiert es außerdem den Teil des Loops, über den bisher aufgenommen wurde.
- **Play Once** spielt den Loop einmal von vorn und hält dann an. Drücke ihn erneut, während er spielt, um ihn neu zu starten, für Stotter-Effekte und wiederholte Phrasen. Während der Aufnahme schließt er den Loop und spielt ihn einmal ab. Ein Overdub, während er spielt, lässt den Loop wieder durchlaufen.
- **Stop** stoppt den Loop. Während der Aufnahme schließt er den Loop und spielt ihn ab, wie der Hauptfußschalter. Einem Controller zugewiesen, spielt er einen gestoppten Loop auch wieder ab.
- **Undo** nimmt das letzte Overdub aus dem Loop, und **Redo** stellt es wieder her. Das Display sagt, was davon geschehen ist, denn der Loop kann gleich aussehen.
- **Clear** löscht den Loop.
- **On** schaltet den Looper ein und aus, wie Curves Bypass. Im Bypass schließt er eine laufende Aufnahme oder ein Overdub ab, stoppt den Loop und behält ihn, und lässt durch, was hereinkommt. Seine anderen Fußschalter tun nichts, bis er wieder an ist.
- **Loop Volume:** wie laut der Loop spielt.
- **Older Layers:** wie viel vom Vorhandenen jedes Overdub behält, von 100 % abwärts. Niedrigere Werte lassen ältere Schichten ausklingen.
- **Reverse** und **Half Speed:** spielen den Loop rückwärts oder mit halber Geschwindigkeit, eine Oktave tiefer. Ist Half Speed an, während du den ersten Loop aufnimmst, nimmt er mit halber Geschwindigkeit auf: Der Loop kann doppelt so lang sein, spielt so, wie du gespielt hast, und mit Half Speed aus doppelt so schnell, eine Oktave höher. Wie bei einem verlangsamten Band und bei Looper-Pedalen bleibt die Tonhöhe mit Half Speed nicht erhalten.

Unter dem Panel:

- **Start:** ob die erste Aufnahme sofort beginnt (Immediately), nach einem eintaktigen Einzähler im Tempo und in der Taktart des Presets (After a 1-Bar Count-in) oder wenn Ton hereinkommt (When Sound Starts).
- **Sync to Tempo:** rundet den ersten Loop auf eine ganze Anzahl Takte im [Tempo und in der Taktart](editor.md) des Presets.
- **Fade Out on Stop:** Stop blendet den Loop über 3 Sekunden aus. Drücke erneut Stop, um sofort anzuhalten.
- **Save as File...:** speichert den Loop als 24-Bit-WAV-Datei. Loops werden nicht mit Presets gespeichert.
- **Load File...:** lädt eine Audiodatei, etwa einen gespeicherten Loop, als Loop anstelle des vorhandenen. Du kannst die Datei auch auf das Fenster ziehen. Ist schon ein Loop da, fragt er vorher nach. Der geladene Loop ist gestoppt und bereit zum Abspielen. Von einer längeren Datei werden nur die ersten 60 Sekunden geladen.

In einem kleineren Fenster behält der Looper das Display und die Fußschalter, dann die Regler, und lässt weg, was unter dem Panel liegt.

Ein Loop kann bis zu 60 Sekunden lang sein, mit halber Geschwindigkeit aufgenommen 120 Sekunden.

### Player

Spielt Audiodateien aus einer Playlist ab, etwa Backing Tracks. Er hat wie ein Instrument nur Ausgänge, verbinde ihn also neben deinem übrigen Audio mit dem Node Audio Output. Stereo, oder Mono mit beiden Seiten des Titels gemischt.

- Klicke auf Add... oder ziehe Dateien auf sein Fenster, um WAV-, AIFF-, FLAC-, MP3-, M4A-, AAC-, CAF- oder Ogg-Dateien hinzuzufügen. Ziehe Titel, um sie neu anzuordnen.
- Verwende die Tasten für Wiedergabe/Pause, Stopp, Zurück und Weiter, und klicke auf die Wellenform, um dich durch den Titel zu bewegen.
- Das Menü über der Playlist legt fest, was am Ende eines Titels passiert: Stop at End, Play Next Track oder Repeat Track.

Die Playlist und der aktuelle Titel werden mit dem Preset gespeichert. Setze den Player auf Vary by Scene, damit jede [Szene](presets.md) ihre eigene hat. Add... öffnet deinen Ordner „Musik“ oder den Ordner, der in den Preferences im Tab Files gewählt ist.

### Loop Player

Spielt Loops aus deinen eigenen Ordnern, etwa Drum-Loops und Riffs, im Takt mit [Tempo und Transport](editor.md) des Presets. Er ändert das Tempo eines Loops, ohne die Tonhöhe zu ändern: Drum-Loops werden in Slices zerlegt, tonale Loops gestreckt. Wie der Player hat er nur Ausgänge, verbinde ihn also neben deinem übrigen Audio mit dem Node Audio Output. Stereo.

Um Loops hinzuzufügen, klicke auf **Folders** und dann auf **Add Folder...**. Er findet die WAV- und AIFF-Dateien im Ordner und in dessen Unterordnern und verändert sie nie. **Rescan All** sucht nach neuen, geänderten oder entfernten Dateien.

Tempo, Tonart und Art eines Loops stammen aus seinen Datei- und Ordnernamen, dann aus Angaben, die in der Datei gespeichert sind. Was dann noch fehlt, wird aus dem Klang ermittelt. Zwei Optionen unter **Folders** fügen weitere Quellen hinzu:

- **Use Logic Pro's loop analysis where it has one:** übernimmt Tempi, Tonarten und Bezeichnungen aus Logic Pro, für Ordner, die auch in dessen Loop-Bibliothek sind. Curve liest sie nur.
- **Use the system's music analysis for tempos and keys names don't give:** prüft die aus dem Klang ermittelten Tempi und Tonarten. Das ist langsamer und erfordert macOS 27 oder neuer.

So wählst du Loops aus und spielst sie ab:

- Suche nach dem Namen oder zeige mit den Tasten und Menüs nur eine Art, ein Tempo, eine Tonart oder ein Pack an (ein Ordner in dem Ordner, den du hinzugefügt hast). Klicke auf eine Spaltenüberschrift, um danach zu sortieren. **Loops** lässt Dateien weg, bei denen Curve nicht erkennt, ob sie Loops sind, außer ihre Namen oder die Dateien selbst geben ein Tempo an; **One-shots** zeigt nur diese und **Loops and one-shots** beides.
- Die zweite Tastenreihe zeigt nur ein Genre an, das aus den Namen des Packs und der Ordner eines Loops stammt. **No Genre** zeigt die Loops, deren Namen keins angeben. Um ein Genre für ein ganzes Pack festzulegen, klicke mit der rechten Maustaste auf einen seiner Loops. **New Genre...** im selben Menü fügt ein eigenes hinzu. Um es umzubenennen oder zu löschen, klicke es in der Reihe mit der rechten Maustaste an. In einem schmalen Fenster wischst du die Reihen seitwärts, um den Rest zu sehen.
- Klicke auf den Stern neben einem Loop, um ihn zu deinen Favoriten hinzuzufügen. **★ Favorites** zeigt nur diese an.
- Klicke auf einen Loop, um ihn abzuspielen. Die Pfeiltasten nach oben und unten wählen dann die Loops darüber und darunter aus und spielen sie ab, wenn gerade ein Loop spielt. Die runde Taste **Play** oder die Leertaste spielt den daneben angezeigten Loop oder hält ihn an und spielt ihn dann von derselben Stelle weiter. Läuft der Transport, setzt der Loop im Takt mit ihm wieder ein. Die quadratische Taste stoppt den Loop und kehrt zu seinem Anfang zurück.
- Bei gestopptem Transport startet ein Loop sofort, im Tempo des Presets. Startet der Transport, beginnt der Loop neu ab Takt 1, und stoppt der Transport, stoppt auch der Loop.
- **Launch** legt fest, wann der nächste Loop startet: auf dem nächsten Takt (Bar), auf dem nächsten Schlag (Beat) oder sofort (Immediately).
- **Slots** zeigt acht Slots, in denen du Loops bereithältst. Klicke auf einen leeren Slot, um den ausgewählten Loop dort abzulegen, mit der Tonhöhe, der Geschwindigkeit und dem Ausschnitt, die du eingestellt hast, oder ziehe einen Loop aus der Liste hinein. Klicke auf einen belegten Slot, um ihn abzuspielen oder zu stoppen. Jeder Slot hat seine eigene Lautstärke und eigene Einstellungen. Klicke mit der rechten Maustaste auf einen Slot, um sein Menü zu öffnen. Die Pfeile neben den Slots spielen den vorherigen oder nächsten. Um Slots mit MIDI-Pads oder Fußschaltern zu spielen, klicke sie während [MIDI Learn](midi-control.md) einzeln an. **Empty** leert alle Slots.

Die Bedienelemente oben wirken auf den dort angezeigten Loop, also den, der gerade spielt, oder den zuletzt ausgewählten:

- Ziehe über die Wellenform, um nur einen Ausschnitt des Loops zu spielen, von Schlag zu Schlag. Ziehe den Ausschnitt, um ihn zu verschieben, oder seine Ränder, um seine Größe zu ändern. Ein Doppelklick wählt wieder den ganzen Loop. Um ihn abseits der Schläge zu setzen, halte beim Ziehen die Wahltaste (Option) gedrückt, oder zeige auf die Wellenform und wähle unter **Snap** ein feineres Raster oder Off. Kennt Curve das Tempo des Loops nicht, gibt es keine Schläge zum Einrasten: Klicke mit der rechten Maustaste auf die Wellenform und wähle **Set Length to Snap**.
- **Pitch** verschiebt seine Tonhöhe um bis zu 12 Halbtöne nach oben oder unten: Klicke auf **−** oder **+**, ziehe den Balken oder klicke auf die Zahl, um eine einzugeben. Der kleinere Balken stimmt in Cent fein. Ein Doppelklick auf einen der beiden setzt ihn auf 0 zurück.
- **Match Key** passt seine Tonhöhe an den Song an. Wähle die Tonart des Songs, und tonale Loops werden in diese Tonart verschoben, um bis zu sechs Halbtöne. Ein Moll-Loop in einem Dur-Song wird in die parallele Molltonart verschoben. Bei einem Drum-Loop ist es **Tune Kick**, das den Ton festlegt, auf den Kicks gestimmt werden. **Original** lässt diesen Loop bei seiner eigenen Tonhöhe, unabhängig von den anderen.
- **Sync** spielt ihn im Tempo des Presets. **½×** spielt ihn in halbem Tempo, **2×** in doppeltem und **1×** normal. Kennt Curve das Tempo des Loops nicht, fragt es, wie lang der Loop ist.
- **Free** spielt ihn in beliebiger Geschwindigkeit, von 50 % bis 200 %, ohne seine Tonhöhe zu ändern. Ziehe den Balken oder klicke auf die Zahl, um ein Tempo einzugeben. Ein Doppelklick darauf oder ein Klick auf **1×** kehrt zum eigenen Tempo des Loops zurück.
- Hat Curve das Tempo eines Loops falsch gelesen, klicke in der Liste mit der rechten Maustaste auf den Loop und wähle unter **Length** seine Länge oder **Halve the Tempo** oder **Double the Tempo**. Curve merkt sich die Änderung, und die Datei bleibt, wie sie war.

Die Slots, ihre Einstellungen und Launch werden mit dem Preset gespeichert.

### Metronome

Klickt auf jeden Schlag, während der Transport läuft, im Tempo und in der Taktart des Presets, wobei der erste Schlag jedes Takts höher klingt. Wie der Player hat es nur Ausgänge, verbinde es also mit dem Node Audio Output, um es zu hören. Verbinde es nur mit einigen Ausgängen, etwa denen für deine In-Ear-Monitore oder Kopfhörer, um den Klick aus dem Hauptmix herauszuhalten.

Sein Fenster zeigt die Schläge des Takts, wobei der aktuelle leuchtet, und enthält [Tempo und Transport](editor.md), sodass du es dort starten und stoppen kannst.

- **Volume:** wie laut der Klick ist.
- **Clicks:** auf jedem Schlag, während der Transport läuft (Continuous), oder nur im ersten Takt nach dem Start (Count-in (First Bar Only)). Nach einem Einzähler zeigt das Fenster Count-in complete.
- **Accent First Beat:** der erste Schlag jedes Takts klingt höher. Ist die Option aus, klingt jeder Schlag gleich.

Der Transport startet am Anfang von Takt 1, der erste Klick ist also der erste Schlag eines Takts. In einem kleinen Fenster zeigt das Metronome nur die Schläge und den Transport.
