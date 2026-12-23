# Curve Plug-ins

Curve enthält die folgenden Plug-ins. Um ein Plug-in zu einem Preset hinzuzufügen, klicke mit der rechten Maustaste auf den Hintergrund des Editors und wähle Curve Plug-ins. Dort sind sie unter Überschriften gruppiert, die Tools zuerst.

Zeige in einem ihrer Fenster auf ein Bedienelement, um zu sehen, was es tut, egal ob der Editor geöffnet ist oder nicht.

Verkleinerst du das Fenster von Meter, Tuner, Audio Recorder, Looper, Player, Metronome oder Music Remote, etwa damit es in ein Bühnenlayout passt, behält es die Bedienelemente, mit denen du spielst, und lässt Optionen weg, je kleiner es wird. Vergrößere es, um sie zurückzubekommen.


Die Fenster von Graphic EQ, Exciter, Gain, Volume, Compressor, Clipper, Pan, Stereo Utility, Widener, Delay, Headphone Crossfeed, Headphone Speaker Emulation, IR Loader, NAM Loader, Noise Gate, A/B Switch und der Effekte (BBD Modulation, Digital Delay, Drive, Envelope Filter, Phaser, Pitch, Reverb, Resonator, Saturation, Tape Echo und Tremolo) lassen sich in der Größe ändern, und ihre Bedienelemente wachsen oder schrumpfen mit. Die mit einem Fußschalter zeigen, klein genug, nur noch den Fußschalter, etwa um es aus einem Bühnenlayout heraus zu schalten. Die Titelleiste des Fensters nennt das Modell, etwa Rodent; zeigen die Titelleisten gesperrter Fenster nichts (Nothing), steht der Name stattdessen über dem Fußschalter oder über den Live Controls oder Custom Controls. Compressor, Graphic EQ, NAM Loader, Noise Gate, Volume und die Effekte zeigen zunächst nur die Bedienelemente, mit denen du spielst, etwa die Regler des Pedals. A/B Switch, Delay, Gain, Pan und Stereo Utility haben keinen Fußschalter und lassen sich nur so weit verkleinern, wie ihre Bedienelemente lesbar bleiben.

Die grüne Taste in der Titelleiste bringt jedes dieser Fenster auf eine Größe, in der alle Bedienelemente zu sehen sind, und wieder zurück.

Damit ein Fenster in jeder Größe dasselbe zeigt, klicke mit der rechten Maustaste auf seinen Hintergrund oder seinen Fußschalter, oder nutze Plug-in Window Shows im Menü seines Nodes, und wähle Live Controls (die Bedienelemente, mit denen du spielst, und der Fußschalter), Custom Controls (die, die du auswählst) oder Footswitch Only. Mit Native UI richtet sich der Inhalt wieder nach der Fenstergröße. Clipper, Exciter, Headphone Crossfeed, Headphone Speaker Emulation, IR Loader und Widener haben keine Live Controls. Clipper, Headphone Crossfeed und Headphone Speaker Emulation haben statt des Fußschalters eine Ein-/Aus-Taste, daher steht in ihrem Menü Power Button Only. Auch Gain, Pan, Stereo Utility, Delay und A/B Switch haben eine Ein-/Aus-Taste und zeigen in jeder Größe alle Bedienelemente. Die grüne Taste zeigt weiterhin alle Bedienelemente und bringt das Fenster dann wieder in den vorherigen Zustand. Die Auswahl wird als Teil des Fensterlayouts gesichert. In einer anderen App, mit Curves Effekten als Plug-ins, gilt sie, bis das Fenster geschlossen wird, und es gibt keine Custom Controls.

Custom Controls zeigt bis zu acht Bedienelemente, die du auswählst, neben dem Fußschalter. Zu Beginn sind es die, mit denen du spielst. Klicke auf das + dahinter, um andere zu wählen, oder klicke mit der rechten Maustaste auf eines, um es zu verschieben oder zu entfernen, wie bei [anderen Plug-ins](editor.md). Ein Bedienelement, das das aktuelle Modell nicht verwendet, wird abgeblendet und behält seinen Platz. Bei IR Loader sind auch Next IR und Previous IR möglich, bei NAM Loader Next Model und Previous Model.

Die meisten Effektfenster sind wie die Front eines Geräts aufgebaut: Die wichtigsten Regler sitzen auf einem Panel, die feineren Regler und die Ergänzungen von Curve darunter. Ein Fenster im Panel zeigt, was der Effekt bei den aktuellen Einstellungen tut, vom Effekt selbst berechnet, und wird neu gezeichnet, wenn du sie änderst; es bewegt sich nicht mit deinem Spiel. BBD Modulation und Phaser zeigen ihre Modulation, Analog Delay seine Wiederholungen; Envelope Filter, wie sein Filter zwei gezupften Noten folgt; Compressor, die zwei Noten vorher und nachher; Tremolo, seinen Pegel über die Zeit; Saturation und Drive, einen Sinus vorher und nachher; Tape Echo, sein Band und die Köpfe, die Mode wählt; Reverb und Digital Delay, was auf einen kurzen Rauschstoß folgt; Exciter, einen Ton bei Tune und die Obertöne, die er ihm hinzufügt; Resonator, den Akkord, den er in rosa Rauschen klingen lässt; Graphic EQ, seinen Frequenzgang; Headphone Crossfeed, wie viel vom Klang einer Seite jedes Ohr erreicht; Headphone Speaker Emulation, den Klang des Raums nach dem der Lautsprecher; Widener, die Pegel in der Mitte und an den Seiten; IR Loader, die IR; und Pitch, die Tonhöhe, die herauskommt, in Halbtönen gegenüber deinem Ton (bei Bend, während das Pedal von der Ferse zur Spitze und zurück geht oder Hold gedrückt und losgelassen wird). Beim Noise Gate ist das Fenster seine Live-Anzeige, und Live-Anzeigen, etwa die aktuelle Rate des Tremolo, stehen ebenfalls im Fenster.

Die meisten dieser Fenster haben oben eine Leiste. Klicke auf ? an ihrem rechten Ende, um den Teil dieser Anleitung zu öffnen, der das Plug-in beschreibt. Die Effekte mit Presets (BBD Modulation, Compressor, Digital Delay, Drive, Envelope Filter, Exciter, Graphic EQ, Noise Gate, Phaser, Pitch, Resonator, Reverb, Saturation, Tape Echo, Tremolo, Volume und Widener) zeigen dort auch den Namen des aktuellen Presets. Klicke auf den Namen, um eines der Factory Presets oder eines deiner User Presets zu laden, oder klicke auf ‹ oder ›, um durch sie zu blättern. Ein * hinter dem Namen bedeutet, dass sich eine Einstellung geändert hat, seit das Preset geladen wurde.

Im selben Menü sichert Save As... die aktuellen Einstellungen als eigenes Preset, und Save, Rename... und Delete ändern das geladene. Deine Presets liegen in ~/Library/Audio/Presets/Curve, in einem Ordner je Effekt; Show User Presets in Finder öffnet ihn. Ein Preset zu laden lässt Bypass, wie es ist, ebenso Bedienelemente, die du spielst statt einstellst, etwa Freeze in Reverb. Ein Curve-Preset speichert die Einstellungen jedes Plug-ins zusammen mit dem Namen des Presets, aus dem sie stammen. Machst du das Fenster klein genug, verschwindet die Leiste.

## Ein Plug-in finden

- [Werkzeuge und Wiedergabe](tools-and-playback.md): Transport, Score Viewer, Music Remote, Audio Recorder, Looper, Player, Loop Player, Metronome
- [EQ und Dynamik](eq-and-dynamics.md): Parametric EQ, Graphic EQ, Exciter, Gain, Volume, Noise Gate, Compressor, Clipper, Meter
- [Verstärker, Kopfhörer und Stereo](amps-headphones-stereo.md): IR Loader, NAM Loader, Headphone Crossfeed, Headphone Speaker Emulation, Pan, Stereo Utility, Widener, Mid/Side Encoder, Mid/Side Decoder, Delay, Invert Phase, A/B Switch
- [Stimmen und Pitch](tuning-and-pitch.md): Tuner, Pitch, Resonator
- [Drive und Saturation](drive-and-saturation.md): Drive, Saturation
- [Modulation und Filter](modulation-and-filters.md): BBD Modulation, Phaser, Tremolo, Envelope Filter
- [Delay und Reverb](delay-and-reverb.md): Digital Delay, Tape Echo, Reverb

## Per MIDI Learn steuerbare Regler

Unter [MIDI-Steuerung](midi-control.md) findest du, was jedes Plug-in bereitstellt.
