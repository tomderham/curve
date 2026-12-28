# Modulation und Filter

## BBD Modulation

Ein Flanger, ein Stereo-Chorus, ein analoges Delay, ein Vibrato und ein Bass-Chorus, alle der Schaltung eines klassischen BBD-Pedals (Bucket-Brigade-Delay) aus den 1980er-Jahren nachgebildet. Wähle eines der Modelle mit den Tasten oben aus.

![BBD Modulation mit dem Modell Chorus](images/bbd-modulation@2x.png)

- **Flanger** (Boss BF-2) hat die vier Regler des Pedals.
  - **Manual** stellt die Verzögerung ein, von 6,4 ms bis hinunter zu 0,5 ms.
  - **Depth** legt fest, wie weit der LFO sie moduliert; bei 100 % hat Manual keine Wirkung, wie beim Pedal.
  - **Rate** stellt die Geschwindigkeit des LFO ein, von einem Durchlauf alle 14 Sekunden bis zu 12 pro Sekunde, und bei hohen Geschwindigkeiten wird der Hub schmaler.
  - **Res** (Resonanz) fügt Rückkopplung für einen klingelnden, metallischen Klang hinzu. Im oberen Bereich kann sie bei kurzen Verzögerungen von selbst schwingen; drehe sie also zurück, wenn es pfeift.
- **Chorus** (Boss CE-3) ist ein Stereo-Chorus.
  - **Rate** legt die Geschwindigkeit des LFOs fest, von einem Durchlauf alle 3 Sekunden bis fast 4 pro Sekunde, und **Depth**, wie weit er das Delay um 5 ms herum bewegt.
  - **Mode** legt fest, was die beiden Ausgänge des Pedals links und rechts liefern: In **I** links trocken plus Chorus und rechts trocken minus Chorus, für einen breiten Stereo-Chorus, der in Mono ein normaler Chorus bleibt; in **II** links nur den Chorus, für Vibrato, und rechts das trockene Signal. Ungerade Kanäle erhalten den linken Ausgang, gerade den rechten.
  - **Width**, eine Ergänzung von Curve, bestimmt, wie weit links und rechts auseinanderliegen: Bei 100 %, der Voreinstellung, sind es die beiden Ausgänge des Pedals; verringere den Wert, um rechts an den linken Ausgang anzunähern, und bei 0 % erhalten beide Seiten den linken Ausgang, so wie das Pedal über einen einzelnen Verstärker klingt.
- **Analog Delay** (Boss DM-2) liefert warme Echos, jedes dunkler als das vorige.
  - **Repeat Rate** legt das Delay fest, von 300 ms bis hinunter zu 20 ms, wobei sich das meiste nahe dem oberen Ende des Reglers ändert, wie beim Pedal.
  - **Echo** legt den Pegel der Echos fest und **Intensity**, wie viele Wiederholungen es gibt. Ab etwa 90 % schaukeln sich die Echos von selbst immer weiter auf; drehe Intensity also zurück, wenn es abhebt.
  - Wie beim Pedal hält ein Kompander das Rauschen des Verzögerungschips niedrig: Du hörst es nur unter den Echos. Bei langen Verzögerungen fügt der Chip außerdem ein leises metallisches Zischeln über den Echos hinzu, das der Lautsprecher eines Gitarrenverstärkers normalerweise verdeckt. **Smooth** entfernt es. Das Pedal hat das nicht, daher ist es standardmäßig aus.
- **Vibrato** (Boss VB-2) gibt nur das Effektsignal aus: Die Tonhöhe des ganzen Klangs schwankt. **Rate** stellt das Tempo ein, von 2 bis 14 Schwankungen pro Sekunde; bei hohem Tempo wird der Ausschlag wie beim Pedal kleiner. **Depth** legt fest, wie weit die Tonhöhe schwankt; im oberen Bereich wird die Schwankung sehr stark. **Rise Time** legt fest, wie lange das Vibrato jedes Mal, wenn der Effekt eingeschaltet wird, braucht, bis es voll da ist: von sofort bis etwa 3 Sekunden, wie beim Pedal.
- **Bass Chorus** (Boss CE-2B) ist der Schaltung eines klassischen BBD-Bass-Chorus-Pedals aus den 1980er-Jahren nachgebildet. Er ist mono: Jeder Kanal erhält für sich denselben Chorus. **Rate** stellt das Tempo ein, von einem Durchlauf alle 3 Sekunden bis etwa 3,5 pro Sekunde, und **Depth**, wie weit der LFO die Verzögerung um 5 ms herum moduliert. **E.Level** stellt den Chorus gegenüber dem trockenen Signal ein, von 16 dB darunter bis gleich laut. Wie beim Pedal hält E.Level umso mehr Tiefen aus dem Chorus heraus, je höher es steht, sodass der Grundton des Basses ruhig bleibt: Der Chorus wird beim Minimum unterhalb von etwa 60 Hz dünner, beim Maximum unterhalb von etwa 300 Hz.
  - **Low Filter**, eine Ergänzung von Curve aus einem späteren Bass-Chorus-Pedal (Boss CEB-3), hält noch mehr Tiefen heraus. Ganz oben, der Voreinstellung, ist es der Klang des Pedals selbst; dreh es herunter, um die Grenzfrequenz anzuheben, auf etwa 130 Hz in der Mitte und 1 kHz ganz unten.
- Alle fünf haben **Drive**, das festlegt, wie stark das Signal die Schaltung ansteuert, für mehr oder weniger Sättigung, ohne den Ausgangspegel zu ändern. Höhere Werte komprimieren und färben den Klang stärker, wie eine heiße Gitarre am Pedal; beim Chorus hört man das deutlicher als beim Flanger.
- **Noise** stellt das Rauschen des Verzögerungschips ein, von aus, der Voreinstellung, bis 0 dB, dem Pegel des Pedals selbst.
- Keine Latenz. Mehrkanalig, mit einem LFO oder Takt für alle Kanäle, damit das Stereobild stehen bleibt.

## Phaser

Drei Phaser, jeder nach der Schaltung eines klassischen Phaser-Pedals der 1970er-Jahre modelliert. Wähle eines der Modelle mit den Tasten oben aus. Ein Phaser mischt den Klang mit einer Kopie, die eine Kette von Allpass-Stufen durchläuft. Das schneidet Kerben ins Spektrum, und ein LFO bewegt sie auf und ab.

- **JFET** (MXR Phase 90) hat vier Stufen, von Transistoren gesteuert, für einen weichen, stimmähnlichen Sweep mit zwei Kerben. **Speed** stellt den LFO ein, von einem Sweep alle 7 Sekunden bis zu 8 pro Sekunde; bei hohem Tempo wird der Sweep schmaler, wie beim Pedal. **Feedback** führt die letzte Stufe auf die zweite zurück, wie bei der späteren Version des Pedals, für einen kräftigeren, ausgeprägteren Sweep.
- **Optical** (MXR Phase 100) hat zehn Stufen, sechs davon über lichtabhängige Widerstände gesteuert, für fünf Kerben und einen vollen, fließenden Klang. Der Sweep steigt schnell an und fällt langsam zurück, weil sich die Widerstände nur langsam vom Licht erholen. **Speed** stellt den LFO ein, von einem Sweep alle 10 Sekunden bis zu 10 pro Sekunde. **Intensity** arbeitet wie der Schalter des Pedals: **1** ein schmaler Sweep, **2** ein breiter, **3** und **4** dasselbe mit Rückkopplung.
- **OTA** (Electro-Harmonix Small Stone) hat vier Stufen mit Transkonduktanzverstärkern, die lauten Signalen etwas Rauheit geben. **Rate** stellt den LFO ein, von einem Sweep alle 11 Sekunden bis zu 16 pro Sekunde. **Color** führt den Ausgang auf den Eingang zurück, für einen tiefen, resonanten Sweep kurz vor dem Pfeifen. Wie beim Pedal macht es den Sweep außerdem breiter und den LFO um etwa ein Drittel langsamer.
- Alle drei haben **Drive**, das einstellt, wie stark das Signal die Schaltung ansteuert, ohne den Ausgangspegel zu ändern. Höhere Werte bringen die Rauheit der Transistoren und Verstärker hervor, am meisten bei JFET. Der Effekt ist etwa so laut wie das trockene Signal.
- Keine Latenz. Mehrkanalig, mit einem LFO für alle Kanäle, damit das Stereobild stabil bleibt.

## Tremolo

Drei Tremolos, jedes nach der Schaltung eines klassischen Tremolos modelliert: ein Pedal der 1990er-Jahre und zwei Verstärker der 1960er-Jahre. Wähle eines der Modelle mit den Tasten oben aus. Ein Tremolo bewegt den Pegel mit einem LFO auf und ab.

- **VCA** (Boss TR-2) ist das Pedal, von einem weichen Pulsieren bis zu hartem Zerhacken.
  - **Rate** stellt den LFO ein, von etwa einmal pro Sekunde bis zu 13-mal pro Sekunde.
  - **Wave** stellt seine Form ein: ganz unten ein Dreieck, für ein weiches, gleichmäßiges Pulsieren; weiter aufgedreht wird das Dreieck zu einem Rechteck hin begrenzt, das den Pegel den größten Teil jedes Zyklus oben hält und eine kurze Lücke in den Klang schneidet, wie beim Pedal.
  - **Depth** stellt ein, wie tief der Pegel absinkt: Bei 0 % gibt es kein Tremolo, bei 100 % gehen die Senken fast bis zur Stille. Wie beim Pedal ist der tiefste Bass, unter etwa 85 Hz, etwas leichter, solange der Effekt an ist.
- **Optical** (Fender Deluxe Reverb, AB763) ist das Tremolo eines Verstärkers der mittleren 1960er-Jahre: Eine Glimmlampe blitzt in jedem Zyklus einmal auf einen lichtabhängigen Widerstand, der den Pegel herunterzieht. Der Pegel fällt schnell, wenn die Lampe aufblitzt, und kommt langsamer zurück, während sich der Widerstand erholt, für ein tiefes, pulsierendes Pochen. **Speed** stellt den LFO ein, von etwa 4- bis 12-mal pro Sekunde. Bei hohem Tempo kann sich der Widerstand zwischen den Blitzen nicht ganz erholen, sodass das Tremolo flacher wird, wie beim Verstärker. **Intensity** stellt ein, wie weit der Pegel heruntergezogen wird.
- **Harmonic** (Fender Concert, 6G12-A) ist das Harmonic-Tremolo eines Verstärkers der frühen 1960er-Jahre: Es teilt den Klang in Tiefen und Höhen und hebt das eine an, während es das andere absenkt, für eine weichere, wirbelnde Bewegung statt eines Pochens. **Speed** stellt den LFO ein, von etwa 3- bis 9-mal pro Sekunde; bei hohem Tempo wird der Ausschlag schmaler, wie beim Verstärker. **Intensity** stellt ein, wie weit die Bänder steigen und fallen; der größte Teil der Änderung liegt im obersten Viertel des Reglers. **Drive** stellt ein, wie stark das Signal die Röhre ansteuert, von −24 bis +18 dB, ohne den Pegel zu ändern: Höhere Werte bringen Wärme und Kompression und verengen den Ausschlag. Wie beim Verstärker sind die Mitten, wo sich die Bänder überschneiden, um 400 Hz, leiser als Tiefen und Höhen, auch mit Intensity auf 0.
- Bei VCA und Optical steigt der Pegel nie über den des trockenen Signals. Die Bänder von Harmonic tun es auf dem Höhepunkt ihres Ausschlags, was seine leiseren Mitten ausgleicht.
- **Sync**, eine Ergänzung von Curve, leitet die Rate vom Tempo des Presets ab: Die Rate wird zu einem Notenwert, von einer ganzen Note bis zu einer 32tel-Note, mit punktierten Noten und Triolen. Während der Transport läuft, folgt der LFO dem Takt: Auf jedem Schlag des Notenwerts ist der Pegel von VCA und Optical ganz oben, und die Höhen von Harmonic sind am lautesten. Die Oszillatoren der Verstärker laufen frei, wie bei den Verstärkern, also stellt Sync ihr Tempo ein und zieht sie sanft auf den Schlag: Auf dem Schlag gestartet, sind sie sofort im Takt, sonst finden sie in wenigen Sekunden hinein. Ein Notenwert, der schneller oder langsamer ist, als die Schaltung kann, wird auf ihrer schnellsten oder langsamsten Rate gehalten, und die Anzeige oben rechts im Bild sagt das; der LFO läuft dann frei.
- Die Anzeige oben rechts im Bild zeigt die aktuelle Rate des LFO. Eingeschaltet oder auf ein anderes Modell umgeschaltet, beginnt der LFO neu, oben in seinem Zyklus.
- Keine Latenz. Mehrkanalig, mit einem LFO für alle Kanäle, damit das Stereobild stabil bleibt. Harmonic braucht von den dreien am meisten CPU.

## Rotary

Ein rotierender Lautsprecher mit seinem Röhrenverstärker, abgenommen mit zwei Mikrofonen. Während er sich dreht, schwillt der Klang an und ab, schwankt in der Tonhöhe und wandert von Seite zu Seite. Wähle eines von zwei Gehäusen mit den Tasten oben aus.

- **Horn & Drum** ist das Gehäuse einer Orgel im Stil eines Leslie 122: Die Höhen, ab etwa 800 Hz, kommen aus einem rotierenden Horn, die Tiefen aus einer rotierenden Trommel. Beide drehen sich etwas unterschiedlich schnell, und die schwere Trommel braucht viel länger als das Horn, um ihre Geschwindigkeit zu ändern.
- **Drum** ist ein Gehäuse für Gitarre im Stil eines Fender Vibratone: ein Lautsprecher, der in eine rotierende Trommel spielt, für einen dunkleren, einfacheren Klang.
- **Speaker**, bei Drum, ist der eigene Verstärker und Lautsprecher des Gehäuses. Schalte ihn aus, um stattdessen eine Boxen-IR zu verwenden: Dann bleiben nur die rotierende Trommel und die Positionen der Mikrofone, und Drive verschwindet.
- Der erste Fußschalter wechselt zwischen **Slow** und **Fast**, und die Rotoren lassen sich dabei Zeit. **Brake** lässt sie bis zum Stillstand auslaufen. Weise beide mit [MIDI Learn](midi-control.md) einem Pedal zu.
- Die Regler **Slow** und **Fast** passen die beiden Geschwindigkeiten an; 100 % ist die des Gehäuses selbst, etwa 40 und 400 Umdrehungen pro Minute. **Acceleration** legt fest, wie schnell die Rotoren ihre Geschwindigkeit ändern: bei 200 % doppelt so schnell.
- **Drive** legt fest, wie stark der Verstärker angesteuert wird, von sauber bis knurrend.
- **Balance**, bei Horn & Drum, betont nach links die Trommel und nach rechts das Horn.
- **Distance** legt fest, wie weit die Mikrofone vom Gehäuse entfernt sind: nah klingt es zerhackter, fern weicher. **Width** legt fest, wie weit sie um das Gehäuse herum auseinanderstehen, für einen breiteren Stereoklang; bei 0 % stehen beide am selben Ort, und der Klang ist mono.
- Das Bild zeigt das Gehäuse mit den Mikrofonen von oben und wie schnell sich die Rotoren gerade drehen.
- Keine Latenz. Mono oder Stereo am Eingang, Stereo am Ausgang. Das Gehäuse hat nur einen Verstärker, daher wird ein Stereoklang am Eingang zu Mono gemischt.
- **Wohin damit**: Rotary ist ein vollständiges Gehäuse und braucht daher keine Boxen-IR.
  - Bei Orgel, Synthesizer oder Stimme setze es hinter das Instrument, Delay und Hall danach.
  - Bei Gitarre setze Drum hinter den [Guitar Amp](amps-and-cabinets.md) oder ein Verstärkermodell. Für den Klang eines bestimmten Lautsprechers, oder wenn ein verzerrter Verstärker kratzig klingt, schalte Speaker aus und füge einen **IR Loader** mit einer Boxen-IR hinzu, vor oder hinter Rotary. Dahinter bleibt eine Stereo-IR stereo.

## Envelope Filter

Drei Auto-Wahs und ein Wah-Pedal. Wähle eines der Modelle mit den Tasten oben aus. Ein Auto-Wah bewegt einen resonanten Filter mit deinem Spiel: Jeder Ton öffnet ihn, und er schließt sich, während der Ton ausklingt.

- **Optical** (DOD 440) ist nach der Schaltung eines klassischen Envelope-Filter-Pedals der 1970er- bis 1990er-Jahre modelliert. Dein verstärktes Spiel bringt eine LED zum Leuchten, und ein lichtabhängiger Widerstand stimmt eine resonante Spitze über dem trockenen Klang ab, für einen weichen, vokalen Sweep.
  - **Input** stellt ein, wie heiß dein Signal in die Schaltung geht: Über ein Interface ist eine Gitarre oft viel leiser als ein Tonabnehmer an einem Pedal, also dreh es auf, wenn Level fast am Anschlag stehen muss; der Ausgangspegel bleibt gleich.
  - **Level** stellt ein, wie hart du spielen musst, um den Filter zu bewegen: Der Sweep setzt ein, sobald du eine Schwelle überschreitest, und ist etwa 7 dB darüber ganz offen. Stell es so ein, dass leise Töne ihn kaum bewegen und harte ihn ganz öffnen.
  - **Range** stellt ein, wo der Sweep beginnt, von etwa 40 Hz bis 450 Hz; oben endet er bei etwa 4 kHz. Die Spitze steigt schnell und fällt langsam zurück, während sich der Widerstand vom Licht erholt.
- **Synth** (Mutronics Mutator) ist einem klassischen Studio-Envelope-Filter der 1990er-Jahre nachempfunden: ein Tiefpass mit 24 dB/Oktave wie bei einem Synthesizer.
  - **Sensitivity** stellt ein, wie stark dein Spiel die Hüllkurve antreibt.
  - **Attack** und **Release** bremsen, wie schnell die Hüllkurve steigen darf, bis zu 2 Sekunden, und fallen darf, bis zu 5 Sekunden; bei 0 folgt sie deinem Spiel.
  - **Env Sweep** stellt ein, wie weit die Hüllkurve die Grenzfrequenz verschiebt, bis zu 10 Oktaven nach oben oder unten, und **Cut Off**, wo sie beginnt.
  - **Resonance** macht den Filter bei niedrigen Einstellungen fetter und gibt ihm weiter oben einen vokalen Twang; nahe am Anschlag schwingt er von selbst, auf der Grenzfrequenz.
  - **Gate** macht aus der Hüllkurve ein Gate: ganz offen, solange du lauter spielst als die Schwelle von Sensitivity, darunter geschlossen, geformt von Attack und Release.
  - **VCA** lässt die Hüllkurve auch den Pegel bestimmen, sodass leise Töne leiser sind und die Stille zwischen den Tönen still bleibt, wie bei einem Noise Gate.
  - Synth hat außerdem einen LFO: **Rate** von 0,1- bis 100-mal pro Sekunde, eine Dreieck-, Rechteck- oder Sägezahnform und **LFO Depth**, das auf 0 beginnt, sodass der LFO aus ist, bis du es aufdrehst. **LFO to** schickt ihn auf den Pegel (**VCA**), den Filter (**VCF**) oder beides.
  - **Stereo Inverted** dreht den LFO rechts um, für Stereo-Sweeps und Auto-Panning.
  - Jeder Kanal hat seine eigene Hüllkurve; **Linked** gibt ihnen eine gemeinsame, aus ihrer Mischung.
  - **Sidechain** lässt die Hüllkurve stattdessen dem zweiten Paar Eingangspins des Nodes folgen, etwa einem Drum-Loop, der ein Synth-Pad bewegt.
- **Trigger** (Lovetone Meatball) ist einem klassischen getriggerten Filterpedal der 1990er-Jahre nachempfunden. Jeder Ton, der lauter als **Sensitivity** ist, löst einen Sweep aus: Er steigt mit dem Tempo, das **Attack** einstellt, solange der Ton den Trigger hält, und fällt mit dem Tempo zurück, das **Decay** einstellt, sodass der Sweep bei jedem Ton dieselbe Form hat, egal wie der Ton ausklingt. Ein langsames Attack mit kurzem Decay bewegt ihn kaum, wie beim Pedal.
  - **Intensity** stellt ein, wie weit der Sweep geht, **Sweep** in welche Richtung, **Up** oder **Down**.
  - **Filter** wählt einen Hochpass (**HP**, 12 dB pro Oktave), Bandpass (**BP**, 6 dB pro Oktave auf jeder Seite) oder Tiefpass (**LP**, 12 dB pro Oktave), von einer LED beleuchtet wie bei Optical, und **Range** setzt ihn in vier Stufen im Oktavabstand.
  - **Color** fügt Resonanz hinzu, bis knapp vor die Selbstoszillation.
  - **Blend** mischt ihn mit dem trockenen Klang: Tiefpass und Hochpass kommen ihm gegenüber umgekehrt heraus, sodass sie dazwischen Teile des Klangs auslöschen, für phasenartige Effekte mit einem Sweet Spot.
  - **Trigger** **Off** ergibt einen festen Filter, den Intensity einstellt; **½** ignoriert den Bass unter 150 Hz, sodass hohe Töne ihn leichter auslösen.
  - **Supply**, **9 V** oder **12 V**, stellt die Aussteuerungsreserve ein: Bei 9 V clippen hohe Color-Einstellungen früher.
- **Wah** (Dunlop Cry Baby) ist nach der Schaltung eines klassischen Wah-Pedals mit seiner Spule modelliert, für den vertrauten vokalen Sweep von etwa 450 Hz bei unten liegender Ferse bis 1,6 kHz bei unten liegender Fußspitze.
- **Source** unter dem Bedienfeld stellt ein, was den Filter bewegt.
  - **Envelope** ist dein Spiel; bei Wah stellen **Sensitivity**, **Attack** und **Release** ein, wie es das Wah öffnet.
  - **Pedal** gibt dir **Position**, von der Ferse unten bei 0 % bis zur Fußspitze unten bei 100 %: Weise ihr mit [MIDI Learn](midi-control.md) ein Expression-Pedal zu, und die Modelle Optical, Synth und Trigger werden zu manuellen Filtern, bei denen Position den Platz der Hüllkurve einnimmt.
  - **LFO** bewegt den Filter mit dem LFO, von 0 bis zu seiner Depth.
- Die Anzeige oben rechts im Bild zeigt die aktuelle Frequenz des Filters, und das Licht daneben leuchtet, solange der Trigger von Trigger oder das Gate von Synth offen ist. Eingeschaltet oder auf ein anderes Modell umgeschaltet, beginnt der Effekt neu.
- Keine Latenz. Mehrkanalig, jeder Kanal für sich gefiltert. Optical und Wah brauchen von den vieren am meisten CPU.

Die Produkt- und Firmennamen auf dieser Seite sind Marken ihrer Inhaber, die nicht mit Curve verbunden sind und es nicht unterstützen. Siehe [Produktnamen](curve-plugins.md#produktnamen).
