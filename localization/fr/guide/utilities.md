# Utilitaires

## Gain

Réglage du volume de -96 dB à +24 dB, avec un bouton de coupure du son. Multicanal. 0 dB se trouve au milieu du bouton. Pour plus de gain, ajoutez un second nœud Gain.

## Meter

Affiche l’une de cinq vues de ce que vous y connectez. Mono ou stéréo, sans latence.

- **Levels** affiche le RMS, moyenné sur environ 300 ms (une sinusoïde se lit 3 dB sous sa crête), le true peak en dBTP, le facteur de crête et la corrélation stéréo, où +1 correspond au mono et -1 à une opposition de phase. Le facteur de crête indique de combien la crête dépasse le RMS sur les 3 dernières secondes : la compression le réduit donc.
- **VU** affiche des vumètres à aiguille avec un temps de montée de 300 ms, et vous pouvez choisir le niveau qui indique 0 VU : -20, -18, -14 ou -10 dBFS.
- **Loudness** affiche les LUFS momentané, court terme et intégré (ITU-R BS.1770 / EBU R128), avec l’historique de la dernière minute. Il affiche aussi, depuis la dernière remise à zéro, la plage de loudness en LU (EBU Tech 3342 ; laissez-lui environ une minute), de combien la crête dépasse le loudness intégré, et le true peak le plus élevé.
- **Spectrum** affiche la puissance combinée des deux canaux. Le menu à côté de Clip peut afficher à la place les canaux gauche et droit séparément, ou un spectrogramme : les 20 dernières secondes, avec le niveau en couleur.
- **Stereo** affiche un vectorscope, la corrélation à chaque fréquence et la balance entre gauche et droite. Sur le vectorscope, le mono est une ligne verticale, et un son large s’étale sur les côtés. Les fréquences sous la ligne du milieu sont en opposition de phase et s’affaiblissent donc en mono.

Pour comparer deux sons, par exemple une source avec et sans vos plug-ins, cliquez sur **Compare**. Cela ajoute une seconde entrée, **B** (broches 3-4), et chaque vue affiche les deux. Curve compense toute différence de latence.

- La ligne du bas indique de combien B est plus fort que A, mesuré uniquement quand les deux ont du son.
- **Match Levels** trace les courbes de B dans Loudness et Spectrum comme si B était aussi fort que A. Les chiffres restent tels que mesurés.
- Spectrum affiche aussi la différence entre les deux, moyennée sur la durée choisie à côté de Match Levels. Pour comparer deux enregistrements différents, choisissez 5 minutes. Reset recommence les moyennes.
- Cliquez de nouveau sur **Compare** pour retirer B et ses connexions.

Clip s’allume pendant 5 secondes lorsqu’un échantillon dépasse 0 dBFS, puis reste entouré de rouge jusqu’à ce que vous cliquiez dessus. Le Meter ne mesure que lorsque sa fenêtre est ouverte, ou lorsque le [panneau de la barre des menus](menu-bar-panel.md) l’affiche. Le loudness intégré repart de zéro à chaque ouverture de la fenêtre.

Par défaut, il n’a pas de sorties : connectez-le donc en dérivation depuis n’importe quelle broche. Pour l’insérer dans la chaîne, ajoutez des sorties avec Configure Audio I/O ; l’audio le traverse alors sans modification. En comparaison, seul A passe.

## A/B Switch

Bascule entre des plug-ins ou des chaînes, pour les comparer ou pour changer de son au sein d’un même preset. Chaque bascule fait un fondu de 5 ms, sans clic, et Curve compense toute différence de latence, pour que les entrées restent synchrones. Mono ou stéréo.

Pour n’afficher qu’un grand bouton, qui passe au choix suivant, faites un clic droit sur le fond de la fenêtre et choisissez **Live Controls**. Cela reste ainsi à toutes les tailles.

Il y en a deux dans le menu.

**A/B Switch (Inputs)** joue l’une de ses entrées. Reliez la même source à chacune, à travers ses propres plug-ins.

- Cliquez sur le bouton d’une entrée, ou appuyez sur sa lettre (ou 1 à 4) quand sa fenêtre est au premier plan. Espace revient à la précédente, pour basculer entre deux.
- Les entrées sont **A** (broches 1-2) et **B** (broches 3-4). Cliquez sur **3** ou **4** dans sa fenêtre pour ajouter **C** (5-6) et **D** (7-8). Retirer une entrée ne retire que ses propres connexions.
- Ce qui est plus fort semble souvent meilleur : cliquez sur **Match Levels** et jouez quelques secondes pour comparer équitablement. Les entrées les plus fortes sont baissées au niveau de la plus faible, de 24 dB au maximum, et y restent. Cliquez de nouveau pour annuler. Si vous changez ensuite un niveau dans une chaîne, recommencez.
- En bypass, A joue.

**A/B Switch (Outputs)** envoie son unique entrée vers l’une de ses sorties, **A** à **D**, et les autres reçoivent du silence.

- Pour laisser un delay ou une réverb résonner quand vous changez de chaîne, faites passer chaque sortie par sa propre chaîne, puis reliez les deux chaînes à la même entrée après elles.
- Ou passez d’une destination à une autre, comme vos enceintes et votre casque, avec Headphone Crossfeed seulement sur le chemin du casque.
- En bypass, chaque sortie reçoit l’entrée.

Pour les deux :

- Pour basculer depuis un contrôleur MIDI, associez **Select** avec [MIDI Learn](midi-control.md).
- Double-cliquez ou cliquez avec le bouton droit sur un bouton pour lui donner un nom, comme Clean ou Lead, qui s’affiche aussi sur ses broches. Effacez le nom pour retrouver la lettre. Les touches restent les mêmes.
- Réduite, sa fenêtre est un seul bouton qui montre le choix actuel. Cliquez dessus pour passer au suivant.
- Pour l’inverser plus tard, cliquez avec le bouton droit sur son nœud et sélectionnez Configure Audio I/O. Retirez des bus avec **-** jusqu’à ce que le côté qui bascule n’en ait plus qu’un, puis ajoutez-les de l’autre côté avec **+**. Cela déconnecte toutes ses broches : reconnectez-les ensuite.

## Matrix Convolver

Joue un ensemble de réponses impulsionnelles (IR), chacune d’une entrée vers une sortie, par exemple pour corriger une pièce avec plusieurs enceintes et caissons de basses. De 1 à 16 entrées et sorties, réglées séparément, sans latence. Pour un baffle ou une réverbération, utilisez l’[IR Loader](amps-and-cabinets.md).

Un fichier texte énumère les IR, au format `.conf` de jconvolver, que d’autres logiciels peuvent écrire. Cliquez sur **Open...** ou déposez le fichier sur la fenêtre. Déposé sur l’éditeur, il crée un nouveau Matrix Convolver. Celui-ci envoie aussi deux enceintes vers un caisson de basses commun :

```
/convolver/new 2 3 256 65536
/impulse/read 1 1 1 0 0 0 1 left.wav
/impulse/read 1 3 0.5 0 0 0 1 left-to-sub.wav
/impulse/read 2 2 1 0 0 0 1 right.wav
/impulse/read 2 3 0.5 0 0 0 1 right-to-sub.wav
```

- **/convolver/new** donne le nombre d’entrées et de sorties. Curve ignore les deux nombres qui suivent.
- **/impulse/read** ajoute une IR : son entrée, sa sortie, son gain, son retard, son décalage, sa longueur, son canal dans le fichier et le fichier. Tout se compte à partir de 1. Le gain est un multiplicateur, pas en dB. Le retard, le décalage (ce qui est sauté au début du fichier) et la longueur sont en échantillons du fichier, et une longueur de 0 signifie tout le fichier. Les IR vers une même sortie s’additionnent.
- **/impulse/dirac** fait passer une entrée vers une sortie sans IR : entrée, sortie, gain et retard. **/impulse/copy** réutilise une IR : entrée, sortie, puis l’entrée et la sortie à copier.
- **/cd** donne le dossier des IR, à partir du dossier du fichier `.conf`, où elles sont cherchées sinon. Les lignes qui commencent par # sont des commentaires.

Chaque IR est jouée au niveau de son fichier, sans rien en retirer. Une IR à une autre fréquence d’échantillonnage est convertie, et la fenêtre l’indique.

- Le premier fichier ouvert donne au nœud les canaux nécessaires. Si un autre en demande davantage ensuite, la fenêtre a un bouton **Add Channels**. Vous pouvez aussi les régler avec Configure Audio I/O.
- Sans fichier ouvert, ou si le fichier contient une erreur, s’il manque une IR ou des canaux, il reste muet plutôt que d’envoyer un son non corrigé à vos enceintes. La fenêtre indique ce qui ne va pas, et à quelle ligne.
- Le bouton marche/arrêt coupe la correction : chaque entrée passe alors telle quelle vers la sortie du même numéro. Faites attention si une enceinte ou un caisson compte sur les IR comme filtre de séparation.
- Le préréglage enregistre l’emplacement du fichier, pas les IR. Cliquez sur **Reload** après les avoir modifiées. Réglez-le sur Vary by Scene pour donner à chaque [scène](presets.md) son propre fichier ; changer de scène fait un fondu d’un ensemble complet à l’autre.

## IR Capture

Crée une réponse impulsionnelle (IR) d’autres plug-ins, que l’[IR Loader](amps-and-cabinets.md) joue à leur place, par exemple pour utiliser le son d’un plug-in de baffle avec moins de CPU, ou sans le plug-in.

1. Connectez les sorties d’IR Capture au premier plug-in, et les sorties du dernier plug-in aux entrées d’IR Capture. Les plug-ins peuvent rester connectés comme ils le sont, et continuent de jouer.
2. Choisissez les canaux, puis cliquez sur **Capture**. Un son de test passe par des copies des plug-ins, avec leurs réglages actuels : vous ne l’entendez donc pas.
3. Cliquez sur **Save...**, puis sur **Open in IR Loader** pour ajouter un IR Loader avec l’IR.

- **Mono** capture la sortie gauche. **Mono to Stereo** capture les deux sorties, avec le même son aux deux entrées, par exemple pour une guitare dans une réverbération stéréo. **Stereo** capture aussi ce qui passe d’un côté à l’autre, comme dans une réverbération ou un crossfeed.
- Une IR ne contient que ce qui reste identique à tout niveau et à tout moment : EQ, baffles, réverbération et échos. Elle ne peut pas contenir de distorsion, de compression, ni de mouvement comme celui d’un chorus. IR Capture mesure au niveau où les plug-ins distordent le moins, et la fenêtre le signale si une IR ne peut pas les reproduire fidèlement.
- La latence déclarée par les plug-ins est retirée. Un EQ à phase linéaire a du son avant son pic, qui est conservé, et la fenêtre indique la latence que cela ajoute.
- Le fichier est un WAV 32 bits à virgule flottante à la fréquence d’échantillonnage de la session, de 30 secondes au plus, aussi fort que les plug-ins. Open in IR Loader désactive [Auto Level](amps-and-cabinets.md) pour que cela reste ainsi.
- Les plug-ins muets sont laissés de côté, et rien de ce qui est connecté depuis l’extérieur de la boucle n’est entendu. Il ne peut capturer ni Looper, Loop Player, Player, Metronome ou Audio Recorder, ni du matériel.

## NAM Capture

Crée un modèle NAM d’autres plug-ins, que le [NAM Loader](amps-and-cabinets.md#nam-loader) joue à leur place, surtout pour utiliser moins de CPU : un modèle en demande environ dix fois moins que le Guitar Amp. Le modèle est créé sur votre Mac, qui doit avoir une puce Apple.

1. Connectez la sortie de NAM Capture au premier plug-in, et la sortie du dernier plug-in à l’entrée de NAM Capture. Les plug-ins peuvent rester connectés comme ils le sont, et continuent de jouer.
2. Cliquez sur **Capture...** et choisissez où enregistrer le modèle. Un son de test passe par des copies des plug-ins : vous ne l’entendez donc pas. Le modèle est ensuite entraîné sur le résultat. Cela prend plusieurs minutes, par exemple environ 8 sur un M4 Pro. Vous pouvez fermer la fenêtre ou charger un autre préréglage pendant ce temps : tout NAM Capture montre où il en est.
3. La fenêtre indique à quel point le modèle est proche des plug-ins. Cliquez sur **Open in NAM Loader** pour ajouter un NAM Loader avec le modèle, aussi fort qu’eux.

- Un modèle convient aux amplis, aux pédales et aux autres distorsions. Laissez le baffle de côté et utilisez pour lui un [IR Loader](amps-and-cabinets.md#ir-loader) : une IR le reproduit exactement.
- Il ne peut pas contenir de réverbération, de delay, ni de mouvement comme celui d’un trémolo ou d’un chorus. S’il en trouve, il demande avant l’entraînement.
- Il est mono : un câble dans chaque sens suffit. Le son de test va aux deux côtés d’une entrée stéréo, et si les deux sorties d’un plug-in lui sont reliées, seule la gauche est capturée.
- Il contient les plug-ins avec leurs réglages actuels. Pour d’autres réglages, capturez de nouveau.
- Les plug-ins de Curve sont capturés avec Oversampling sur High, quel que soit leur réglage.
- L’entraînement utilise le processeur graphique. Si l’audio a déjà des coupures, elles peuvent s’aggraver pendant ce temps.
- Les plug-ins muets sont laissés de côté. Il ne peut capturer ni Looper, Loop Player, Player, Metronome ou Audio Recorder, ni du matériel.

### Utiliser moins de CPU pour un ampli

1. Coupez la réverbération et le trémolo de l’ampli. Si vous les utilisez, ajoutez plutôt un [Reverb](delay-and-reverb.md) ou un [Tremolo](modulation-and-filters.md) après lui.
2. Enregistrez le préréglage sous un nouveau nom, pour que celui avec l’ampli reste tel quel.
3. Capturez l’ampli seul, sans son baffle.
4. Faites un clic droit sur l’ampli et choisissez NAM Loader dans **Replace With**, qui garde ses connexions. Ouvrez-y le modèle, et réglez **Output Mode** sur **Raw**.

Pour changer plus tard les réglages de l’ampli, revenez au premier préréglage et capturez-le de nouveau. Pour la basse et le jeu doux, essayez d’abord Oversampling sur Low dans l’ampli : il y est plus proche de High qu’un modèle.

## Sample Delay

Retard par échantillons entiers allant jusqu’à 2 secondes, affiché en échantillons, millisecondes ou centimètres, pour aligner des enceintes ou synchroniser l’audio avec la vidéo. Le modifier pendant la lecture peut provoquer un bref clic. Multicanal.

## Invert Phase

Inverse la polarité de chaque canal. Multicanal.

## Mid/Side Encoder

Convertit la gauche et la droite en Mid sur la première broche et en Side sur la seconde. Stéréo.

## Mid/Side Decoder

Reconvertit Mid et Side en gauche et droite. Placez un encodeur et un décodeur de part et d’autre du traitement séparé des deux broches. L’aller-retour est exact au bit près. Stéréo.
