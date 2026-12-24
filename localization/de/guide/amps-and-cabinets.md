# Verstärker und Boxen

Um einen Verstärker aus Dateien aufzubauen, lade ein Verstärkermodell in den NAM Loader und dahinter eine Box in einen IR Loader. Setze Pedale, etwa [Drive](drive-and-saturation.md), davor und Delay und Reverb dahinter.

## NAM Loader

Spielt ein Neural-Amp-Modeler-Modell (eine .nam-Datei): einen Verstärker, ein Pedal oder einen Verstärker mit seiner Box, von einem neuronalen Netz dem echten Gerät abgenommen. Tausende werden kostenlos online geteilt, zum Beispiel auf TONE3000. Er spielt sie so wie das offizielle Neural-Amp-Modeler-Plug-in, sodass ein Modell in Curve gleich klingt. Der Ausgang ist stereo, bei Mono- oder Stereo-Eingang; ein Stereo-Eingang wird zuerst zu mono gemischt, wie es das offizielle Plug-in tut.

- **Open...** öffnet ein Modell, oder du ziehst eines auf das Fenster. ◀ und ▶ springen zum vorigen und nächsten Modell im selben Ordner, nach dem letzten wieder zum ersten, und ein Klick auf den Namen listet die Modelle des Ordners auf, Ordner für Ordner, mit einer Suche in allen. Solange keine geöffnet ist, suchen sie in deinem Ordner „Dokumente“ oder in dem Ordner, der in den Preferences im Tab Files gewählt ist.
- Das Fenster zeigt, welche Art Modell es ist, seine Samplerate und ob es seine Lautheit und die Pegel angibt, bei denen es aufgenommen wurde.
- Das Preset speichert, wo die Datei liegt, nicht die Datei selbst. Wurde sie verschoben, zeigt das Fenster File not found, und der Eingang läuft unverändert durch, bis sie wieder da ist. Ein Modellwechsel senkt den Klang kurz ab, damit es nicht knackt. Setze den NAM Loader auf Vary by Scene, damit jede [Szene](presets.md) ihr eigenes Modell hat.
- Ein Modell nur eines Verstärkers oder eines Pedals hat keine Box: setze einen **IR Loader** mit einer Box-IR dahinter. Ein Modell eines ganzen Rigs mit seiner Box braucht keinen.
- Der NAM Loader hat kein eigenes Gate: setze ein **Noise Gate** dahinter und schalte **Sidechain** ein, mit dem Eingang des Interfaces an seinen Sidechain-Pins, damit es nach der sauberen Gitarre entscheidet und auch das Rauschen wegschneidet, das das Modell hinzufügt.
- **Input** legt den Pegel ins Modell fest: mehr treibt es härter an, wie es eine lautere Gitarre oder ein Booster täte.
- **Bass**, **Middle** und **Treble** formen den Klang nach dem Modell, neutral bei 5.
- **Output** legt den Ausgangspegel fest.
- **Output Mode** legt fest, wie laut ein Modell spielt. Modi, die ein Modell nicht kann, sind abgeblendet und wirken bei ihm nicht.
  - **Raw** spielt das Modell so laut, wie es herauskommt.
  - **Normalized**, die Voreinstellung, bringt jedes Modell auf dieselbe Lautheit, nach dem, was das Modell über sich angibt, sodass du ohne Pegelsprünge zwischen Modellen wechseln kannst.
  - **Calibrated** spielt das Modell so laut, wie das aufgenommene Gerät war, nach dem Pegel, bei dem das Modell aufgenommen wurde, und dem deines Interfaces.
- **Calibrate Input** und der Pegel daneben beschreiben dein Interface, sind also eine Einstellung für jeden NAM Loader in jedem Preset. Stelle den Pegel auf den Eingangspegel deines Interfaces bei 0 dBFS in dBu, laut seinen technischen Daten (anfangs 12 dBu). Mit Calibrate Input an wird ein Modell, das den Pegel angibt, bei dem es aufgenommen wurde, von derselben Gitarre so angetrieben wie das echte Gerät: Input kommt dann noch hinzu.
- **Slim** erscheint bei einem verschlankbaren Modell, das mehrere Größen eines Netzes enthält: von seinem kleinsten, das am wenigsten CPU braucht (0 %), bis zum ganzen (100 %, die Voreinstellung). Eine Änderung lädt das Modell neu.
- Modelle werden bei einer Samplerate gemacht, fast immer 48 kHz. Bei 48 kHz gibt es keine Latenz. Bei einer anderen Rate läuft das Modell bei seiner eigenen zwischen zwei Resamplern, was etwas Latenz hinzufügt, zum Beispiel 27 Samples bei 44,1 kHz, die Curve ausgleicht; das Fenster zeigt dann beide Raten und die Latenz.
- Ein Modell braucht mehr CPU als die meisten Plug-ins: ein Standardmodell wenige Prozent eines Kerns, ein großes mehr.
- Zu seinen [Custom Controls](curve-plugins.md#fenster) können Next Model und Previous Model gehören.
- Neural Amp Modeler ist ein Open-Source-Projekt von Steven Atkinson; der NAM Loader verwendet dessen Code (MIT-Lizenz). TONE3000 ist eine Marke ihres Inhabers, der nicht mit Curve verbunden ist.

## IR Loader

Spielt eine Impulsantwort (IR) aus einer Datei. Der Ausgang ist stereo, bei Mono- oder Stereo-Eingang.

Eine IR hält fest, wie ein Raum oder ein Gerät auf einen einzelnen Klick antwortet, sodass alles, was du hindurchspielst, klingt, als würde es dort gespielt: eine Gitarrenbox mit ihrem Mikrofon, ein Zimmer, ein Saal, ein Feder- oder Plattenhall oder jede andere IR, auch selbst gemachte.

- **Open...** öffnet eine IR, eine WAV-, AIFF-, FLAC- oder CAF-Datei, oder du ziehst eine auf das Fenster. ◀ und ▶ springen zur vorigen und nächsten IR im selben Ordner, nach der letzten wieder zur ersten, und ein Klick auf den Namen listet die IRs des Ordners auf, Ordner für Ordner, mit einer Suche in allen. Solange keine geöffnet ist, suchen sie in deinem Ordner „Dokumente“ oder in dem Ordner, der in den Preferences im Tab Files gewählt ist.
- **Kanäle:** Eine Mono-Datei spielt auf beiden Seiten, eine Stereo-Datei links nach links und rechts nach rechts. Eine Datei mit vier Kanälen ist True Stereo: links nach links, links nach rechts, rechts nach links und rechts nach rechts.
- Das Fenster zeigt Kanäle, Länge und Samplerate der IR sowie ihren Pegel über die Zeit oder, wenn sie so kurz ist wie die einer Box, ihren Frequenzgang, der Length, Low Cut und High Cut folgt. Eine IR mit anderer Samplerate wird beim Laden umgerechnet. Von einer längeren Datei werden nur die ersten 30 Sekunden verwendet.
- Das Preset speichert, wo die Datei liegt, nicht die Datei selbst. Ist sie verschoben, zeigt das Fenster File not found, und der Eingang geht unverändert durch, bis die Datei wieder da ist oder du eine andere öffnest. Setze den IR Loader auf Vary by Scene, damit jede [Szene](presets.md) ihre eigene IR hat, zum Beispiel eine andere Box für ein Solo; ein Wechsel der IR blendet von einer zur anderen über.
- **Length** legt fest, wie viel der IR ab ihrem Anfang spielt, um einen Hall oder das Nachklingen einer Box zu kürzen: unter 100 % fällt der Rest weg, und was bleibt, blendet über sein letztes Fünftel aus. Bei einer längeren IR, etwa einem Hall, schattiert das Fenster, was wegfällt.
- **Pre-delay** hält den Klang der IR um bis zu 250 ms zurück, für Abstand zwischen einem Ton und seinem Hall.
- **Low Cut** und **High Cut** filtern den Klang der IR; an den Enden ihres Bereichs sind sie aus.
- **Width** macht den Klang der IR schmaler, bis mono (0 %), oder breiter, bis doppelt so breit (200 %). **Level** legt seinen Pegel fest.
- **Auto Level**, anfangs an, bringt jede IR etwa auf den Pegel ihres Eingangs, sodass du IRs bei gleichem Pegel vergleichen und wechseln kannst. Aus ist eine IR so laut, wie ihre Datei es vorgibt.
- **Mix** stellt den Eingang gegen den Klang der IR, vom Eingang allein bis zum Klang der IR allein; dazwischen mischt es zum Beispiel eine direkte Gitarre mit ihrer Box.
- Zu seinen [Custom Controls](curve-plugins.md#fenster) können Next IR und Previous IR gehören.
- Keine Latenz, wie lang die IR auch ist. Eine lange IR, etwa ein Saal, braucht mehr CPU als eine kurze, etwa eine Box, aber selbst eine 10 Sekunden lange True-Stereo-IR bei 96 kHz braucht nur wenige Prozent eines Kerns.
