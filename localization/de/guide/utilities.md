# Hilfsmittel

## Gain

Lautstärkeanpassung von -96 dB bis +24 dB, mit Stummschalter. Mehrkanalig. 0 dB liegt in der Mitte des Reglers. Für mehr Verstärkung füge einen zweiten Gain-Node hinzu.

## Meter

Zeigt für alles, was du damit verbindest, eine von fünf Ansichten. Mono oder Stereo, ohne Latenz.

- **Levels** zeigt RMS, gemittelt über etwa 300 ms (ein Sinus liegt 3 dB unter seinem Spitzenwert), True Peak in dBTP, den Crest-Faktor und die Stereokorrelation, wobei +1 Mono und -1 gegenphasig bedeutet. Der Crest-Faktor gibt an, wie weit der Spitzenwert in den letzten 3 Sekunden über dem RMS liegt. Kompression senkt ihn also.
- **VU** zeigt Zeigerinstrumente mit 300 ms Anstiegszeit, und du kannst wählen, welcher Pegel 0 VU anzeigt: -20, -18, -14 oder -10 dBFS.
- **Loudness** zeigt Momentary, Short-term und Integrated LUFS (ITU-R BS.1770 / EBU R128) mit dem Verlauf der letzten Minute. Außerdem zeigt es seit dem letzten Zurücksetzen den Lautheitsbereich in LU (EBU Tech 3342, gib ihm etwa eine Minute), wie weit der Spitzenwert über der integrierten Lautheit liegt, und den höchsten True Peak.
- **Spectrum** zeigt die kombinierte Leistung beider Kanäle. Über das Menü neben Clip zeigt es stattdessen den linken und rechten Kanal getrennt oder ein Spektrogramm: die letzten 20 Sekunden, mit dem Pegel als Farbe.
- **Stereo** zeigt ein Vektorskop, die Korrelation bei jeder Frequenz und die Balance zwischen links und rechts. Auf dem Vektorskop ist Mono eine senkrechte Linie, und ein breiter Klang dehnt sich zu den Seiten aus. Frequenzen unter der Mittellinie sind gegenphasig und werden in Mono also leiser.

Um zwei Klänge zu vergleichen, etwa eine Quelle mit und ohne deine Plug-ins, klicke auf **Compare**. Das fügt einen zweiten Eingang hinzu, **B** (Pins 3-4), und jede Ansicht zeigt beide. Curve gleicht Latenzunterschiede aus.

- Die untere Zeile zeigt, wie viel lauter B als A ist, gemessen nur, solange beide Ton haben.
- **Match Levels** zeichnet die Kurven von B in Loudness und Spectrum so, als wäre B so laut wie A. Die Zahlen bleiben wie gemessen.
- Spectrum zeigt auch den Unterschied zwischen beiden, gemittelt über die Zeit, die du neben Match Levels wählst. Um zwei verschiedene Aufnahmen zu vergleichen, wähle 5 Minuten. Reset beginnt die Mittelung neu.
- Klicke erneut auf **Compare**, um B und seine Verbindungen zu entfernen.

Clip leuchtet 5 Sekunden lang, wenn ein Sample 0 dBFS überschreitet, und bleibt danach rot umrandet, bis du darauf klickst. Das Meter misst nur, wenn sein Fenster offen ist oder wenn das [Menüleisten-Panel](menu-bar-panel.md) es zeigt. Die integrierte Lautheit beginnt bei jedem Öffnen des Fensters neu.

Standardmäßig hat es keine Ausgänge, verbinde es also als Abzweig von einem beliebigen Pin. Um es in die Kette einzufügen, ergänze mit Configure Audio I/O Ausgänge. Der Ton läuft dann unverändert durch. Beim Vergleichen läuft nur A durch.

## A/B Switch

Schaltet zwischen Plug-ins oder Ketten um, um sie zu vergleichen oder um innerhalb eines Presets den Klang zu wechseln. Ein Umschalten blendet über 5 ms über, sodass es nicht knackt, und Curve gleicht Latenzunterschiede aus, sodass die Eingänge zeitgleich bleiben. Mono oder Stereo.

Um nur eine große Taste zu zeigen, die zur nächsten Wahl umschaltet, klicke mit der rechten Maustaste auf den Hintergrund des Fensters und wähle **Live Controls**. Das bleibt bei jeder Größe so.

Im Menü gibt es zwei davon.

**A/B Switch (Inputs)** spielt einen seiner Eingänge. Verbinde dieselbe Quelle mit jedem Eingang, jeweils über seine eigenen Plug-ins.

- Klicke auf die Taste eines Eingangs oder drücke seinen Buchstaben (oder 1 bis 4), wenn sein Fenster vorne ist. Die Leertaste springt zum vorherigen zurück, um zwischen zwei zu wechseln.
- Die Eingänge sind **A** (Pins 1-2) und **B** (Pins 3-4). Klicke in seinem Fenster auf **3** oder **4**, um **C** (5-6) und **D** (7-8) hinzuzufügen. Entfernst du einen Eingang, gehen nur seine eigenen Verbindungen.
- Lauter klingt oft besser. Für einen fairen Vergleich klicke auf **Match Levels** und spiele ein paar Sekunden. Es senkt die lauteren Eingänge um bis zu 24 dB auf den leisesten ab und lässt sie so. Klicke erneut, um es rückgängig zu machen. Änderst du danach einen Pegel in einer Kette, gleiche neu ab.
- Umgangen spielt A.

**A/B Switch (Outputs)** sendet seinen einen Eingang an einen seiner Ausgänge, **A** bis **D**, und die anderen erhalten Stille.

- Damit ein Delay oder Reverb beim Wechseln der Ketten ausklingt, führe jeden Ausgang durch seine eigene Kette und verbinde dann beide Ketten mit demselben Eingang dahinter.
- Oder schalte zwischen Zielen um, etwa deinen Lautsprechern und deinem Kopfhörer, mit Headphone Crossfeed nur auf dem Kopfhörerweg.
- Umgangen erhält jeder Ausgang den Eingang.

Für beide:

- Um mit einem MIDI-Controller umzuschalten, weise **Select** mit [MIDI Learn](midi-control.md) zu.
- Doppelklicke oder klicke mit der rechten Maustaste auf eine Taste, um ihr einen Namen zu geben, etwa Clean oder Lead, der auch an ihren Pins erscheint. Lösche den Namen, um den Buchstaben zurückzubekommen. Die Tastenkürzel bleiben gleich.
- Verkleinert ist sein Fenster eine einzige Taste, die die aktuelle Auswahl zeigt. Klicke darauf, um zum nächsten zu wechseln.
- Um einen später umzudrehen, klicke mit der rechten Maustaste auf seinen Node und wähle Configure Audio I/O. Entferne Busse mit **-**, bis die umschaltende Seite nur noch einen hat, und füge sie dann auf der anderen Seite mit **+** hinzu. Das trennt alle seine Pins, verbinde sie also neu.

## Matrix Convolver

Spielt einen Satz von Impulsantworten (IRs), jede von einem Eingang zu einem Ausgang, zum Beispiel um einen Raum mit mehreren Lautsprechern und Subwoofern zu korrigieren. 1 bis 16 Ein- und Ausgänge, getrennt einstellbar, ohne Latenz. Für eine Box oder einen Hall nimm den [IR Loader](amps-and-cabinets.md).

Eine Textdatei führt die IRs auf, im `.conf`-Format von jconvolver, das andere Software schreiben kann. Klicke auf **Open...** oder ziehe die Datei auf das Fenster. Auf den Editor gezogen, erstellt sie einen neuen Matrix Convolver. Diese hier schickt zwei Lautsprecher auch an einen gemeinsamen Subwoofer:

```
/convolver/new 2 3 256 65536
/impulse/read 1 1 1 0 0 0 1 left.wav
/impulse/read 1 3 0.5 0 0 0 1 left-to-sub.wav
/impulse/read 2 2 1 0 0 0 1 right.wav
/impulse/read 2 3 0.5 0 0 0 1 right-to-sub.wav
```

- **/convolver/new** nennt die Anzahl der Ein- und Ausgänge. Die zwei Zahlen danach ignoriert Curve.
- **/impulse/read** fügt eine IR hinzu: Eingang, Ausgang, Verstärkung, Verzögerung, Versatz, Länge, Kanal in der Datei und Datei. Gezählt wird ab 1. Die Verstärkung ist ein Faktor, nicht in dB. Verzögerung, Versatz (wie viel vom Anfang der Datei übersprungen wird) und Länge sind in Samples der Datei, und eine Länge von 0 heißt die ganze Datei. IRs zum selben Ausgang werden addiert.
- **/impulse/dirac** leitet einen Eingang ohne IR an einen Ausgang: Eingang, Ausgang, Verstärkung und Verzögerung. **/impulse/copy** verwendet eine IR noch einmal: Eingang, Ausgang sowie Eingang und Ausgang der Vorlage.
- **/cd** nennt den Ordner mit den IRs, ausgehend vom Ordner der `.conf`-Datei, in dem sie sonst gesucht werden. Zeilen, die mit # beginnen, sind Kommentare.

Jede IR spielt mit dem Pegel in ihrer Datei, und nichts wird weggelassen. Eine mit anderer Abtastrate wird umgerechnet, und das Fenster sagt es.

- Die erste Datei, die du öffnest, gibt dem Node die nötigen Kanäle. Braucht eine spätere mehr, hat das Fenster eine Taste **Add Channels**. Du kannst sie auch mit Configure Audio I/O einstellen.
- Ist keine Datei geöffnet, hat die Datei einen Fehler, fehlt eine IR oder gibt es zu wenige Kanäle, bleibt er stumm, statt unkorrigierten Klang an deine Lautsprecher zu leiten. Das Fenster sagt, was nicht stimmt und in welcher Zeile.
- Die Ein-/Aus-Taste schaltet die Korrektur ab: Jeder Eingang geht dann unverändert an den Ausgang mit derselben Nummer. Sei vorsichtig, wenn ein Lautsprecher oder Subwoofer die IRs als Frequenzweiche braucht.
- Das Preset speichert, wo die Datei liegt, nicht die IRs. Klicke auf **Reload**, nachdem du sie geändert hast. Stelle ihn auf Vary by Scene, um jeder [Szene](presets.md) ihre eigene Datei zu geben; beim Szenenwechsel wird von einem ganzen Satz zum anderen übergeblendet.

## IR Capture

Erstellt eine Impulsantwort (IR) anderer Plug-ins, die der [IR Loader](amps-and-cabinets.md) an ihrer Stelle spielt, zum Beispiel um den Klang eines Boxen-Plug-ins mit weniger CPU oder ohne das Plug-in zu nutzen.

1. Verbinde die Ausgänge von IR Capture mit dem ersten Plug-in und die Ausgänge des letzten Plug-ins zurück mit den Eingängen von IR Capture. Die Plug-ins können verbunden bleiben, wie sie sind, und spielen weiter.
2. Wähle die Kanäle und klicke auf **Capture**. Ein Testsignal läuft durch Kopien der Plug-ins mit ihren aktuellen Einstellungen, du hörst es also nicht.
3. Klicke auf **Save...** und dann auf **Open in IR Loader**, um einen IR Loader mit der IR hinzuzufügen.

- **Mono** erfasst den linken Ausgang. **Mono to Stereo** erfasst beide Ausgänge, mit demselben Klang an beiden Eingängen, zum Beispiel für eine Gitarre in einen Stereo-Hall. **Stereo** erfasst auch, was von einer Seite auf die andere übergeht, wie bei einem Hall oder Crossfeed.
- Eine IR enthält nur, was bei jedem Pegel und zu jeder Zeit gleich bleibt: EQ, Boxen, Hall und Echos. Verzerrung, Kompression oder Bewegung wie bei einem Chorus kann sie nicht enthalten. IR Capture misst bei dem Pegel, bei dem die Plug-ins am wenigsten verzerren, und das Fenster sagt es, wenn eine IR sie nicht genau wiedergeben kann.
- Die Latenz, die die Plug-ins melden, wird weggelassen. Ein linearphasiger EQ hat Klang vor seiner Spitze; der bleibt erhalten, und das Fenster sagt, wie viel Latenz das hinzufügt.
- Die Datei ist eine WAV mit 32 Bit Gleitkomma in der Abtastrate der Sitzung, bis zu 30 Sekunden lang und so laut wie die Plug-ins. Open in IR Loader schaltet [Auto Level](amps-and-cabinets.md) aus, damit es so bleibt.
- Stummgeschaltete Plug-ins werden weggelassen, und nichts, was von außerhalb der Schleife verbunden ist, ist zu hören. Looper, Loop Player, Player, Metronome und Audio Recorder sowie Hardware lassen sich nicht erfassen.

## NAM Capture

Erstellt ein NAM-Modell anderer Plug-ins, das der [NAM Loader](amps-and-cabinets.md#nam-loader) an ihrer Stelle spielt, vor allem um CPU zu sparen: Ein Modell braucht etwa ein Zehntel dessen, was der Guitar Amp braucht. Das Modell entsteht auf deinem Mac, der einen Apple-Chip haben muss.

1. Verbinde den Ausgang von NAM Capture mit dem ersten Plug-in und den Ausgang des letzten Plug-ins zurück mit dem Eingang von NAM Capture. Die Plug-ins können verbunden bleiben, wie sie sind, und spielen weiter.
2. Klicke auf **Capture...** und wähle, wo das Modell gesichert wird. Ein Testsignal läuft durch Kopien der Plug-ins, du hörst es also nicht; danach wird das Modell mit dem Ergebnis trainiert. Das dauert mehrere Minuten, auf einem M4 Pro zum Beispiel etwa 8. Du kannst währenddessen das Fenster schließen oder ein anderes Preset laden: Jedes NAM Capture zeigt, wie weit es ist.
3. Das Fenster sagt, wie nah das Modell den Plug-ins kommt. Klicke auf **Open in NAM Loader**, um einen NAM Loader mit dem Modell hinzuzufügen, so laut wie die Plug-ins.

- Ein Modell eignet sich für Verstärker, Pedale und andere Verzerrung. Lass die Box weg und nimm dafür einen [IR Loader](amps-and-cabinets.md#ir-loader): Eine IR gibt sie exakt wieder.
- Hall, Delay oder Bewegung wie bei einem Tremolo oder Chorus kann es nicht enthalten. Findet es etwas davon, fragt es vor dem Training nach.
- Es ist mono, also genügt ein Kabel in jede Richtung. Das Testsignal geht an beide Seiten eines Stereo-Eingangs, und wenn beide Ausgänge eines Plug-ins zurückgeführt sind, wird nur der linke erfasst.
- Es enthält die Plug-ins mit den Reglern, wie sie jetzt stehen. Für andere Einstellungen erfasse sie noch einmal.
- Curves eigene Plug-ins werden mit Oversampling auf High erfasst, egal wie es eingestellt ist.
- Das Training nutzt den Grafikprozessor. Hat der Ton schon Aussetzer, können es währenddessen mehr werden.
- Stummgeschaltete Plug-ins werden weggelassen. Looper, Loop Player, Player, Metronome und Audio Recorder sowie Hardware lassen sich nicht erfassen.

### Weniger CPU für einen Verstärker

1. Schalte Hall und Tremolo des Verstärkers aus. Wenn du sie nutzt, füge stattdessen danach einen [Reverb](delay-and-reverb.md) oder [Tremolo](modulation-and-filters.md) hinzu.
2. Sichere das Preset unter einem neuen Namen, damit das mit dem Verstärker bleibt, wie es ist.
3. Erfasse den Verstärker allein, ohne seine Box.
4. Klicke mit der rechten Maustaste auf den Verstärker und wähle unter **Replace With** den NAM Loader; die Verbindungen bleiben erhalten. Öffne darin das Modell und stelle **Output Mode** auf **Raw**.

Um die Einstellungen des Verstärkers später zu ändern, geh zurück zum ersten Preset und erfasse ihn noch einmal. Für Bass und leises Spiel probiere zuerst Oversampling auf Low am Verstärker: Dort ist es näher an High als ein Modell.

## Sample Delay

Samplegenaue Verzögerung von bis zu 2 Sekunden, angezeigt in Samples, Millisekunden oder Zentimetern, zur Lautsprecherausrichtung oder zum Synchronisieren von Ton und Video. Eine Änderung während der Wiedergabe kann ein kurzes Klicken verursachen. Mehrkanalig.

## Invert Phase

Kehrt die Polarität jedes Kanals um. Mehrkanalig.

## Mid/Side Encoder

Wandelt Links und Rechts in Mid auf dem ersten Pin und Side auf dem zweiten um. Stereo.

## Mid/Side Decoder

Wandelt Mid und Side zurück in links und rechts. Setze Encoder und Decoder um die getrennte Bearbeitung der beiden Pins herum. Der Hin- und Rückweg ist bit-exakt. Stereo.
