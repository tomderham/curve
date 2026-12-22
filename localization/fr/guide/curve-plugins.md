# Curve Plug-ins

Curve comprend les plug-ins suivants. Pour ajouter un plug-in à un preset, cliquez avec le bouton droit sur l’arrière-plan de l’éditeur et sélectionnez Curve Plug-ins. Ils y sont regroupés sous des rubriques, les outils en premier.

Placez le pointeur sur une commande dans l’une de leurs fenêtres pour voir ce qu’elle fait, que l’éditeur soit ouvert ou non.

Réduisez la fenêtre du Meter, du Tuner, d’Audio Recorder, du Looper, du Player, du Metronome ou de Music Remote, par exemple pour l’intégrer à une disposition de scène : elle garde les commandes dont vous jouez et laisse de côté des options à mesure qu’elle rétrécit. Agrandissez-la pour les retrouver.


Les fenêtres de Graphic EQ, Exciter, Gain, Volume, Compressor, Clipper, Pan, Stereo Utility, Widener, Delay, Headphone Crossfeed, Headphone Speaker Emulation, IR Loader, NAM Loader, Noise Gate, A/B Switch et des effets (BBD Modulation, Digital Delay, Drive, Envelope Filter, Phaser, Pitch, Reverb, Resonator, Saturation, Tape Echo et Tremolo) peuvent être redimensionnées, et leurs commandes grandissent ou rétrécissent en conséquence. Celles qui ont un footswitch, assez petites, n’affichent plus que le footswitch, par exemple pour l’activer depuis une disposition de scène. La barre de titre de la fenêtre indique le modèle, comme Rodent ; si les barres de titre des fenêtres verrouillées n’affichent rien (Nothing), le nom apparaît au-dessus du footswitch, ou des Live Controls ou Custom Controls. Compressor, Graphic EQ, NAM Loader, Noise Gate, Volume et les effets n’affichent d’abord que les commandes dont vous jouez, comme les boutons propres à une pédale. A/B Switch, Delay, Gain, Pan et Stereo Utility n’ont pas de footswitch et ne rétrécissent que tant que leurs commandes restent lisibles.

Le bouton vert de la barre de titre amène chacune de ces fenêtres à une taille qui montre toutes ses commandes, puis la ramène à la précédente.

Pour qu’une fenêtre montre toujours la même chose quelle que soit sa taille, faites un clic droit sur son fond ou son footswitch, ou utilisez Plug-in Window Shows dans le menu de son nœud, puis sélectionnez Live Controls (les commandes dont vous jouez et le footswitch), Custom Controls (celles de votre choix) ou Footswitch Only. Avec Native UI, son contenu dépend de nouveau de sa taille. Clipper, Exciter, Headphone Crossfeed, Headphone Speaker Emulation, IR Loader et Widener n’ont pas Live Controls. Le bouton vert montre toujours toutes les commandes, puis ramène la fenêtre à son état précédent. Le choix est enregistré avec la disposition des fenêtres. Dans une autre app, avec les effets de Curve comme plug-ins, il dure jusqu’à la fermeture de la fenêtre, et il n’y a pas de Custom Controls.

Custom Controls affiche jusqu’à huit commandes de votre choix, à côté du footswitch. Au départ, ce sont celles dont vous jouez. Cliquez sur le + qui les suit pour en choisir d’autres, ou faites un clic droit sur l’une d’elles pour la déplacer ou la retirer, comme pour les [autres plug-ins](editor.md). Une commande que le modèle actuel n’utilise pas est estompée et garde sa place. Celles d’IR Loader peuvent inclure Next IR et Previous IR, et celles de NAM Loader, Next Model et Previous Model.

La plupart des fenêtres d'effets sont disposées comme la façade d'un appareil : les réglages principaux sont sur un panneau, et les réglages plus fins, ainsi que les ajouts de Curve, en dessous. Une fenêtre dans le panneau montre ce que fait l'effet avec les réglages actuels, calculé par l'effet lui-même, et se redessine quand vous les changez ; elle ne bouge pas avec ce que vous jouez. BBD Modulation et Phaser montrent leur balayage ; Envelope Filter, comment son filtre suit deux notes pincées ; Compressor, les deux notes en entrée et en sortie ; Tremolo, son niveau au fil du temps ; Saturation et Drive, une sinusoïde en entrée et en sortie ; Tape Echo, sa bande et les têtes que choisit Mode ; Reverb et Digital Delay, ce qui suit une courte salve de bruit ; Exciter, un son à la fréquence de Tune et les harmoniques qu'il y ajoute ; Resonator, l'accord qu'il fait sonner dans un bruit rose ; Graphic EQ, sa réponse ; et Pitch, la hauteur qu'il produit par rapport à votre note, en demi-tons (pour Bend, pendant que la pédale va du talon à la pointe et revient, ou que Hold est appuyé puis relâché). Pour Noise Gate, la fenêtre est son indicateur en direct, et les affichages en direct, comme la vitesse actuelle de Tremolo, figurent aussi dans la fenêtre.

La plupart de ces fenêtres ont une barre en haut. Cliquez sur ? à son extrémité droite pour ouvrir la partie de ce guide consacrée au plug-in. Les effets qui ont des presets (BBD Modulation, Compressor, Digital Delay, Drive, Envelope Filter, Exciter, Graphic EQ, Noise Gate, Phaser, Pitch, Resonator, Reverb, Saturation, Tape Echo, Tremolo, Volume et Widener) y affichent aussi le nom du preset en cours. Cliquez sur le nom pour charger l’un des Factory Presets ou l’un de vos User Presets, ou cliquez sur ‹ ou › pour les parcourir. Un * après le nom signifie qu’un réglage a changé depuis le chargement du preset.

Dans le même menu, Save As... enregistre les réglages actuels comme un preset à vous, et Save, Rename... et Delete modifient celui qui est chargé. Vos presets sont rangés dans ~/Library/Audio/Presets/Curve, dans un dossier par effet ; Show User Presets in Finder l’ouvre. Charger un preset laisse Bypass tel quel, ainsi que les commandes dont vous jouez plutôt que vous ne les réglez, comme Freeze dans Reverb. Un preset Curve garde les réglages de chaque plug-in, avec le nom du preset dont ils viennent. Rendez la fenêtre assez petite et la barre disparaît.

## Trouver un plug-in

- [Outils et lecture](tools-and-playback.md) : Transport, Score Viewer, Music Remote, Audio Recorder, Looper, Player, Loop Player, Metronome
- [EQ et dynamique](eq-and-dynamics.md) : Parametric EQ, Graphic EQ, Exciter, Gain, Volume, Noise Gate, Compressor, Clipper, Meter
- [Amplis, casques et stéréo](amps-headphones-stereo.md) : IR Loader, NAM Loader, Headphone Crossfeed, Headphone Speaker Emulation, Pan, Stereo Utility, Widener, Mid/Side Encoder, Mid/Side Decoder, Delay, Invert Phase, A/B Switch
- [Accordage et Pitch](tuning-and-pitch.md) : Tuner, Pitch, Resonator
- [Drive et Saturation](drive-and-saturation.md) : Drive, Saturation
- [Modulation et filtres](modulation-and-filters.md) : BBD Modulation, Phaser, Tremolo, Envelope Filter
- [Delay et Reverb](delay-and-reverb.md) : Digital Delay, Tape Echo, Reverb

## Commandes assignables avec MIDI Learn

Consultez [Contrôle MIDI](midi-control.md) pour savoir ce que chaque plug-in expose.
