# Curve Plugins

Curve enthält die folgenden Plug-ins. Um ein Plug-in zu einem Preset hinzuzufügen, klicke mit der rechten Maustaste auf den Hintergrund des Editors und wähle Curve Plugins. Dort sind sie unter denselben Überschriften wie unten gruppiert, die Tools zuerst.

Zeige in einem ihrer Fenster auf ein Bedienelement, um zu sehen, was es tut, egal ob der Editor geöffnet ist oder nicht.

Verkleinerst du das Fenster von Meter, Tuner, Audio Recorder, Looper, Player, Metronome oder Music Remote, etwa damit es in ein Bühnenlayout passt, behält es die Bedienelemente, mit denen du spielst, und lässt Optionen weg, je kleiner es wird. Vergrößere es, um sie zurückzubekommen.


Die Fenster von Gain, Compressor, Clipper, Pan, Stereo Utility, Delay, Headphone Crossfeed und der Effekte (BBD Modulation, Phaser, Reverb, Saturation und Tremolo) lassen sich beliebig groß ziehen, und ihre Bedienelemente wachsen oder schrumpfen mit. Die mit einem Fußschalter zeigen, klein genug, nur noch den Fußschalter unter dem Namen des Plug-ins, etwa um es aus einem Bühnenlayout heraus zu schalten.
## Werkzeuge (Tools)

Tools verarbeiten kein Audio, sie haben nur ein Fenster: Transport, Score Viewer und Music Remote. Sie stehen unter Curve Plugins an erster Stelle und erscheinen im Editor als Chips in einer Leiste oben, außerhalb des Signalflusses, statt als Nodes, die du verbindest. Doppelklicke auf einen Chip oder klicke auf seine Fenstertaste, um sein Fenster zu öffnen, und klicke erneut auf die Taste, um es zu schließen. Klicke mit der rechten Maustaste darauf für dieselben Optionen wie bei einem Node. Ein Preset hat von jedem höchstens eines: Wählst du eines, das es schon hat und das im Menü abgehakt ist, kommt sein Fenster nach vorn. Das [Menüleisten-Panel](menu-bar-panel.md) kann im Bereich Tools für jedes eine Taste haben. Dieser Bereich ist aus, bis du ihn unter Preferences > Menu Bar einschaltest.

### Transport

Tempo, Taktart, Tap und Play/Stop des Presets sowie Mono, Dim, Mute, die Lautstärke und der Ausgangspegel in einem eigenen Fenster. Es entspricht der oberen Leiste des Editors und den Bereichen Tempo und Output im [Menüleisten-Panel](menu-bar-panel.md), für ein Bühnenlayout, bei dem der Editor nicht geöffnet sein soll. Es verarbeitet kein Audio. In einem schmalen Fenster legt es die Ausgabe-Regler in eine zweite Reihe, in einem schmalen, hohen Fenster verwendet es vier Reihen. Seine Bedienelemente wachsen mit, um ein höheres Fenster zu füllen.

Tempo und Taktart gehören zum Preset und die Ausgabe-Regler zu Curve, sie sind also gleich, egal wo du sie änderst. Sein Fenster öffnet sich mit dem Preset und bleibt dort, wo du es hinlegst, wie die Fenster anderer Plug-ins.

### Score Viewer

Zeigt ein PDF oder ein Bild von Noten, einem Leadsheet oder einem Songtext. Es verarbeitet kein Audio. Klicke auf Open... oder ziehe eine Datei auf sein Fenster. PDF-, PNG-, JPEG-, TIFF-, GIF- und HEIC-Dateien werden unterstützt.

Blättere mit seinen Tasten, mit einer Wischgeste auf dem Trackpad oder, solange Curve die aktive App ist, mit den Pfeiltasten, Bild auf und Bild ab oder der Leertaste, die die meisten Bluetooth-Umblätterpedale senden. Mit [MIDI Learn](midi-control.md) kannst du Next Page und Previous Page auch einem Controller zuweisen. Klicke auf Two Pages, um zwei Seiten nebeneinander anzuzeigen.

Datei und Seite werden mit dem Preset gespeichert. Setze es auf Vary by Scene, damit jede [Szene](presets.md) ihre eigene Seite hat. Wenn die Plug-in-Fenster des Presets [gesperrt](editor.md) und ihre Titelleisten ausgeblendet sind, zeigt es nur die Noten. Open... beginnt in deinem Ordner „Dokumente“ oder in dem Ordner, der in den Preferences im Tab Files gewählt ist.

### Music Remote

Steuert die App „Musik“ oder Spotify, sodass du zu einem Song mitspielen kannst, ohne Curve zu verlassen. Es hat selbst kein Audio. Um die App über deine Plug-ins zu hören, verwende [Loopback](loopback.md).

Sein Fenster zeigt, was gerade läuft, mit Cover, startet und pausiert die Wiedergabe, springt zum nächsten oder vorherigen Titel und bewegt sich durch den Song.

- **Musik:** Durchsuche deine Mediathek im Tab Library oder spiele eine deiner Playlists ab. Search Apple Music öffnet die Suche in der App „Musik“, für Songs, die nicht in deiner Mediathek sind.
- **Spotify:** Curve kann Spotify nicht durchsuchen. Wähle in Spotify bei einem Song, Album oder einer Playlist Teilen > Link kopieren, füge den Link dann in Music Remote ein und drücke den Zeilenschalter.

In einem kleineren Fenster teilen sich die Anzeige, was gerade läuft, und die Bedienelemente eine Reihe, die Mediathek bleibt darunter. Noch kleiner, bis etwa 200 Punkte Höhe, teilen sich die Tabs und die Suche eine Reihe neben einem kleineren Bild, mit einer kurzen Ergebnisliste. Ein breites, niedriges Fenster, etwa ein Streifen am unteren Rand eines Bühnenlayouts, zeigt die Mediathek stattdessen neben dem, was gerade läuft. Nur ein sehr niedriges, schmales Fenster zeigt allein, was gerade läuft.

Beim ersten Mal fragt macOS, ob Curve die App „Musik“ oder Spotify steuern darf. Erlaube es, sonst kann Music Remote nicht funktionieren.

## EQ

- **Parametric EQ:** eine Abkürzung zu Apples parametrischem Mehrband-EQ AUNBandEQ, der oft zur Kalibrierung verwendet wird. Mehrkanalig. Über dasselbe Menü kannst du [ein Kopfhörerprofil oder eine EQ-Datei importieren](eq-and-autoeq.md).

## Kopfhörer (Headphones)

- **Headphone Crossfeed:** Crossfeed für eine natürlichere Stereoabbildung auf Kopfhörern, mit einstellbarer Stärke. Der Fußschalter im Fenster schaltet es zum Vergleichen ein und aus und wirkt wie die Bypass-Taste des Nodes. Stereo.
- **Headphone Speaker Emulation:** emuliert Mid-Field-Studiolautsprecher auf Kopfhörern, einschließlich Crossfeed. Stereo.

## Pegel (Level)

- **Gain:** Lautstärkeanpassung von -96 dB bis +24 dB, mit Stummschalter. Mehrkanalig. 0 dB liegt in der Mitte des Reglers. Für mehr Verstärkung füge einen zweiten Gain-Node hinzu.
- **Compressor:** zwei klassische Kompressorpedale, ein Leveling-Verstärker und ein Limiter. Wähle einen mit den Tasten oben aus; beim Wechsel wird von einem zum anderen übergeblendet. Die Anzeige unten zeigt, wie weit die Verstärkung gerade abgesenkt wird, oder, wenn daneben **Output** gewählt ist, den Ausgangspegel, so wie der Meter ihn zeigt: RMS, True Peak und eine Linie beim gehaltenen True Peak.
  - **OTA** ist einem Kompressorpedal der 1970er im Stil des Dyna Comp nachempfunden, das um einen OTA-Chip (Operational Transconductance Amplifier, Transkonduktanzverstärker) aufgebaut ist: ein gequetschtes, gleichmäßiges Sustain mit einem Klick beim Anschlag jeder Note, weil die Verstärkung einen Moment nach dem Einsatz der Note herunterfährt. **Sensitivity** bestimmt, wie stark leise Noten angehoben werden, von etwa 13 bis 39 dB. **Output** stellt den Pegel ein. Nach jeder Note braucht die Verstärkung ein bis zwei Sekunden, um wieder hochzukommen.
  - **VCA** ist einem Kompressorpedal der 1980er im Stil des CS-3 nachempfunden, mit einem VCA-Chip (Voltage-Controlled Amplifier, spannungsgesteuerter Verstärker): weicher, mit viel Sustain. **Sustain** bestimmt, wie stark leise Noten angehoben werden, von etwa 7 bis 46 dB. **Attack** stellt ein, wie schnell die Verstärkung zwischen den Noten wieder hochkommt, von etwa einer Sekunde bis zu einer Zehntelsekunde: höher lässt mehr vom Anschlag jeder Note durch, und ganz oben bekommen tiefe Noten etwas Rauheit, weil die Verstärkung jeder Schwingung folgt. **Tone** senkt oder hebt die Höhen um bis zu 10 dB. **Level** stellt den Ausgangspegel ein.
  - **Optical** ist einem Transistor-Leveling-Verstärker im Stil des LA-3A nachempfunden, dessen Verstärkung eine optische Zelle bestimmt, ein Leuchtpanel, das auf einen Fotowiderstand scheint: sanft und weich, für Gesang, Bass und ganze Mischungen. **Peak Reduction** bestimmt, wie stark er komprimiert, und **Gain** den Pegel danach. Mit **Limit** aus beträgt das Verhältnis etwa 2,5:1, eingeschaltet bei starker Kompression etwa 4:1. Er reagiert in etwa einer Millisekunde, erholt sich in etwa 60 ms zur Hälfte und danach langsam, über einige Sekunden oder bis zu 15 nach langer, starker Kompression, wie die Zelle.
  - **Limiter** ist ein sauberer Lookahead-Limiter: Sein Ausgang geht nicht über **Ceiling**, von -12 bis 0 dBTP, gemessen als True Peak, so wie der Meter misst. **Input** stellt die Verstärkung davor ein, von -12 bis +24 dB: höher begrenzt stärker und klingt lauter. **Release** bestimmt, wie schnell sich die Verstärkung nach kurzen Spitzen erholt, von 10 ms bis 1 Sekunde. Nach langem Begrenzen erholt sie sich bis zu 5-mal langsamer, damit gehaltenes Material nicht pumpt.
  - OTA und VCA haben **Drive**, von -24 bis +12 dB, das einstellt, wie stark das Signal das Pedal ansteuert. Der Ausgangspegel bleibt etwa gleich, aber mehr Drive komprimiert früher und bringt mehr von der Rauheit der Schaltung.
  - **Link**, standardmäßig an, gibt allen Kanälen einen gemeinsamen Detektor, sodass sie zusammen abgesenkt werden und das Stereobild hält. Schalte es aus, um jeden Kanal für sich zu komprimieren. **Reset** setzt die Regler des Modells auf ihre Standardwerte zurück; ein Doppelklick auf einen Regler setzt nur diesen zurück. Mit **Output**, **Level** oder **Gain** bei 50 % bleibt der Ausgang unter -1 dBFS, egal was sonst eingestellt ist, selbst bei den härtesten Anschlägen. Die Standardwerte nehmen etwa 10 dB von Spiel, das um -12 dBFS herum Spitzen hat; für leiseres Spiel, um -24 dBFS, dreh Sensitivity, Sustain oder Peak Reduction auf etwa 75 %. Bei Optical senkt mehr Peak Reduction auch den Pegel, wie beim Original: hol ihn mit Gain zurück, das weich abrundet, statt über Vollaussteuerung zu gehen. Die Standardwerte des Limiters lassen solches Spiel unverändert und fangen nur Spitzen ab. Der Fußschalter im Fenster wirkt wie die Bypass-Taste des Nodes, und sein Licht leuchtet, solange der Effekt an ist.
  - 2 ms Latenz (96 Samples bei 48 kHz), gleich für jedes Modell, weil der Limiter vorausschaut. Curve gleicht sie aus, und Bypass behält dieselbe Verzögerung bei, damit sich das Timing beim Wechsel des Modells oder beim Bypass nicht verschiebt. Mehrkanalig.
- **Clipper:** begrenzt jeden Kanal hart an einem Ceiling zwischen -50 und 0 dBFS, als Schutz vor EQ-Anhebungen, mit Clipping-Anzeige. Zusätzlichen Schutz bietet er nur, wenn das Ceiling unter 0 dBFS liegt. Der Fußschalter im Fenster wirkt wie die Bypass-Taste des Nodes. Keine Latenz. Mehrkanalig.
- **Meter:** zeigt für alles, was du damit verbindest, eine von vier Ansichten. Levels zeigt RMS, gemittelt über etwa 300 ms (ein Sinus liegt 3 dB unter seinem Spitzenwert), True Peak in dBTP und die Stereokorrelation, wobei +1 Mono und -1 gegenphasig bedeutet. VU zeigt Zeigerinstrumente mit 300 ms Anstiegszeit, und du kannst wählen, welcher Pegel 0 VU anzeigt: -20, -18, -14 oder -10 dBFS. Loudness zeigt Momentary, Short-term und Integrated LUFS (ITU-R BS.1770 / EBU R128) mit dem Verlauf der letzten Minute. Spectrum zeigt die kombinierte Leistung beider Kanäle, und L/R legt sie getrennt übereinander. Clip leuchtet, wenn ein Sample 0 dBFS überschreitet, und bleibt an, bis du darauf klickst. Es misst, solange sein Fenster geöffnet ist oder das [Menüleisten-Panel](menu-bar-panel.md) es anzeigt, und die integrierte Lautheit beginnt bei jedem Öffnen des Fensters neu. Standardmäßig hat es keine Ausgänge, verbinde es also als Abzweig von einem beliebigen Pin. Um es in die Kette einzufügen, ergänze mit Configure Audio I/O Ausgänge. Der Ton läuft dann unverändert durch. Keine Latenz. Mono oder Stereo.

## Stereo

- **Pan:** platziert einen Mono-Eingang im Stereoausgang, mit einem Pan-Gesetz von 0, -3, -4,5 oder -6 dB in der Mitte. Mit einem Stereoeingang, eingestellt über Configure Audio I/O, wirkt es als Balance-Regler.
- **Stereo Utility:** Links und Rechts tauschen, Mono-Summe, nur links oder rechts, und Stereobreite von 0 bis 200 %. Stereo.
- **Mid/Side Encoder:** wandelt Links und Rechts in Mid auf dem ersten Pin und Side auf dem zweiten um. Stereo.
- **Mid/Side Decoder:** wandelt Mid und Side zurück in Links und Rechts. Setze Encoder und Decoder um die getrennte Bearbeitung der beiden Pins herum. Der Hin- und Rückweg ist bit-exakt. Stereo.

## Zeit und Phase (Time and Phase)

- **Delay:** samplegenaue Verzögerung von bis zu 2 Sekunden, angezeigt in Samples, Millisekunden oder Zentimetern, zur Lautsprecherausrichtung oder zum Synchronisieren von Ton und Video. Eine Änderung während der Wiedergabe kann ein kurzes Klicken verursachen. Mehrkanalig.
- **Invert Phase:** kehrt die Polarität jedes Kanals um. Mehrkanalig.

## Stimmen (Tuning)

- **Tuner:** ein Stimmgerät für Gitarre, Bass und andere Instrumente, über einen Tonabnehmer oder ein Mikrofon. Es nennt den Ton, den es hört, von A0 bis C8, und zeigt in Cent, also Hundertsteln eines Halbtons, wie weit er danebenliegt. Innerhalb von 1 Cent wird die Anzeige grün. Es misst den Grundton der Saite, wie andere Stimmgeräte auch, und hält den letzten Ton 3 Sekunden lang, nachdem er verklungen ist. Es misst, solange sein Fenster offen ist oder das [Menüleisten-Panel](menu-bar-panel.md) es zeigt, und braucht sonst keine CPU.
  - Die Nadel findet den Ton und zeigt ungefähr, wie weit er danebenliegt. Eine Markierung zeigt kurz, wo der Anschlag begann, denn eine Saite klingt beim Anschlagen zunächst zu hoch und pendelt sich dann ein. Der Ring um die Nadel ist ein Stroboskop für den letzten Cent: Er steht still, wenn die Saite stimmt, und dreht sich nach links, wenn sie zu tief ist, nach rechts, wenn sie zu hoch ist, umso schneller, je weiter sie danebenliegt.
  - Das Menü oben links legt fest, was gestimmt wird. **Chromatic**, die Voreinstellung, liest den nächstgelegenen Ton. Wählst du ein Instrument, liest der Tuner stattdessen die nächstgelegene seiner Saiten und zeigt sie unten an. Zu den Instrumenten gehören Gitarrenstimmungen, 7-saitige Gitarre, 4-, 5- und 6-saitiger Bass, Ukulele, Violine, Viola, Cello und Mandoline. **Custom Strings...** nimmt deine eigene Stimmung an, zum Beispiel `D2 A2 D3 G3 A3 D4`, auf Wunsch mit einer Abweichung in Cent, etwa `G3-2`. Klicke auf eine Saite, um nur gegen sie zu messen, für eine Saite, die zu weit verstimmt ist, um als die richtige erkannt zu werden. Klicke erneut, um zurückzukehren.
  - Jede Saite wird beim Stimmen grün oder orange markiert. Eine Markierung verschwindet, wenn die Saite 2 Minuten lang nicht gespielt wurde, denn bis dahin kann sie sich verstimmt haben. **Clear String Marks** im Menü **...** löscht alle auf einmal, um neu zu beginnen.
  - Das Menü daneben legt den Kammerton fest, die Tonhöhe von A4, von 415 bis 466 Hz. **Learn from a Note** übernimmt ihn von einem Ton, den du spielst, um dich nach einem Klavier oder einem anderen Instrument zu richten. Spiele einen beliebigen Ton und lass ihn klingen.
  - **Check Intonation** im Menü **...** prüft die Intonation einer Gitarrensaite. Schlage eine Leersaite an, dann greife dieselbe Saite am 12. Bund. Es zeigt, wie weit der gegriffene Ton von der Oktave über der Leersaite abweicht und in welche Richtung der Sattel des Stegs zu verschieben ist. Greife die Saite danach erneut, um noch einmal zu messen, oder schlage eine andere Leersaite an, um diese zu prüfen. **Start Over** setzt die Prüfung zurück, und **Done** kehrt zum Stimmgerät zurück.
  - Das Menü **...** enthält auch die übrigen Einstellungen. **Temperament** bietet Equal, die Voreinstellung, und historische Stimmungen wie Just, Quarter-Comma Meantone, Werckmeister III, Vallotti und Pythagorean. **Temperament's Key** legt die Tonart fest, auf die sie ausgerichtet sind. **Capo or Tune Down** verschiebt die Saiten um bis zu 12 Halbtöne, für einen Kapodaster oder zum Tieferstimmen. **Listen To** wählt, welcher Eingangskanal gelesen wird, wenn der Tuner mehr als einen hat. **Show Window When Muted** öffnet das Fenster, wenn der Fußschalter stummschaltet, und schließt es wieder, wenn du die Stummschaltung aufhebst.
  - Der Fußschalter schaltet den Ausgang beim Stimmen stumm, wie bei einem Stimmpedal. Weise ihn einem MIDI-Fußschalter zu, um zwischen Songs zu stimmen. Klicke auf **Tone**, um den Ton zu hören, auf den du stimmst, oder die gewählte Saite, und nach Gehör zu stimmen. Er spielt etwa so laut, wie du zuletzt gespielt hast, nie über -21 dBFS, und verstummt, wenn das Fenster geschlossen wird.
  - Verkleinerst du das Fenster, zeigt es nur den Ton und einen Balken, für ein Bühnenlayout. Das Panel zeigt den Ton und einen Punkt dafür, wie weit er danebenliegt. Klicke auf den Pfeil daneben für eine Nadel und die Saiten. Sein Schalter ist der Fußschalter.
  - Keine Latenz: Das Audio läuft unverändert durch, außer wenn stummgeschaltet. Standardmäßig Mono ein und aus. Füge mit Configure Audio I/O Kanäle hinzu, um einen Stereoeingang zu lesen, oder entferne den Ausgang, um ihn wie das Meter als Abzweig zu nutzen.

## Effekte (Effects)

- **BBD Modulation:** ein Flanger, ein Stereo-Chorus, ein analoges Delay und ein Vibrato, alle der Schaltung eines klassischen BBD-Pedals (Bucket-Brigade-Delay) aus den 1980er-Jahren nachgebildet. Wähle eines mit den Tasten oben aus.
  - **Flanger** hat die vier Regler des Pedals. **Manual** stellt die Verzögerung ein, von 6,4 ms bis hinunter zu 0,5 ms. **Depth** legt fest, wie weit der LFO sie moduliert; bei 100 % hat Manual keine Wirkung, wie beim Pedal. **Rate** stellt die Geschwindigkeit des LFO ein, von einem Durchlauf alle 14 Sekunden bis zu 12 pro Sekunde, und bei hohen Geschwindigkeiten wird der Hub schmaler. **Res** (Resonanz) fügt Rückkopplung für einen klingelnden, metallischen Klang hinzu. Im oberen Bereich kann sie bei kurzen Verzögerungen von selbst schwingen; drehe sie also zurück, wenn es pfeift.
  - **Chorus** hat **Rate**, von einem Durchlauf alle 3 Sekunden bis fast 4 pro Sekunde, und **Depth**, wie weit der LFO die Verzögerung um 5 ms herum moduliert. **Mode** legt fest, was die beiden Ausgänge des Pedals links und rechts liefern: In **I** links trocken plus Chorus und rechts trocken minus Chorus, für einen breiten Stereo-Chorus, der in Mono ein normaler Chorus bleibt; in **II** links nur den Chorus, für Vibrato, und rechts das trockene Signal. Ungerade Kanäle erhalten den linken Ausgang, gerade den rechten. **Width**, eine Ergänzung von Curve, bestimmt, wie weit links und rechts auseinanderliegen: Bei 100 %, der Voreinstellung, sind es die beiden Ausgänge des Pedals; verringere den Wert, um rechts an den linken Ausgang anzunähern, und bei 0 % erhalten beide Seiten den linken Ausgang, so wie das Pedal über einen einzelnen Verstärker klingt.
  - **Analog Delay** hat **Repeat Rate**, die Verzögerung von 300 ms bis hinunter zu 20 ms, wobei sich das meiste, wie beim Pedal, im oberen Bereich des Reglers tut; **Echo**, die Lautstärke der Echos; und **Intensity**, wie viele Wiederholungen es gibt. Jede Wiederholung ist dunkler als die vorige. Ab etwa 90 % schaukeln sich die Echos auf und laufen von selbst weiter; drehe Intensity also zurück, wenn es abhebt. Wie beim Pedal hält ein Kompander das Rauschen des Verzögerungschips niedrig: Du hörst es nur unter den Echos. Bei langen Verzögerungen fügt der Chip außerdem ein leises metallisches Zischeln über den Echos hinzu, das der Lautsprecher eines Gitarrenverstärkers normalerweise verdeckt. **Smooth** entfernt es. Das Pedal hat das nicht, daher ist es standardmäßig aus.
  - **Vibrato** gibt nur das Effektsignal aus: Die Tonhöhe des ganzen Klangs schwankt. **Rate** stellt das Tempo ein, von 2 bis 14 Schwankungen pro Sekunde; bei hohem Tempo wird der Ausschlag wie beim Pedal kleiner. **Depth** legt fest, wie weit die Tonhöhe schwankt; im oberen Bereich wird es sehr tief. **Rise Time** legt fest, wie lange das Vibrato jedes Mal, wenn der Effekt eingeschaltet wird, braucht, bis es voll da ist: von sofort bis etwa 3 Sekunden, wie beim Pedal.
  - Alle vier haben **Drive**, das festlegt, wie stark das Signal die Schaltung ansteuert, für mehr oder weniger Sättigung, ohne den Ausgangspegel zu ändern. Höhere Werte komprimieren und färben den Klang stärker, wie eine heiße Gitarre am Pedal; beim Chorus hört man das deutlicher als beim Flanger. **Noise** stellt das Rauschen des Verzögerungschips ein, von aus, der Voreinstellung, bis 0 dB, dem Pegel des Pedals selbst. Der Fußschalter im Fenster wirkt wie die Bypass-Taste des Nodes, und sein Licht leuchtet, solange der Effekt an ist.
  - Keine Latenz. Mehrkanalig, mit einem LFO oder Takt für alle Kanäle, damit das Stereobild stehen bleibt.
- **Phaser:** drei Phaser, jeder nach der Schaltung eines klassischen Phaser-Pedals der 1970er-Jahre modelliert. Wähle einen mit den Tasten oben aus. Ein Phaser mischt den Klang mit einer Kopie, die eine Kette von Allpass-Stufen durchläuft. Das schneidet Kerben ins Spektrum, und ein LFO bewegt sie auf und ab.
  - **JFET** hat vier Stufen, von Transistoren gesteuert, für einen weichen, stimmähnlichen Sweep mit zwei Kerben. **Speed** stellt den LFO ein, von einem Sweep alle 7 Sekunden bis zu 8 pro Sekunde; bei hohem Tempo wird der Sweep schmaler, wie beim Pedal. **Feedback** führt die letzte Stufe auf die zweite zurück, wie bei der späteren Version des Pedals, für einen kräftigeren, ausgeprägteren Sweep.
  - **Optical** hat zehn Stufen, sechs davon über lichtabhängige Widerstände gesteuert, für fünf Kerben und einen vollen, fließenden Klang. Der Sweep steigt schnell an und fällt langsam zurück, weil sich die Widerstände nur langsam vom Licht erholen. **Speed** stellt den LFO ein, von einem Sweep alle 10 Sekunden bis zu 10 pro Sekunde. **Intensity** arbeitet wie der Schalter des Pedals: **1** ein schmaler Sweep, **2** ein breiter, **3** und **4** dasselbe mit Rückkopplung.
  - **OTA** hat vier Stufen mit Transkonduktanzverstärkern, die lauten Signalen etwas Rauheit geben. **Rate** stellt den LFO ein, von einem Sweep alle 11 Sekunden bis zu 16 pro Sekunde. **Color** führt den Ausgang auf den Eingang zurück, für einen tiefen, resonanten Sweep kurz vor dem Pfeifen. Wie beim Pedal macht es den Sweep außerdem breiter und den LFO um etwa ein Drittel langsamer.
  - Alle drei haben **Drive**, das einstellt, wie stark das Signal die Schaltung ansteuert, ohne den Ausgangspegel zu ändern. Höhere Werte bringen die Rauheit der Transistoren und Verstärker hervor, am meisten bei JFET. Der Fußschalter im Fenster wirkt wie die Bypass-Taste des Nodes, und sein Licht leuchtet, solange der Effekt an ist. Wie bei den Pedalen ist der Effekt lauter als das trockene Signal, um bis zu 6 dB an den Spitzen zwischen den Kerben.
  - Keine Latenz. Mehrkanalig, mit einem LFO für alle Kanäle, damit das Stereobild stabil bleibt.
- **Reverb:** ein weicher Stereo-Hall für den Alltag, vom kleinen Raum bis zur großen Halle, abgestimmt auf Synthesizer und andere lang klingende Sounds. Der Ausgang ist stereo, bei Mono- oder Stereo-Eingang, sodass auch ein Mono-Synth einen Stereo-Hall bekommt.
  - **Mix** legt fest, wie viel Hall du hörst, von trocken bis nur Hall. Liegt der Reverb auf einem eigenen Zweig, der neben dem trockenen Signal wieder dazugemischt wird, stelle ihn auf 100 %.
  - **Pre-delay** lässt eine Lücke von bis zu 250 ms, bevor der Hall einsetzt; so bleibt der Anschlag jeder Note klar. **Size** legt fest, wie groß der Raum ist, und **Decay**, wie lange der Hall zum Abklingen braucht, von 0,2 bis 30 Sekunden (die Zeit, in der er um 60 dB abfällt).
  - **Modulation** bringt langsame Bewegung in die Hallfahne, was metallisches Klingeln glättet. Drehe sie zurück, wenn gehaltene Töne in der Tonhöhe schwanken.
  - **Low Cut** und **High Cut** filtern, was in den Hall geht. **Low Decay** und **High Decay** legen fest, wie lange die Tiefen unter etwa 200 Hz und die Höhen über etwa 4 kHz nachklingen, als Anteil von Decay. Ein niedrigeres Low Decay verhindert, dass Bass und Flächen matschig werden, und ein niedrigeres High Decay ergibt eine dunklere, weichere Hallfahne. **Width** verengt den Hall von vollem Stereo bis Mono.
  - **Freeze** hält den Hall, wie er ist, solange es eingeschaltet ist, und lässt nichts Neues hinein, für einen Drone oder eine Fläche unter deinem Spiel. Der Fußschalter im Fenster wirkt wie die Bypass-Taste des Nodes, und sein Licht leuchtet, solange der Effekt an ist. Wieder eingeschaltet, beginnt der Reverb ohne Hallfahne.
  - Keine Latenz. Er braucht sehr wenig CPU und fast keine, solange kein Ton anliegt.
- **Saturation:** Sättigung von Tape, Transformer und Tube. Wähle eine mit den Tasten oben aus. Tape folgt Jatin Chowdhurys Analog-Tape-Modell, Tube Chris Johnsons Airwindows Tube2.
  - **Tape** bildet die magnetische Hysterese von Tonband nach, die Spitzen abrundet und komprimiert, mit überwiegend ungeraden Obertönen, danach den Wiedergabekopf. **Saturation** senkt den Pegel, ab dem das Band sättigt, sodass es früher komprimiert. **Bias** stellt die Vormagnetisierung ein: höher klingt sauberer; niedriger verbreitert die Hysterese für einen raueren Klang, und unter etwa 25 % verschwinden leise Klänge, wie bei zu schwach vormagnetisiertem Band. **Speed** stellt die Bandgeschwindigkeit ein, 7,5, 15 oder 30 Zoll pro Sekunde: langsamer verliert mehr Höhen und verschiebt den Head Bump, eine sanfte Bassanhebung von etwa 3 dB, nach unten (38, 76 oder 152 Hz).
  - **Transformer** bildet den Kern eines Übertragers nach, der zuerst bei den Bässen sättigt, und umso stärker, je tiefer sie sind. Er fügt ungerade Obertöne hinzu, die den Bass verdichten, während Mitten und Höhen sauber bleiben. **Core Size** bestimmt, wie früh der Kern sättigt: ein kleiner sättigt früher und weiter oben und dünnt den tiefen Bass etwas aus, wie kleine Übertrager; ein großer bleibt sauber, bis er kräftig angesteuert wird.
  - **Tube** ist eine Röhren-Vorverstärkerstufe mit geraden Obertönen für einen warmen, vollen Klang. **Character** bestimmt, wie früh und wie weich sie sättigt: höher sättigt früher und fügt mehr gerade Obertöne hinzu. Stark angesteuert rundet sie weich ab, statt zu clippen.
  - Alle drei haben **Drive**, von −24 bis +24 dB, das einstellt, wie stark das Signal das Modell ansteuert. Der Pegel wird angeglichen: Ein Signal bei −12 dBFS kommt bei jedem Drive mit demselben Pegel heraus, lautere Teile werden also komprimiert und leisere angehoben. Der Fußschalter im Fenster wirkt wie die Bypass-Taste des Nodes, und sein Licht leuchtet, solange der Effekt an ist.
  - 4 Samples Latenz, gleich für jedes Modell: Sie laufen mit der 8-fachen Abtastrate, damit die Verzerrung nicht als unharmonische Töne zurückgefaltet wird. Curve gleicht sie aus, und Bypass behält dieselbe Verzögerung bei, damit sich das Timing nicht verschiebt. Mehrkanalig, jeder Kanal wird für sich gesättigt. Tape braucht von den dreien am meisten CPU.
- **Tremolo:** drei Tremolos, jedes nach der Schaltung eines klassischen Tremolos modelliert: ein Pedal der 1990er-Jahre und zwei Verstärker der 1960er-Jahre. Wähle eines mit den Tasten oben aus. Ein Tremolo bewegt den Pegel mit einem LFO auf und ab.
  - **VCA** ist das Pedal, von einem weichen Pulsieren bis zu hartem Zerhacken. **Rate** stellt den LFO ein, von etwa einmal pro Sekunde bis zu 13-mal pro Sekunde. **Wave** stellt seine Form ein: ganz unten ein Dreieck, für ein weiches, gleichmäßiges Pulsieren; weiter aufgedreht wird das Dreieck zu einem Rechteck hin begrenzt, das den Pegel den größten Teil jedes Zyklus oben hält und eine kurze Lücke in den Klang schneidet, wie beim Pedal. **Depth** stellt ein, wie tief der Pegel absinkt: Bei 0 % gibt es kein Tremolo, bei 100 % gehen die Senken fast bis zur Stille. Wie beim Pedal ist der tiefste Bass, unter etwa 85 Hz, etwas leichter, solange der Effekt an ist.
  - **Optical** ist das Tremolo eines Verstärkers der mittleren 1960er-Jahre: Eine Glimmlampe blitzt in jedem Zyklus einmal auf einen lichtabhängigen Widerstand, der den Pegel herunterzieht. Der Pegel fällt schnell, wenn die Lampe aufblitzt, und kommt langsamer zurück, während sich der Widerstand erholt, für ein tiefes, pulsierendes Pochen. **Speed** stellt den LFO ein, von etwa 4- bis 12-mal pro Sekunde. Bei hohem Tempo kann sich der Widerstand zwischen den Blitzen nicht ganz erholen, sodass das Tremolo flacher wird, wie beim Verstärker. **Intensity** stellt ein, wie weit der Pegel heruntergezogen wird.
  - **Harmonic** ist das Harmonic-Tremolo eines Verstärkers der frühen 1960er-Jahre: Es teilt den Klang in Tiefen und Höhen und hebt das eine an, während es das andere absenkt, für eine weichere, wirbelnde Bewegung statt eines Pochens. **Speed** stellt den LFO ein, von etwa 3- bis 9-mal pro Sekunde; bei hohem Tempo wird der Ausschlag schmaler, wie beim Verstärker. **Intensity** stellt ein, wie weit die Bänder steigen und fallen; der größte Teil der Änderung liegt im obersten Viertel des Reglers. **Drive** stellt ein, wie stark das Signal die Röhre ansteuert, von −24 bis +6 dB, ohne den Pegel zu ändern: Höhere Werte bringen Wärme und Kompression und verengen den Ausschlag. Wie beim Verstärker sind die Mitten, wo sich die Bänder überschneiden, um 400 Hz, leiser als Tiefen und Höhen, auch mit Intensity auf 0.
  - Bei allen dreien steigt der Pegel nie über den des trockenen Signals, außer bei den Bändern von Harmonic auf dem Höhepunkt ihres Ausschlags.
  - **Sync**, eine Ergänzung von Curve, leitet die Rate vom Tempo des Presets ab: Die Rate wird zu einem Notenwert, von einer ganzen Note bis zu einer 32tel-Note, mit punktierten Noten und Triolen. Während der Transport läuft, folgt der LFO dem Takt: Auf jedem Schlag des Notenwerts ist der Pegel von VCA und Optical ganz oben, und die Höhen von Harmonic sind am lautesten. Die Oszillatoren der Verstärker laufen frei, wie bei den Verstärkern, also stellt Sync ihr Tempo ein und zieht sie sanft auf den Schlag: Auf dem Schlag gestartet, sind sie sofort im Takt, sonst finden sie in wenigen Sekunden hinein. Ein Notenwert, der schneller oder langsamer ist, als die Schaltung kann, wird auf ihrer schnellsten oder langsamsten Rate gehalten, und die Anzeige unter den Reglern sagt das; der LFO läuft dann frei.
  - Die Anzeige unter den Reglern zeigt die aktuelle Rate des LFO. Der Fußschalter im Fenster wirkt wie die Bypass-Taste des Nodes, und sein Licht leuchtet, solange der Effekt an ist. Eingeschaltet oder auf ein anderes Modell umgeschaltet, beginnt der LFO neu, oben in seinem Zyklus.
  - Keine Latenz. Mehrkanalig, mit einem LFO für alle Kanäle, damit das Stereobild stabil bleibt. Harmonic braucht von den dreien am meisten CPU.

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

Loopt, was hereinkommt, wie ein Looper-Pedal. Stereo. Weise seine Tasten mit [MIDI Learn](midi-control.md) Fußschaltern zu, um ihn freihändig zu spielen.

- **Die Haupttaste** übernimmt der Reihe nach: aufnehmen, den Loop schließen und abspielen, ein Overdub aufnehmen und wieder abspielen. Sie zeigt, was sie als Nächstes tut.
- **Stop** stoppt den Loop. Einem Controller zugewiesen, spielt es einen gestoppten Loop auch wieder ab. **Undo** macht das letzte Overdub rückgängig, und Redo stellt es wieder her. **Clear** löscht den Loop.
- **Start:** ob die erste Aufnahme sofort beginnt (Immediately), nach einem eintaktigen Einzähler im Tempo und in der Taktart des Presets (After a 1-Bar Count-in) oder wenn Ton hereinkommt (When Sound Starts).
- **Sync to Tempo:** rundet den ersten Loop auf eine ganze Anzahl Takte im [Tempo und in der Taktart](editor.md) des Presets.
- **Loop Volume:** wie laut der Loop spielt.
- **Older Layers:** wie viel vom Vorhandenen jedes Overdub behält, von 100 % abwärts. Niedrigere Werte lassen ältere Schichten ausklingen.
- **Reverse** und **Half Speed:** spielen den Loop rückwärts oder mit halber Geschwindigkeit, eine Oktave tiefer.
- **Fade Out on Stop:** Stop blendet den Loop über 3 Sekunden aus. Drücke erneut Stop, um sofort anzuhalten.
- **Save as File...:** speichert den Loop als 24-Bit-WAV-Datei. Loops werden nicht mit Presets gespeichert.

In einem kleineren Fenster behält der Looper die Bedienelemente, mit denen du spielst, und zeigt so viele seiner Optionen, wie hineinpassen, beginnend mit Loop Volume und Start.

Ein Loop kann bis zu 60 Sekunden lang sein.

### Player

Spielt Audiodateien aus einer Playlist ab, etwa Backing Tracks. Er hat wie ein Instrument nur Ausgänge, verbinde ihn also neben deinem übrigen Audio mit dem Node Audio Output. Stereo, oder Mono mit beiden Seiten des Titels gemischt.

- Klicke auf Add... oder ziehe Dateien auf sein Fenster, um WAV-, AIFF-, FLAC-, MP3-, M4A-, AAC-, CAF- oder Ogg-Dateien hinzuzufügen. Ziehe Titel, um sie neu anzuordnen.
- Verwende die Tasten für Wiedergabe/Pause, Stopp, Zurück und Weiter, und klicke auf die Wellenform, um dich durch den Titel zu bewegen.
- Das Menü über der Playlist legt fest, was am Ende eines Titels passiert: Stop at End, Play Next Track oder Repeat Track.

Die Playlist und der aktuelle Titel werden mit dem Preset gespeichert. Setze den Player auf Vary by Scene, damit jede [Szene](presets.md) ihre eigene hat. Add... öffnet deinen Ordner „Musik“ oder den Ordner, der in den Preferences im Tab Files gewählt ist.

### Metronome

Klickt auf jeden Schlag, während der Transport läuft, im Tempo und in der Taktart des Presets, wobei der erste Schlag jedes Takts höher klingt. Wie der Player hat es nur Ausgänge, verbinde es also mit dem Node Audio Output, um es zu hören. Verbinde es nur mit einigen Ausgängen, etwa denen für deine In-Ear-Monitore oder Kopfhörer, um den Klick aus dem Hauptmix herauszuhalten.

Sein Fenster zeigt die Schläge des Takts, wobei der aktuelle leuchtet, und enthält [Tempo und Transport](editor.md), sodass du es dort starten und stoppen kannst.

- **Volume:** wie laut der Klick ist.
- **Clicks:** auf jedem Schlag, während der Transport läuft (Continuous), oder nur im ersten Takt nach dem Start (Count-in (First Bar Only)). Nach einem Einzähler zeigt das Fenster Count-in complete.
- **Accent First Beat:** der erste Schlag jedes Takts klingt höher. Ist die Option aus, klingt jeder Schlag gleich.

Der Transport startet am Anfang von Takt 1, der erste Klick ist also der erste Schlag eines Takts. In einem kleinen Fenster zeigt das Metronome nur die Schläge und den Transport.

## Per MIDI Learn steuerbare Regler

Unter [MIDI-Steuerung](midi-control.md) findest du, was jedes Plug-in bereitstellt.
