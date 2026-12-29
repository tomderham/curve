# Le panneau de la barre des menus

Cliquez sur l’icône de Curve dans la barre des menus pour ouvrir le panneau. C’est là que vous changez de preset, activez et désactivez des plug-ins et choisissez la sortie de Curve, sans ouvrir l’éditeur. Cliquez n’importe où en dehors du panneau, ou appuyez sur Échap, pour le fermer.

![Le panneau de la barre des menus, avec les presets, les presets de master, les plug-ins et la sortie](images/menu-bar-panel@2x.png)

Si vous préférez le menu simple que les versions précédentes de Curve ouvraient depuis l’icône, sélectionnez Settings > Preferences..., puis l’onglet Menu Bar, et activez Use legacy menu.

## En-tête

L’en-tête affiche l’interface de sortie et sa fréquence d’échantillonnage. Placez le pointeur dessus pour voir la taille de la mémoire tampon et la latence des plug-ins. Si Curve a libéré l’interface pendant que rien n’est lu, il indique Released while idle. Voir [AirPods et bascule automatique](audio-settings.md). Si quelque chose empêche Curve d’entendre son entrée ou le loopback, par exemple si macOS ne l’autorise pas à utiliser le micro, un avertissement sous l’en-tête l’indique, avec un bouton qui ouvre ce qui le corrige.

Cliquez sur l’engrenage pour ouvrir le menu Settings : Audio Settings..., Plug-in Manager, Preferences..., Restore Window Layout, Lock Plug-in Windows for This Preset, Curve Help, Curve Forum, About Curve et Quit Curve.

## Presets

Vos presets sont classés par ordre alphabétique, chaque groupe de [scènes](presets.md) étant réuni sur une même carte, repérée par sa couleur le long du bord. Le preset actuel est coché. Cliquez sur un preset pour y passer.

La touche affichée à côté de chaque preset le sélectionne tant que le panneau est ouvert. Cliquez avec le bouton droit sur un preset et sélectionnez Key pour lui attribuer sa propre touche. Voir [Changer de preset au clavier](keyboard-shortcuts.md).

Lorsque le preset actuel comporte des modifications non enregistrées, l’en-tête indique Presets • modified. Cliquez sur Save... pour l’enregistrer. Voir [Presets](presets.md).

## Master

Tant que le preset actuel comporte un nœud Master, une colonne Master à côté de vos presets liste vos presets de master. Le preset actuel est coché. Cliquez sur l’un d’eux pour y basculer le master. Un point orange à côté du titre signale que le preset de master a des modifications non enregistrées. Voir [Le master](master.md).

## Outils (Tools)

Désactivé par défaut. Activez-le dans l’onglet Menu Bar des Preferences. Si le preset contient des outils, comme Transport ou Score Viewer, un bouton apparaît pour chacun. Il est allumé tant que la fenêtre de l’outil est ouverte. Cliquez dessus pour ouvrir ou fermer la fenêtre. Pour en exclure un, cliquez avec le bouton droit sur sa puce dans l’éditeur et désactivez Show in Menu Bar Panel. Voir [Curve Plug-ins](curve-plugins.md).

## Plug-ins

Les plug-ins du preset actuel sont listés avec un interrupteur pour activer ou désactiver chacun d’eux, et un bouton pour ouvrir ou fermer sa fenêtre. Les plug-ins contournés et coupés sont estompés, et ceux qui sont coupés l’indiquent. Un plug-in Meter affiche son niveau. Cliquez sur la flèche à côté pour afficher ses mesures, telles que sa fenêtre les présente. Un Tuner affiche la note qu’il entend et un point indiquant son écart. Cliquez sur la flèche à côté pour une aiguille et les cordes, et utilisez son interrupteur pour couper la sortie pendant que vous accordez.

Tant que le preset a un nœud Master, les plug-ins du [master](master.md) peuvent aussi être listés, sous un titre Master après ceux du preset. Ils n’apparaissent que si vous le demandez : dans l’éditeur du master, cliquez avec le bouton droit sur le nœud d’un plug-in et choisissez Show in Menu Bar Panel. Bypass Effects ne les contourne pas.

Cliquez avec le bouton droit sur un plug-in pour plus d’options : ouvrir ou fermer sa fenêtre, Keep Window on Top (voir [Fenêtres de plug-ins](editor.md)), Bypass, Mute ou Hide from Menu Bar Panel. Pour afficher à nouveau un plug-in masqué, cliquez avec le bouton droit sur son nœud dans l’éditeur et sélectionnez Show in Menu Bar Panel.

Cliquez sur Bypass Effects pour contourner d’un coup tous les effets du preset, afin de comparer avec et sans eux. Les sources audio, comme les instruments, le Player et le Looper, continuent de fonctionner, de même que les Meters, les Tuners et Chords. Cliquez sur Turn Effects On pour les réactiver. Cela ne modifie pas le preset.

## Tempo

Désactivé par défaut. Activez-le dans l’onglet Menu Bar des Preferences. Il affiche le tempo du preset, que vous pouvez cliquer pour le saisir, la signature rythmique, Tap, et Play/Stop pour le transport. Voir [Tempo et transport](editor.md).

## Sortie (Output)

Ces commandes s’appliquent à tout ce que Curve lit, dans chaque preset :

- **Mono :** mixe chaque paire de sorties en mono.
- **Dim :** baisse la sortie de Curve de 20 dB.
- **Mute :** coupe la sortie de Curve.

Elles restent actives jusqu’à ce que vous les désactiviez, et la barre d’état de l’éditeur indique quand l’une d’elles est active. Vous pouvez aussi les associer à un contrôleur MIDI. Voir [Contrôle MIDI](midi-control.md).

Le curseur règle le volume propre de l’interface de sortie, comme le menu de volume de macOS. Si l’interface n’a pas de volume que macOS puisse régler, le curseur règle à la place le volume propre à Curve. Pour que les touches de volume de votre clavier règlent aussi le volume de Curve, activez-les sous Volume Keys, dans l’onglet Keyboard de Settings > Preferences.... Voir [Régler le volume de Curve avec les touches de volume](keyboard-shortcuts.md). S’il n’y a aucun volume à régler, il n’est pas affiché. L’indicateur à droite affiche le niveau de sortie de Curve.

## Pied du panneau

- **Show Editor :** ouvre l’éditeur. Lorsqu’il est ouvert, le bouton le masque, ou le place au premier plan s’il se trouve derrière d’autres fenêtres ou sur un autre Space.
- **Hide Plug-in Windows :** masque ensemble les fenêtres de plug-ins ouvertes du preset, et Show Plug-in Windows les fait réapparaître. Voir [Fenêtres des plug-ins](editor.md).

Quand Curve est dans le Dock, vous pouvez aussi y cliquer avec le bouton droit sur son icône pour retrouver ces deux commandes.

## Personnaliser le panneau

Sélectionnez Settings > Preferences..., puis l’onglet Menu Bar :

| Élément | Rôle | Par défaut |
|---|---|---|
| Use legacy menu | Un clic sur l’icône de la barre des menus ouvre le menu de Curve au lieu du panneau. | Désactivé |
| Menu Bar Panel Shows | Choisissez les sections à afficher : Tools, Plug-ins, commandes de sortie (Output controls), volume de sortie (Output volume), indicateur de niveau de sortie (Output level meter), et tempo et transport (Tempo and transport). | Toutes sauf Tools, et Tempo and transport |
| Panel Background | Frosted (same as macOS menus), Liquid Glass, qui suit le réglage Liquid Glass de Réglages Système > Apparence, ou Solid. | Frosted |
| Panel Appearance | Follow System, Light ou Dark. | Follow System |
