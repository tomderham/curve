# Kopfhörer-EQ und Korrektur

Kopfhörer klingen selten ausgewogen, und sie verlegen den Klang in deinen Kopf. Curve kann beides korrigieren:

- **Parametric EQ** gleicht den Frequenzgang deiner Kopfhörer anhand eines gemessenen Profils aus.
- **Headphone Crossfeed** lässt jedes Ohr ein wenig von der anderen Seite hören, wie bei Lautsprechern.
- **Headphone Speaker Emulation** geht weiter und stellt zwei Lautsprecher in einen Raum um dich herum.

Um sie mit mehr als einem Preset zu verwenden, setze sie in [den Master](master.md). Wie du auch den Ton deines Macs korrigierst, steht unter [Loopback und Systemaudio](loopback.md).

## Ein AutoEQ-Kopfhörerprofil verwenden

Dafür ist eine Internetverbindung erforderlich.

1. Klicke mit der rechten Maustaste auf den Hintergrund des Editors und wähle Curve Plug-ins > Parametric EQ (import from AutoEQ...).
2. Gib im Suchfeld dein Kopfhörermodell ein, zum Beispiel HD 650 oder AirPods.
3. Wähle ein Ergebnis aus, um seine Frequenzkurve und Filter zu sehen.
4. Klicke auf Use this EQ. Curve erstellt einen Node Parametric EQ mit diesen Einstellungen.
5. [Verbinde den Node](editor.md) mit deiner Kette.
6. Wähle Save As Preset..., um ihn zu behalten.

Um stattdessen einen vorhandenen Node Parametric EQ zu aktualisieren, klicke mit der rechten Maustaste darauf und wähle Import EQ from AutoEQ...

Fehlt ein Kopfhörermodell, klicke auf Sync Index, um nach neuen Einträgen in der AutoEQ-Datenbank zu suchen.

## Feinabstimmung oder andere Profile finden

- Um Zielkurven und Klangcharakter anzupassen, verwende [autoeq.app](https://autoeq.app) und exportiere die EQ-Kurve.
- Wenn deine Kopfhörer nicht aufgeführt sind, kannst du es auch mit [squig.link](https://squig.link) versuchen, das Community-Messungen von Kopfhörern und IEMs bietet.

## Eine EQ-Datei importieren

Curve importiert EQ-Kurven aus AutoEQ, Squig.link und REW in `.txt`-, `.csv`-, `.tsv`- oder `.eq`-Dateien.

- Um einen neuen Node zu erstellen, klicke mit der rechten Maustaste auf den Hintergrund des Editors und wähle Curve Plug-ins > Parametric EQ (import from file...), oder ziehe die Datei auf das Editorfenster.
- Um einen vorhandenen Node Parametric EQ zu aktualisieren, klicke mit der rechten Maustaste darauf und wähle Import EQ from file... Du kannst die Datei auch auf sein Fenster ziehen.

## Den EQ von Hand anpassen

Doppelklicke auf den Node Parametric EQ, um sein Fenster zu öffnen. Es zeigt den EQ als Grafik. Um stattdessen Apples eigenes Fenster zu sehen, klicke mit der rechten Maustaste auf den Node und wähle Plug-in Window Shows und dann Native UI.

- Die Grafik zeigt den Frequenzgang des EQ, so wie Apples EQ ihn berechnet, mit einem nummerierten Punkt für jedes eingeschaltete Band.
- Ziehe einen Punkt, um Frequenz und Gain seines Bands zu ändern. Halte Umschalt gedrückt für feinere Änderungen.
- Scrolle oder wische auf einem Punkt nach oben, um sein Band schmaler zu machen, oder nach unten, um es breiter zu machen. Du kannst auch die Finger zusammen- oder auseinanderziehen.
- Doppelklicke auf eine leere Stelle, um dort ein Band einzuschalten. Doppelklicke auf einen Punkt, um sein Band auszuschalten.
- Klicke mit der rechten Maustaste auf einen Punkt, um den Filtertyp seines Bands zu ändern.
- Hinter dem Frequenzgang siehst du in Echtzeit das Spektrum des Klangs, der in den EQ hineingeht, mit seiner Skala in dBFS rechts. Um den Klang am Ausgang, beides oder nichts davon zu sehen, klicke mit der rechten Maustaste auf die Grafik und wähle Spectrum und dann Output, Input and Output oder Off. Die Auswahl wird mit dem Preset gespeichert.
- Die Liste unter der Grafik zeigt jedes Band, mit seiner Breite sowohl als Q als auch in Oktaven. Ziehe einen Wert nach oben oder unten, um ihn zu ändern, oder doppelklicke darauf, um einen neuen einzugeben.

Um wieder Apples Fenster zu sehen, klicke auf den grünen Knopf in der Titelleiste des Fensters, oder klicke mit der rechten Maustaste auf die Grafik und wähle Show Native UI. Klicke erneut auf den grünen Knopf, um zur Grafik zurückzukehren.

## Headphone Crossfeed

Mit Kopfhörern hört jedes Ohr nur seinen eigenen Kanal. Crossfeed lässt jedes Ohr auch den anderen Kanal hören, leiser und etwas später, so wie es den anderen Lautsprecher hören würde, für natürlicheres Stereo. Stereo.

- **Classic** ist ein Crossfeed mit starker Bassmischung.
- **Natural** ist wie Lautsprecher in einem Winkel (**Angle**) zu beiden Seiten von dir (15 bis 60 Grad), mit der Verzögerung zwischen den Ohren eines echten Kopfes, sodass Klänge weiter außen an den Seiten sitzen. Ein Klang in der Mitte kommt genau so heraus, wie er hineinging.
- **Amount** bestimmt die Stärke.

Mit der Ein/Aus-Taste in seinem Fenster kannst du mit und ohne vergleichen.

## Headphone Speaker Emulation

Zwei Lautsprecher in einem Raum, auf Kopfhörern. Wähle ein Modell mit den Tasten oben. In beiden Modellen bestimmt **Ambience**, wie laut der Raum gegenüber den Lautsprechern ist (ganz unten, Off, bleibt nur der Direktschall der Lautsprecher). Stereo.

![Headphone Speaker Emulation mit dem Modell Natural](images/speaker-emulation@2x.png)

### Classic

Der Klang eines Regieraums: der Headphone Crossfeed mit einigen frühen Reflexionen und dem Klang des Raums.

- **Size** lässt die Reflexionen des Raums später kommen und seinen Klang länger dauern, oder umgekehrt.
- **Damping** verkürzt, wie lange die Höhen nachklingen, für einen trockeneren, dunkleren Raum.

### Natural

Ein Raum, den du einrichtest. Es berechnet die Reflexionen an jeder Wand, am Boden und an der Decke, die Bassresonanzen des Raums und wie lange er nachklingt, alles gehört durch einen in einem reflexionsarmen Raum gemessenen Kopf. Es beginnt als gut behandelter Regieraum: Ändere von dort aus die Größe des Raums, drehe Treatment zurück für einen länger klingenden Raum, oder drehe Reflections auf, um seine Wände deutlicher zu hören.

Der Raum:

- **Width**, **Length** und **Height** legen seine Größe fest.
- **Treatment** legt fest, wie viel seine Wände schlucken, von kahl bis stark behandelt.
- **Finish** legt fest, woraus Behandlung und Boden bestehen. **Panels**, poröse Platten und Teppich, schlucken die Höhen mindestens so stark wie die Mitten, sodass der Klang beim Ausklingen dunkler wird. **Wood**, Holzlamellen und ein Holzboden, schluckt die Mitten stärker als die Höhen, für einen helleren Raum.
- **Reflections** legt fest, wie viel vom Klang als klare Reflexionen zurückkommt, statt in den Raumklang gestreut zu werden.
- **Console** stellt ein Mischpult vor dich, dessen Oberseite einen Teil des Lautsprecherklangs zu deinen Ohren hinauf reflektiert und einen Teil dessen abschirmt, was vom Boden kommt.
- **Room EQ** korrigiert den Bass des Raums, wie es das EQ eines Regieraums täte.

Die Lautsprecher:

- **Monitors** legt ihre Art fest: **Mains**, in die Vorderwand eingebaut, oder **Midfield**-, **Coaxial**- oder **Nearfield**-Lautsprecher auf Ohrhöhe. Mains strahlen den Schall enger ab als die anderen und reichen tiefer in den Bass.
- **Distance** und **Angle** legen fest, wo sie stehen. Jede Art von Lautsprecher beginnt in der Entfernung, aus der sie üblicherweise gehört wird, bis du Distance selbst einstellst. Ist der Raum für eine Einstellung zu klein, zeigen Distance und Angle stattdessen, was hineinpasst; in einem größeren Raum gilt deine Einstellung wieder.
- **Hold Level** hält die Lautsprecher bei jeder Distance gleich laut, sodass beim Entfernen vor allem der Raum stärker hervortritt. Ausgeschaltet werden sie leiser, wenn sie sich entfernen, wie echte Lautsprecher.
- Bei Mains sitzt du dort, wo Distance dich hinsetzt. Bei den anderen sitzt du 38 % der Raumlänge von der Stirnwand entfernt, oder weiter, wenn die Lautsprecher den Platz brauchen.

Dein Kopf:

- **Head** und **Pinna** passen diesen Kopf an deinen an: Ein größerer Kopf hört die Lautsprecher weiter auseinander, größere Ohren verschieben die Spitzen und Senken der Höhen nach unten.
- Beim Laden eines [Presets](curve-plugins.md#presets-für-ein-einzelnes-plug-in) dieses Plug-ins bleiben **Head** und **Pinna**, wie sie sind, denn sie passen zu deinem Kopf, nicht zum Raum.

Nach einer Änderung zeigt Natural **Updating…**, bis der neue Raum berechnet ist, was bei einem großen, kahlen Raum einige Sekunden dauern kann. Bis dahin hörst du die vorherigen Einstellungen.

### Wie Natural seinen Raum berechnet

Natural spielt keine Aufnahme eines Raums ab. Es berechnet ihn aus deinen Einstellungen, als vier Impulsantworten, von jedem Lautsprecher zu jedem Ohr, und spielt deinen Klang ohne Latenz durch sie ab. Dabei geht es davon aus, dass dein Kopf an einer festen Position bleibt und immer in dieselbe Richtung zeigt. Sie bestehen aus diesen Teilen:

- **Der Direktschall** kommt aus der Richtung jedes Lautsprechers, mit den Unterschieden in Zeit, Pegel und Klang zwischen den Ohren, die ein Kunstkopf hat. Sie stammen aus den SADIE-II-Messungen der University of York.
- **Die ersten Reflexionen** werden mit der Spiegelschallquellen-Methode berechnet: Jede Wand, der Boden und die Decke wirken als akustischer Spiegel, sodass eine Reflexion wie ein weiterer Lautsprecher dahinter klingt. Natural findet jeden Weg mit bis zu drei Reflexionen, etwa 40 pro Lautsprecher. Die Länge des Wegs bestimmt, wie spät und wie leise er ankommt, jede getroffene Fläche schluckt einen Teil, und die Luft nimmt etwas Höhen weg. Lautsprecher strahlen zur Seite weniger Höhen ab, daher klingt ein Weg, der schräg abgeht, dumpfer. Jede Reflexion erreicht die Ohren dann aus ihrer eigenen Richtung, durch den Kopf.
- **Die Flächen** schlucken bei jeder Frequenz einen anderen Anteil, nach veröffentlichten Messungen und im tiefsten Bass nach der Theorie. Unbehandelte Wände sind aus Gipskarton, der unbehandelte Boden aus Beton, bei Wood aus Parkett. Treatment bedeckt einen wachsenden Teil jeder Fläche: mit Mineralfaserplatten, einer Bassfalle an der Rückwand und Teppich oder, bei Wood, mit Lamellen an den Seitenwänden.
- **Streuung** ist das, was eine Wand in alle Richtungen zurückwirft statt wie ein Spiegel. Unebene Flächen streuen im Bass wenig und weiter oben mehr, und Natural folgt dafür einer veröffentlichten Kurve. Reflections bestimmt, wie stark sie ist: Was eine Wand streut, wird den klaren Reflexionen entnommen und geht in den Diffusschall über.
- **Der Diffusschall** ist das, was übrig bleibt, wenn es zu viele Reflexionen gibt, um sie zu unterscheiden, und sie von überall kommen. Er ist Rauschen, in Terzbändern geformt. Jedes Band klingt in der Zeit aus, die Eyrings Nachhallformel für Größe, Flächen und Luft des Raums ergibt. Wie laut er ist, folgt aus dem Abstand zu den Lautsprechern, daraus, wie breit sie abstrahlen, und wie viel der Raum schluckt. Er baut sich auf, während die ersten Reflexionen eintreffen, und ist an beiden Ohren so ähnlich wie bei einem echten Kopf: im Bass fast gleich, in den Höhen verschieden.
- **Der Bass des Raums** wird getrennt berechnet, denn tiefe Töne bringen einen Raum bei bestimmten Frequenzen zum Schwingen, was Rauschen nicht nachbilden kann. Unterhalb der Schroeder-Frequenz, etwa 100 Hz in dem Raum, mit dem Natural beginnt, verfolgt es jede Reflexion, bis der Klang ausgeklungen ist. Zusammen ergeben sie die Resonanzen des Raums und die Überhöhungen und Einbrüche an deinem Platz. In der Oktave darüber geht das in die anderen Teile über. Ein großer, kahler Raum hat Millionen dieser Reflexionen, deshalb dauert seine Aktualisierung am längsten.
- **Das Mischpult** ist zu klein, um lange Wellen zu reflektieren, deshalb wirft es Mitten und Höhen zurück, aber wenig Bass. Ebenso schirmt es dich von den Mitten und Höhen der Reflexionen ab, die durch es hindurchgehen würden.

Der Raum ist immer ein rechteckiger Kasten, bis auf das Mischpult leer.
