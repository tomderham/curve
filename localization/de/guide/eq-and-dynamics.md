# EQ und Dynamik

## Parametric EQ

Eine Abkürzung zu Apples parametrischem Mehrband-EQ AUNBandEQ, der oft zur Kalibrierung verwendet wird. Mehrkanalig. Über dasselbe Menü kannst du [Kopfhörer-EQ und Korrektur](eq-and-autoeq.md). Sein Fenster zeigt den EQ als Grafik, deren Bänder du ziehen kannst, über einem Live-Spektrum; siehe [Kopfhörer-EQ und Korrektur](eq-and-autoeq.md).

## Graphic EQ

Ein siebenbandiges grafisches EQ-Pedal für Gitarre oder Bass. Wähle mit den Tasten oben **Guitar** oder **Bass**; jedes behält seine eigenen Einstellungen, und beim Umschalten wird von einem zum anderen übergeblendet. Die Kurve über den Schiebereglern zeigt, was es mit jeder Frequenz macht, während du es einstellst.

![Graphic EQ, eingestellt, um die Mitten für ein Solo anzuheben](images/graphic-eq@2x.png)

- **Guitar** (Boss GE-7) ist der Schaltung eines Gitarren-EQ-Pedals nachgebildet, mit Bändern bei 100, 200, 400 und 800 Hz sowie 1,6, 3,2 und 6,4 kHz. Das 6,4-kHz-Band ist ein Kuhschwanzfilter: Es hebt oder senkt alles oberhalb von etwa 4 kHz.
- **Bass** (Boss GE-7B) ist der Schaltung der Bassversion desselben Pedals nachgebildet, mit Bändern bei 62, 125, 250 und 500 Hz sowie 1 und 2 kHz. Das 4-kHz-Band ist ein Kuhschwanzfilter ab etwa 4 kHz.
- Jeder Schieberegler hebt oder senkt sein Band um bis zu 15 dB, und seine Zahl gibt an, wie viel, in der Mitte des Bandes; das oberste Band, ein Kuhschwanzfilter, erreicht etwa 11 dB bei Guitar und 12 dB bei Bass. Wie beim Pedal wirken die Bänder zusammen: Je weiter ein Regler geht, desto schmaler wird sein Band, und benachbarte Bänder addieren sich, sodass zwei gemeinsam angehobene Regler die Frequenzen dazwischen stärker anheben als jeder für sich. **Level** stellt den Ausgangspegel ein, von -15 bis +15 dB. Doppelklicke auf einen Regler, um ihn in die Mitte zu setzen.
- Zum Beispiel: Hebe 800 Hz und 1,6 kHz und Level etwas an, für einen Mitten-Boost, den du für Soli einschaltest; vor einem Verzerrer senke 100 und 200 Hz für einen strafferen Bass; danach senke 3,2 und 6,4 kHz, um das Kratzen zu zähmen.
- Das Rauschen und Clipping des Pedals sind nicht nachgebildet: Es bleibt sauber, wie weit die Regler auch gehen. Keine Latenz. Mehrkanalig.

## Exciter

Bringt Brillanz und Präsenz, wie ein klassischer Studio-Exciter. Er nimmt die Höhen oberhalb von **Tune**, erzeugt daraus Obertöne und mischt nur diese zum trockenen Signal. Anders als ein Höhenregler fügt er neue Obertöne über den Noten hinzu, statt das Vorhandene lauter zu machen, sodass eine dumpfe Aufnahme klarer klingt, ohne so schnell scharf zu werden. Leises und lautes Spiel bekommt denselben Anteil an Obertönen, und der Beginn jeder Note bekommt mehr, was ihren Anschlag hervorhebt.

- **Tune** legt fest, wo das Band beginnt, von 800 Hz bis 10 kHz: niedriger gibt Gesang und Gitarren Präsenz, höher Luft.
- **Drive**, von -24 bis +12 dB, bestimmt, wie stark die Höhen in die Obertonerzeugung getrieben werden, unabhängig davon, wie laut du spielst: niedriger klingt milder und sauberer, höher erzeugt mehr und härtere Obertöne.
- **Harmonics** reicht von dezent und weich, überwiegend eine Oktave höher, bis zu reich und rau.
- **Mix** bestimmt, wie viel hinzukommt. Das trockene Signal bleibt immer auf vollem Pegel, und schon wenig bewirkt viel: Dreh Mix auf, bis du den Effekt hörst, und nimm ihn dann etwas zurück. 100 % ist mehr, als die meisten Klänge brauchen.
- **Solo** spielt nur das Hinzugefügte, damit du es beim Einstellen der anderen Regler allein hörst.
- Er ist kein Treble Booster (Boost in Drive), der das ganze Signal anhebt und zerrt, für eine Gitarre vor dem Verstärker. Der Exciter lässt das trockene Signal unverändert und fügt etwas hinzu, daher passt er zu Gesang, Drums und Mischungen ebenso wie zu Gitarren nach dem Verstärker.
- 15 Samples Latenz: Die Obertöne entstehen bei doppelter Samplerate, damit sie nicht als unharmonische Töne zurückgespiegelt werden. Curve gleicht sie aus, und Bypass behält dieselbe Verzögerung bei, damit sich das Timing nicht verschiebt. Mehrkanalig, jeder Kanal für sich.

## Noise Gate

Schneidet das Rauschen zwischen den Noten weg, etwa das Rauschen und Brummen einer Gitarre, während du nicht spielst. Setze es an den Anfang der Kette, direkt nach dem Eingang des Interface, oder mit **Sidechain** (unten) weiter hinten in die Kette.

Wähle ein Modell mit den Tasten oben aus; der Wechsel unterbricht den Klang nicht. Die Anzeige unter den Modelltasten zeigt, was das Gate hört, gegenüber der Stelle, an der es öffnet (die helle Linie) und schließt (die matte Linie), darunter die Verstärkung. Die Lampe daneben leuchtet grün, solange das Gate offen ist, gelb, während es eine Note ausblendet, und rot, wenn es geschlossen ist.

- **Guitar** hat zwei Regler. **Threshold** bestimmt, wo es öffnet, und **Decay**, wie schnell es schließt, sobald du aufhörst, als Zeit für einen Abfall um 60 dB, von 30 ms bis 1,5 s. Eine Note, die langsam verklingt, wird mit ihr ausgeblendet, über die letzten paar dB über dem Rauschen, statt abgeschnitten zu werden. Es öffnet in einem Bruchteil einer Millisekunde, sodass der Anschlag des Plektrums ganz durchkommt.
- **Studio** hat alle Regler, für Schlagzeug, Gesang und Mischungen ebenso wie für Gitarre. Seine feineren Regler, **Hysteresis**, **Knee**, **SC HPF**, **SC LPF** und **Lookahead Time**, öffnen sich über **Advanced**.
  - **Hysteresis** bestimmt, wie weit unter **Threshold** es schließt, von 0 bis 20 dB, damit es bei einem Klang, der dort schwankt, nicht flattert.
  - **Ratio** reicht bis ∞:1, einem Gate; kleinere Verhältnisse senken den Klang unter der Schwelle allmählich ab, wie ein Expander, und folgen einem abklingenden Klang nach unten.
  - **Range** ist die stärkste Absenkung, von 0 dB bis Mute: -10 bis -20 dB klingen bei Schlagzeug natürlich.
  - **Knee** macht den Übergang an der Schwelle weicher.
  - **Attack**, von 0,02 bis 50 ms, bestimmt, wie schnell es öffnet: langsamer für Swells.
  - **Hold**, bis 500 ms, hält es offen, nachdem der Klang unter die Schließschwelle gefallen ist, und **Release**, von 5 ms bis 4 s, bestimmt, wie schnell es danach schließt, als Zeit für einen Abfall um 60 dB.
  - **SC HPF** und **SC LPF** filtern, was das Gate hört, mit 24 dB/Oktave, zum Beispiel um Brummen zu überhören oder das Übersprechen einer Bassdrum in ein Snare-Mikrofon, und **Sidechain Listen** spielt ab, was es durch diese Filter hört.
  - **Link**, standardmäßig an, gibt allen Kanälen einen gemeinsamen Detektor, sodass sie zusammen öffnen und schließen.
- **Calibrate** stellt die Schwelle für dich ein. Dämpfe die Saiten und drücke **Start**: Es hört etwa 4 Sekunden lang dem Rauschen zu. Spiele dann ein paar einzelne Noten, so leise, wie du überhaupt spielst. Nach vier Noten hört es von selbst auf, oder drücke **Done**. Es zeigt, wie weit deine leisesten Noten über dem Rauschen liegen, welche Schwelle es gewählt hat und wie lange eine so leise Note klingt, bevor das Gate sie ausblendet. Drücke **Apply**, um sie zu übernehmen. **Skip** stellt sie allein nach dem Rauschen ein. Liegt dein leisestes Spiel zu nah am Rauschen, als dass das Gate beides unterscheiden könnte, sagt es das: Dreh die Lautstärke der Gitarre auf oder verringere das Rauschen an seiner Quelle. Kalibriere mit dem Aufbau, mit dem du spielst, denn es misst, was das Gate hört. Steigt das Rauschen später um 6 dB über den gemessenen Wert, erscheint ein Punkt auf der Calibrate-Taste.
- **Sidechain**: Das Gate hört auf seine Sidechain-Pins statt auf seinen Eingang. Um auch das Rauschen wegzuschneiden, das ein Drive oder eine Amp-Simulation hinzufügt, setze das Gate dahinter und verbinde den Eingang des Interface zusätzlich mit den Sidechain-Pins. Das Gate entscheidet dann anhand der sauberen Gitarre, die Spiel und Rauschen viel besser auseinanderhält als ein verzerrtes Signal, und schneidet jedes Rauschen weg, das die Kette hinzugefügt hat. Curve gleicht die Sidechain-Pins mit dem Eingang des Gates ab, egal welche Latenz die Plug-ins dazwischen haben. Kommt nichts an den Sidechain-Pins an, hört das Gate stattdessen auf seinen Eingang, und das Fenster sagt das.
- **Lookahead**, standardmäßig aus, öffnet das Gate kurz vor jeder Note, sodass selbst ihr erster Augenblick durchkommt. Es fügt 5 ms Latenz hinzu (240 Samples bei 48 kHz), die Curve ausgleicht; mit Bypass entfällt sie. Bei Studio bestimmt **Lookahead Time**, wie früh es öffnet, bis zu 5 ms; bei Guitar sind es 2 ms.
- Jedes Modell hat ein Standard-Preset, **Guitar Default** und **Studio Default**, das seine Regler auf ihre Standardwerte zurücksetzt; doppelklicke einen Regler, um nur diesen zurückzusetzen. Ohne Lookahead keine Latenz. Mehrkanalig; die Sidechain-Pins sind mono oder stereo.

## Compressor

Zwei klassische Kompressorpedale, ein Studio-Spitzenbegrenzer, ein Leveling-Verstärker, zwei Röhrenkompressoren und ein sauberer Limiter. Wähle einen mit den Tasten oben aus; beim Wechsel wird von einem zum anderen übergeblendet.

Die Anzeige unten zeigt, wie weit die Verstärkung gerade abgesenkt wird, oder, wenn darüber **Output** gewählt ist, den Ausgangspegel, so wie der Meter ihn zeigt: RMS, True Peak und eine Linie beim gehaltenen True Peak.

- **OTA** (MXR Dyna Comp) ist einem Kompressorpedal der 1970er nachempfunden, das um einen OTA-Chip (Operational Transconductance Amplifier, Transkonduktanzverstärker) aufgebaut ist: ein gequetschtes, gleichmäßiges Sustain mit einem Klick beim Anschlag jeder Note, weil die Verstärkung einen Moment nach dem Einsatz der Note herunterfährt. **Sensitivity** bestimmt, wie stark leise Noten angehoben werden, von etwa 13 bis 39 dB. **Output** stellt den Pegel ein. Nach jeder Note braucht die Verstärkung ein bis zwei Sekunden, um wieder hochzukommen.
- **VCA** (Boss CS-3) ist einem Kompressorpedal der 1980er nachempfunden, mit einem VCA-Chip (Voltage-Controlled Amplifier, spannungsgesteuerter Verstärker): weicher, mit viel Sustain. **Sustain** bestimmt, wie stark leise Noten angehoben werden, von etwa 7 bis 46 dB. **Attack** stellt ein, wie schnell die Verstärkung zwischen den Noten wieder hochkommt, von etwa einer Sekunde bis zu einer Zehntelsekunde: höher lässt mehr vom Anschlag jeder Note durch, auch bei schnellem Spiel, und ganz oben bekommen tiefe Noten etwas Rauheit, weil die Verstärkung jeder Schwingung folgt. **Tone** senkt oder hebt die Höhen um bis zu 10 dB. **Level** stellt den Ausgangspegel ein.
- **FET** (UREI 1176) ist der Schaltung eines Studio-Spitzenbegrenzers der 1970er nachempfunden, dessen Verstärkung ein FET (Feldeffekttransistor) steuert: sehr schnell und mit etwas Biss, für Gesang, Bass und Schlagzeug. Einen Schwellenwert gibt es nicht: **Input** bestimmt, wie stark komprimiert wird, und **Output** den Pegel danach, der mit Output auf 0 dB unter -1 dBFS bleibt. Die Standardwerte nehmen Spiel mit Spitzen um -12 dBFS bis zu etwa 7 dB weg; drehe Input für mehr auf. **Attack**, von 20 bis 800 µs, und **Release**, von 50 ms bis 1,1 Sekunden, legen fest, wie schnell die Verstärkung sinkt und sich erholt. Niedriger ist schneller, umgekehrt wie bei den Reglern des Originals. **Ratio** reicht von 4:1 bis 20:1; **All** ist das Original mit allen Ratio-Tasten zugleich gedrückt, für einen aggressiven, pumpenden Klang. Sind Attack und Release beide am schnellsten, verzerren tiefe Noten, weil die Verstärkung jeder Schwingung folgt. Nach einer langen lauten Passage brauchen die letzten paar dB etwa eine Sekunde, um sich zu erholen, auch beim schnellsten Release.
- **Optical** (UREI LA-3A) ist einem Transistor-Leveling-Verstärker nachempfunden, dessen Verstärkung eine optische Zelle bestimmt, ein Leuchtpanel, das auf einen Fotowiderstand scheint: sanft und weich, für Gesang, Bass und ganze Mischungen. **Peak Reduction** bestimmt, wie stark er komprimiert, und **Gain** den Pegel danach. Mit **Limit** aus beträgt das Verhältnis etwa 2,5:1, eingeschaltet bei starker Kompression etwa 4:1. Er reagiert in etwa einer Millisekunde, erholt sich in etwa 200 ms zur Hälfte und danach langsam, über einige Sekunden oder bis zu 10 nach langer, starker Kompression, wie die Zelle.
- **Variable-Mu** (Gates Sta-Level) ist einem Röhren-Leveling-Verstärker der 1950er nachempfunden, mit der ganzen Schaltung vom Eingangs- bis zum Ausgangsübertrager: weich und dicht, für Gesang, Bass und ganze Mischungen. Die Verstärkung bestimmt eine Röhre, die weniger verstärkt, je mehr das Signal die Kondensatoren für das Zeitverhalten auflädt. **Input** bestimmt, wie stark komprimiert wird, und **Output** den Pegel danach. **Recovery** legt fest, wie schnell die Verstärkung zurückkommt, von etwa einer Sekunde bei Fast bis zu mehreren bei Slow. Mit **Double** kommt sie nach kurzen Spitzen früher zurück, nach langen, lauten Passagen aber langsam. **Balance** bei 0 % steht für perfekt gepaarte Endröhren; höher passen sie nicht mehr genau zusammen, was etwas Wärme bringt, vor allem in den Bässen. Etwa 50 % kommt den Aufnahmen eines echten Geräts, mit denen das Modell verglichen wurde, am nächsten. Der Unterschied ist fein.
- **Tube Opto** (Tube-Tech CL 1B) ist einem Röhrenkompressor nachempfunden, der wie Optical eine optische Zelle hat, aber mit Reglern für das Zeitverhalten und einem Röhrenverstärker dahinter: sauber und gleichmäßig, für Gesang, Bass und akustische Instrumente. Ein gleichmäßiger Ton bei **Threshold**, von -50 bis 0 dBFS, wird um 1 dB abgesenkt, Lauteres nach und nach mehr. **Ratio** reicht von 2:1 bis 10:1, und **Gain** bestimmt den Pegel danach. **Timing** auf Fixed greift in wenigen Millisekunden zu und erholt sich schnell; Manual folgt **Attack** und **Release**, wobei höher langsamer ist; Both greift zu wie Fixed und erholt sich so, wie Release eingestellt ist. Laute Anschläge können bei aufgedrehtem Gain über Vollaussteuerung gehen.
- **Limiter** ist ein sauberer Lookahead-Limiter: Sein Ausgang geht nicht über **Ceiling**, von -12 bis 0 dBTP, gemessen als True Peak, so wie der Meter misst. **Input** stellt die Verstärkung davor ein, von -12 bis +24 dB: höher begrenzt stärker und klingt lauter. **Release** bestimmt, wie schnell sich die Verstärkung nach kurzen Spitzen erholt, von 10 ms bis 1 Sekunde. Nach langem Begrenzen erholt sie sich bis zu 5-mal langsamer, damit gehaltenes Material nicht pumpt.
- OTA und VCA haben **Drive**, von -24 bis +12 dB, das einstellt, wie stark das Signal das Pedal ansteuert. Der Ausgangspegel bleibt etwa gleich, aber mehr Drive komprimiert früher und bringt mehr von der Rauheit der Schaltung.
- **Link**, standardmäßig an, gibt allen Kanälen einen gemeinsamen Detektor, sodass sie zusammen abgesenkt werden und das Stereobild hält. Schalte es aus, um jeden Kanal für sich zu komprimieren.
- Jedes Modell hat ein Standard-Preset, **OTA Default**, **VCA Default**, **FET Default**, **Optical Default**, **Variable-Mu Default**, **Tube Opto Default** und **Limiter Default**, das seine Regler auf ihre Standardwerte zurücksetzt; ein Doppelklick auf einen Regler setzt nur diesen zurück.
- Mit **Output**, **Level** oder **Gain** bei 50 % bleibt der Ausgang unter -1 dBFS, egal was sonst eingestellt ist, selbst bei den härtesten Anschlägen. Die Standardwerte nehmen etwa 10 dB von Spiel, das um -12 dBFS herum Spitzen hat; für leiseres Spiel, um -24 dBFS, dreh Sensitivity, Sustain oder Peak Reduction auf etwa 75 %. Bei Optical senkt mehr Peak Reduction auch den Pegel, wie beim Original: hol ihn mit Gain zurück, das weich abrundet, statt über Vollaussteuerung zu gehen. Die Standardwerte des Limiters lassen solches Spiel unverändert und fangen nur Spitzen ab.
- Variable-Mu und Tube Opto berechnen für jedes Sample eine ganze Röhrenschaltung und beanspruchen den Prozessor deshalb stärker als die anderen Modelle.
- Fast keine Latenz (4 Samples), außer beim Limiter: 2 ms (96 Samples bei 48 kHz), weil er vorausschaut. Curve gleicht sie aus, und Bypass behält dieselbe Verzögerung bei, damit sich das Timing beim Bypass nicht verschiebt. Beim Wechsel zum Limiter oder von ihm weg verschiebt es sich leicht. Mehrkanalig.

## De-Esser

Mildert die scharfen „s“- und „sch“-Laute einer Stimme und lässt den Rest in Ruhe. Er vergleicht sie damit, wie laut die Stimme zuletzt war, und arbeitet deshalb bei leisem wie bei lautem Gesang gleich; einen Schwellenwert musst du nicht einstellen.

- **Split**, die Voreinstellung, senkt nur die Höhen ab, sodass die Stimme ihren Körper behält. **Wide** senkt für diesen Moment den ganzen Klang ab, was bei Sprache natürlicher wirken kann.
- **Frequency** legt fest, wo die scharfen Laute beginnen, von 2 bis 12 kHz: niedriger für eine tiefe Stimme, höher für eine hohe. Schalte **Listen** ein, um nur das zu hören, was er wegnimmt: Das sollten nur die „s“-Laute sein. Hörst du darin Wörter, drehe Frequency auf oder Sensitivity zurück.
- **Sensitivity** legt fest, wie leise ein „s“ sein darf, um noch erfasst zu werden. Werden gewöhnliche Wörter dumpf, drehe es zurück.
- **Reduction** legt fest, wie weit er sie höchstens absenkt, bis zu 20 dB. Zu viel lässt eine Stimme lispeln.
- Der Balken unten zeigt, wie weit gerade abgesenkt wird.
- Setze ihn hinter einen Kompressor, der die „s“-Laute anhebt, und vor ein Delay oder einen Hall, die sie wiederholen würden. Keine Latenz. Mehrkanalig, alle Kanäle werden gemeinsam abgesenkt.

## Clipper

Begrenzt jeden Kanal hart an einem Ceiling zwischen -50 und 0 dBFS, als Schutz vor EQ-Anhebungen, mit Clipping-Anzeige. Zusätzlichen Schutz bietet er nur, wenn das Ceiling unter 0 dBFS liegt. Keine Latenz. Mehrkanalig.

## Volume

Ein Lautstärkepedal und ein automatisches Einschwellen. Wähle eines der Modelle mit den Tasten oben aus. Mehrkanalig, jeder Kanal auf demselben Pegel. Keine Latenz, außer bei Swell mit **Every Note**.

- **Curve** legt fest, wie der Pegel dem Pedal oder dem Anschwellen folgt. **Linear** ist gleichmäßig, **Audio**, die Voreinstellung, entspricht der Audio-Kennlinie eines echten Pedals, und **Steep** hebt den größten Teil der Lautstärke für das Ende auf. Ein verzerrender Amp oder Drive gleicht den Pegel an, sodass der Klang davor früh da zu sein scheint: probiere **Steep**, oder setze Volume dahinter.
- **Pedal** ist ein Lautstärkepedal.
  - **Position** reicht von der Ferse bei 0 % bis zur Spitze bei 100 %. Auf der Kurve Audio ist die Mitte 12 dB leiser. Weise ihr mit [MIDI Learn](midi-control.md) ein Expression-Pedal zu.
  - **Min Volume** legt den Pegel an der Ferse fest: Off für Stille oder bis 0 dB, sodass das Pedal zwischen einem leiseren und einem lauteren Pegel wechselt, etwa einem Rhythmus- und einem Solopegel.
- **Swell** blendet jeden Ton aus der Stille ein, für geigenartiges Anschwellen, ohne am Lautstärkeregler der Gitarre zu drehen.
  - **Rise** legt fest, wie lange jeder Ton zum Anschwellen braucht, von 50 ms bis 4 Sekunden.
  - **Sensitivity** legt fest, wie leise ein Ton sein darf und trotzdem anschwillt; leisere Töne bleiben stumm.
  - **Restart** legt fest, was das nächste Anschwellen startet. Mit **After Pause**, der Voreinstellung, bleibt ein Ton oben, bis der Klang verstummt ist, sodass erneutes Spielen in voller Lautstärke klingt. Mit **Every Note** startet ein neuer Ton das Anschwellen neu, auch über einem noch klingenden Ton, der auf 20 dB leiser abfällt und wieder anschwillt; ein Ton in der ersten Hälfte von **Rise** oder dicht nach dem letzten, wie die nächste Saite eines geschlagenen Akkords, schließt sich jedoch dem laufenden Anschwellen an. Ein ausklingender Ton wird gehalten, bis er 10 dB unter **Sensitivity** liegt, und dann ausgeblendet, bereit für den nächsten.
  - Setze Swell vor ein Delay oder einen Hall für Ambient-Flächen. Position bestimmt weiterhin den Pegel, sodass ein Expression-Pedal die Gesamtlautstärke bleibt. Mit **Every Note** wird der Klang um 10 ms verzögert, was Curve ausgleicht, damit der alte Ton abgesenkt werden kann, bevor der neue eintrifft. Mit Bypass gibt es keine Verzögerung.
- Der Balken unter den Reglern zeigt die momentane Verstärkung.

Die Produkt- und Firmennamen auf dieser Seite sind Marken ihrer Inhaber, die nicht mit Curve verbunden sind und es nicht unterstützen. Siehe [Produktnamen](curve-plugins.md#produktnamen).
