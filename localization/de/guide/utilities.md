# Hilfsmittel

## Gain

Lautstärkeanpassung von -96 dB bis +24 dB, mit Stummschalter. Mehrkanalig. 0 dB liegt in der Mitte des Reglers. Für mehr Verstärkung füge einen zweiten Gain-Node hinzu.

## Meter

Zeigt für alles, was du damit verbindest, eine von vier Ansichten. Mono oder Stereo, ohne Latenz.

- **Levels** zeigt RMS, gemittelt über etwa 300 ms (ein Sinus liegt 3 dB unter seinem Spitzenwert), True Peak in dBTP und die Stereokorrelation, wobei +1 Mono und -1 gegenphasig bedeutet.
- **VU** zeigt Zeigerinstrumente mit 300 ms Anstiegszeit, und du kannst wählen, welcher Pegel 0 VU anzeigt: -20, -18, -14 oder -10 dBFS.
- **Loudness** zeigt Momentary, Short-term und Integrated LUFS (ITU-R BS.1770 / EBU R128) mit dem Verlauf der letzten Minute.
- **Spectrum** zeigt die kombinierte Leistung beider Kanäle, und L/R legt sie getrennt übereinander.

Clip leuchtet 5 Sekunden lang, wenn ein Sample 0 dBFS überschreitet, und bleibt danach rot umrandet, bis du darauf klickst. Das Meter misst nur, wenn sein Fenster offen ist oder wenn das [Menüleisten-Panel](menu-bar-panel.md) es zeigt. Die integrierte Lautheit beginnt bei jedem Öffnen des Fensters neu.

Standardmäßig hat es keine Ausgänge, verbinde es also als Abzweig von einem beliebigen Pin. Um es in die Kette einzufügen, ergänze mit Configure Audio I/O Ausgänge. Der Ton läuft dann unverändert durch.

## A/B Switch

Schaltet zwischen Plug-ins oder Ketten um, um sie zu vergleichen oder um innerhalb eines Presets den Klang zu wechseln. Ein Umschalten blendet über 5 ms über, sodass es nicht knackt, und Curve gleicht Latenzunterschiede aus, sodass die Eingänge zeitgleich bleiben. Mono oder Stereo.

Im Menü gibt es zwei davon.

**A/B Switch (Inputs)** spielt einen seiner Eingänge. Verbinde dieselbe Quelle mit jedem Eingang, jeweils über seine eigenen Plug-ins.

- Klicke auf die Taste eines Eingangs oder drücke seinen Buchstaben (oder 1 bis 4), wenn sein Fenster vorne ist. Die Leertaste springt zum vorherigen zurück, um zwischen zwei zu wechseln.
- Die Eingänge sind **A** (Pins 1-2) und **B** (Pins 3-4). Klicke in seinem Fenster auf **3** oder **4**, um **C** (5-6) und **D** (7-8) hinzuzufügen. Entfernst du einen Eingang, gehen nur seine eigenen Verbindungen.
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

## Sample Delay

Samplegenaue Verzögerung von bis zu 2 Sekunden, angezeigt in Samples, Millisekunden oder Zentimetern, zur Lautsprecherausrichtung oder zum Synchronisieren von Ton und Video. Eine Änderung während der Wiedergabe kann ein kurzes Klicken verursachen. Mehrkanalig.

## Invert Phase

Kehrt die Polarität jedes Kanals um. Mehrkanalig.

## Mid/Side Encoder

Wandelt Links und Rechts in Mid auf dem ersten Pin und Side auf dem zweiten um. Stereo.

## Mid/Side Decoder

Wandelt Mid und Side zurück in links und rechts. Setze Encoder und Decoder um die getrennte Bearbeitung der beiden Pins herum. Der Hin- und Rückweg ist bit-exakt. Stereo.
