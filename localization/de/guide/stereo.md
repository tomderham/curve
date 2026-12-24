# Stereo

## Widener

Macht aus einem Mono-Klang Stereo oder ein Stereosignal breiter und sorgt dafür, dass es auch dann noch richtig klingt, wenn das Stereo zu Mono summiert wird, etwa auf einem Handy, einer Mono-PA im Club oder mit **Mono** im [Menüleisten-Panel](menu-bar-panel.md).

Wähle mit den Tasten oben ein Modell; beim Umschalten wird von einem zum anderen übergeblendet.

- **Double** fügt eine weitere Aufnahme des Parts hinzu, als hättest du ihn noch einmal gespielt oder gesungen: Ihr Timing driftet und ändert sich mit jeder Note, und Stimmung und Pegel weichen ein wenig ab, wie bei einem echten gedoppelten Part, statt einer verzögerten Kopie, die kammfiltert und flammt.
  - **Guitar** folgt jedem Anschlag, **Vocal** jeder Silbe, weicht weiter ab und nimmt die S-Laute des Doubles zurück.
  - **Side** legt den trockenen Klang nach links und das Double nach rechts, wie zwei auseinander gepannte Takes; **Center** lässt den trockenen Klang in der Mitte, mit einem Double auf jeder Seite.
  - **Tightness** reicht von einem lockeren Take bis zu einem engen, eingespielten, und **Level** stellt das Double gegen den trockenen Klang ein: Gesangsdoubles liegen oft 6 bis 10 dB darunter.
  - **Mono Fold** legt fest, was die Mono-Summe bekommt: Bei 0 % addieren sich die beiden Takes wie echte Takes, bei 100 % steckt das Double nur im Unterschied zwischen den Seiten, sodass du in Mono genau den trockenen Klang hörst.
  - **Bass Mono** hält alles darunter in der Mitte; ganz unten ist es aus.
  - **Quality** legt fest, wie Double die Zeit hält. **Live**, die Voreinstellung, hat keine Latenz, daher kommt das Double immer etwas nach dir. **Studio** hält den trockenen Klang 30 ms zurück (1.440 Samples bei 48 kHz), was Curve ausgleicht, sodass das Double vor ihm wie nach ihm kommen kann, wie bei einem echten zweiten Take: für Backing-Tracks und Aufnahmen statt zum Live-Spielen. Beim Umschalten zu oder von Studio, oder beim Bypass darin, wird es kurz still, während sich die Latenz ändert.
- **Micro-Pitch** ist der klassische Studio-Doubler: zwei Kopien des Klangs, eine einige Cent höher links und eine einige Cent tiefer rechts, jede etwas verzögert. **Detune** legt fest, wie weit, bis zu 50 Cent, **Delay L** und **Delay R**, wie weit jede Kopie hinterherläuft, von 6 bis 50 ms, **Mix** den trockenen Klang gegen die Kopien, und **Bass Mono** hält alles darunter in der Mitte.
- **Spread** macht Stereo aus einem Mono-Klang, etwa einem Synth, einem Keyboard oder einer Gitarre, ohne hörbare Verzögerung: Es fügt dem Unterschied zwischen den Seiten eine dekorrelierte Kopie hinzu, die sich in Mono aufhebt, sodass die Mono-Summe immer genau der trockene Klang ist. **Amount** legt fest, wie breit, und unter **Bass Mono** wird nichts verbreitert. Der Anschlag jeder Note bleibt etwas schmaler, sodass er scharf und mittig bleibt.
- **Width** macht einen Stereo-Eingang schmaler bis Mono (0 %), lässt ihn unverändert (100 %) oder macht ihn bis doppelt so breit (200 %). Nur der Unterschied zwischen den Seiten ändert sich, sodass die Mono-Summe gleich bleibt. Width braucht einen Stereo-Eingang, einzustellen mit Configure Audio I/O. Bei einem Mono-Klang bewirkt es nichts, auch an einem Stereo-Eingang, und das Fenster weist darauf hin.
  - **Guard**, standardmäßig an, hält die Breite über 100 % überall dort zurück, wo die Seiten gegeneinander außer Phase zu geraten beginnen, in Tiefen, Mitten und Höhen getrennt, sodass der Klang nicht hohl wird.
  - **Bass Mono** macht alles darunter mono; ganz unten ist es aus.
- Bei einem Stereo-Eingang doppeln Double und Micro-Pitch, was beiden Seiten gemeinsam ist, seine Mitte. Micro-Pitch und Doubles Center behalten außerdem das eigene Stereo des Eingangs; Doubles Side legt diese Mitte nach links, als Mono-Take. Der Ausgang ist Stereo, bei Mono- oder Stereo-Eingang. Keine Latenz, außer bei Doubles Studio.

## Stereo Utility

Links und Rechts tauschen, Mono-Summe, nur links oder rechts, und Stereobreite von 0 bis 200 %. Stereo.

## Pan

Platziert einen Mono-Eingang im Stereoausgang, mit einem Pan-Gesetz von 0, -3, -4,5 oder -6 dB in der Mitte. Mit einem Stereoeingang, eingestellt über Configure Audio I/O, wirkt es als Balance-Regler.
