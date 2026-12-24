# Loops

Baue mit dem Looper live einen Part auf, oder spiele mit dem Loop Player Loops aus deinen eigenen Ordnern.

## Looper

Loopt, was hereinkommt, wie ein Looper-Pedal. Stereo. Weise seine Fußschalter mit [MIDI Learn](midi-control.md) echten Fußschaltern zu, um ihn freihändig zu spielen.

![Der Looper mit einem abspielbereiten Loop](images/looper@2x.png)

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

## Loop Player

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
