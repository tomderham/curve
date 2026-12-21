# Kopfhörer-EQ und AutoEQ

Curve kann einen Parametric EQ anhand eines gemessenen Kopfhörerprofils einrichten, sodass du den Frequenzgang deiner Kopfhörer für den gesamten Ton deines Mac korrigieren kannst.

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
