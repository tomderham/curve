# L’éditeur

L’éditeur affiche votre preset sous forme de graphe de nœuds. L’audio circule des sorties de chaque nœud, en bas du nœud, vers les entrées du nœud suivant, en haut du nœud. Pour l’ouvrir, cliquez sur Show Editor dans le [panneau de la barre des menus](menu-bar-panel.md). Pour le fermer, cliquez sur son bouton de fermeture ou sur Hide Editor. L’audio continue de fonctionner dans les deux cas.

La barre d’état en bas de l’éditeur donne des conseils et décrit ce qui se trouve sous le pointeur. Pour un plug-in, elle indique aussi le fabricant et le format, par exemple AudioUnit ou VST3. À gauche, elle affiche l’interface de sortie, la fréquence d’échantillonnage, la taille de la mémoire tampon et la latence des plug-ins, et indique quand Mono, Dim, Mute ou Bypass Effects est actif, ou quand Curve a libéré l’interface pendant que rien n’est lu. Si quelque chose empêche Curve d’entendre ce qu’il devrait, elle l’indique à la place, en orange : par exemple, aucune interface audio, ou macOS n’autorise pas Curve à utiliser le micro ou à enregistrer l’audio du système. Cliquez dessus pour ouvrir ce qui le corrige : Audio Settings, ou la page de Réglages Système où autoriser Curve. Le nœud Audio Input ou Interface Loopback (In) concerné est entouré d’orange, et le survoler en indique la raison.

## Ajouter un nœud

Cliquez sur le + en haut à gauche de l’éditeur, ou cliquez avec le bouton droit sur l’arrière-plan de l’éditeur et sélectionnez Search Plug-ins..., pour chercher un plug-in par son nom. Tapez une partie de son nom, de son fabricant ou de son groupe, par exemple reverb ou Effects. Cliquez sur un plug-in dans la liste, ou appuyez sur Retour pour ajouter celui qui est sélectionné. Les flèches haut et bas parcourent la liste, et Échap la ferme. Depuis le +, le nœud est placé dans un espace libre du graphe ; depuis le menu contextuel, là où vous avez cliqué.

Cliquez avec le bouton droit sur l’arrière-plan de l’éditeur, puis choisissez parmi :

- **Audio I/O :** les nœuds d’entrée audio, de sortie audio et Interface Loopback (In).
- **MIDI I/O :** les nœuds d’entrée et de sortie MIDI.
- **Curve Plug-ins :** [les plug-ins intégrés de Curve](curve-plugins.md).
- **Vos plug-ins analysés :** listés sous ces menus, classés par fabricant.

Vous pouvez aussi faire glisser un fichier de plug-in, ou un [EQ et correction pour casque](eq-and-autoeq.md), sur la fenêtre de l’éditeur.

## Outils (Tools)

Les outils de Curve, Transport, Score Viewer et Music Remote, n’ont pas d’audio : ce ne sont donc pas des nœuds à connecter. Les outils du preset apparaissent sous forme de puces dans une bande sous la barre supérieure (Tools). Double-cliquez sur l’une d’elles, ou cliquez sur son bouton de fenêtre, pour ouvrir sa fenêtre, et cliquez de nouveau sur le bouton pour la fermer. Cliquez dessus avec le bouton droit pour afficher son menu. Voir [Curve Plug-ins](curve-plugins.md).

## Connecter des nœuds

Faites glisser une broche d’un nœud vers une broche d’un autre nœud. Les broches audio sont grises et les broches MIDI sont de couleur ambre. Vous pouvez créer la chaîne de votre choix.

Pour diviser un son, connectez une sortie à plusieurs entrées : chacune reçoit le même son. Pour mélanger des sons, connectez plusieurs sorties à la même entrée : ils s’additionnent. Le graphe aligne dans le temps les entrées d’un nœud, en retardant les chemins les plus en avance pour compenser la latence de chaque plug-in, si bien que des chemins parallèles restent en phase là où ils se rejoignent. Ce que vous jouez en direct, depuis Audio Input ou sur un instrument MIDI, n’attend pas la latence des autres sons, comme celle d’une piste d’accompagnement passant par Pitch, et n’est donc pas retardé par elle. Curve affiche alors deux latences de plug-ins : celle de votre son en direct, et la plus longue des autres sons. Survolez un plug-in pour voir la latence qu’il ajoute, et le retard du son jusqu’à ce point de sa chaîne (total). Survolez un Audio Output pour voir avec quel retard le son lui parvient. Les sons envoyés à des nœuds Audio Output distincts ne sont pas alignés entre eux. Pour qu’il attende, cliquez avec le bouton droit sur le plug-in qui a la latence et sélectionnez Delay Live Sound to Match. Pour régler un mélange avec un seul fader et une coupure, ou pour relier de nombreuses sources à de nombreuses destinations par un seul point, connectez-les toutes à un nœud [Gain](curve-plugins.md) et connectez sa sortie à la suite. À 0 dB, il laisse passer le mélange sans le modifier.

Si une seule broche d’une entrée stéréo est connectée, NAM Loader, IR Loader, Reverb, Digital Delay, Granular, Rotary, Resonator et Widener jouent ce son des deux côtés : une seule connexion suffit donc pour une guitare. Connectez aussi l’autre broche pour la stéréo. Les autres plug-ins ne le jouent que de son propre côté.

Les canaux consécutifs reliant les deux mêmes nœuds, comme une paire stéréo, sont représentés par une seule ligne plus épaisse qui se divise vers chaque broche. Les canaux restent séparés et rien n’est mixé. Faites glisser la ligne pour reconnecter un canal à la fois.

## Organiser les nœuds

Faites glisser un nœud pour le déplacer. Les nœuds s’alignent sur une grille, de sorte que les nœuds alignés ont des connexions droites. Maintenez la touche Option enfoncée pendant le déplacement pour placer un nœud librement. Si vous le déplacez à nouveau sans Option, il revient sur la grille.

Pour faire de la place dans une chaîne, par exemple pour un nouveau nœud, maintenez la touche Maj enfoncée pendant que vous faites glisser un nœud : les nœuds qu’il alimente se déplacent avec lui, et le reste de la chaîne garde son espacement. Quel que soit le sens de la chaîne, seuls les nœuds alimentés par leurs entrées principales suivent. Un nœud que la chaîne alimente par une entrée sidechain, et ce qui vient après lui, reste en place.

Pour organiser tout le graphe selon le flux du signal, cliquez avec le bouton droit sur l’arrière-plan et sélectionnez Tidy Up Layout. Si le graphe a besoin de plus de place, la fenêtre s’agrandit pour le contenir, jusqu’à la taille de votre écran. Undo Tidy Up restaure ensuite votre disposition et la taille de la fenêtre, jusqu’à ce que vous déplaciez de nouveau un nœud.

## Voir ce que prend chaque nœud

Cliquez avec le bouton droit sur l’arrière-plan et sélectionnez Show Processing Load. Chaque nœud indique alors la part du temps de mémoire tampon de l’interface audio que prend son traitement, sous forme de chiffre et de barre le long de son bord inférieur. Le vert indique moins d’un quart, l’orange moins de la moitié, et le rouge davantage. La barre d’état indique la charge du preset, la charge de sa plus longue chaîne, qui est le minimum que le preset peut prendre, et le nombre de cœurs qu’il utilise. Pendant que vous modifiez le master, elle indique celles du master. Sélectionnez de nouveau Show Processing Load pour masquer l’affichage.

Si le son craque avec un preset lourd, vous voyez ainsi quels plug-ins examiner. Avec Multi-Core Processing activé, les plug-ins de branches séparées se partagent le travail entre plusieurs cœurs : un preset peut donc prendre plus d’un cœur, tant qu’aucune chaîne à elle seule n’en prend plus d’un. Voir [Référence des réglages](settings.md).

Si des plug-ins provoquent plusieurs coupures du son en quelques secondes, la barre d’état indique celui qui prend le plus de temps. Pour Guitar Amp, Bass Amp, Drive et Saturation, vous pouvez y cliquer sur **Set Oversampling to Low**. Pour les autres, choisissez un tampon plus grand dans Audio Settings, ou mettez le plug-in en bypass.

## Contourner un nœud

Cliquez sur le bouton d’alimentation du nœud. Cliquez de nouveau pour le réactiver. Vous pouvez aussi cliquer avec le bouton droit sur le nœud et sélectionner Bypass.

Un nœud contourné laisse passer son entrée telle quelle, avec un fondu de 15 ms pour éviter les clics. Un plug-in qui a son propre contournement est contourné avec celui-ci. Si un tel plug-in reste actif lorsqu’il est contourné, cliquez avec le bouton droit sur son nœud et sélectionnez Use Curve's Bypass.

## Couper le son d’un nœud

Cliquez sur le nœud avec le bouton droit et sélectionnez Mute. Un nœud coupé ne laisse rien passer et n’est pas traité : il coupe le chemin sur lequel il se trouve, alors qu’un nœud contourné laisse passer son entrée telle quelle. Il est estompé, avec un contour en pointillés et des croix rouges sur ses sorties. Pour rétablir le son, cliquez sur son bouton d’alimentation ou sélectionnez de nouveau Mute. Dans les [scènes](presets.md), chaque scène a son propre état.

## Barre supérieure

En haut de l’éditeur se trouvent :

- **Le menu de Curve**, à gauche.
- **Le cadenas**, qui verrouille les fenêtres de plug-ins du preset. Voir Fenêtres des plug-ins, ci-dessous.
- **Le tempo et le transport**, ci-dessous.
- **Mono, Dim, Mute et le volume**, à droite, comme dans la section Output du panneau. Voir [Le panneau de la barre des menus](menu-bar-panel.md).

## Tempo et transport

Les commandes de tempo et de transport de la barre supérieure de l’éditeur règlent le tempo que suivent les plug-ins synchronisés, comme les delays, et démarrent et arrêtent le transport pour les plug-ins qui jouent avec l’hôte, comme les boîtes à rythmes.

- Pour régler le tempo, cliquez dessus et saisissez une valeur, ou cliquez sur Tap en rythme au moins deux fois.
- Pour régler la signature rythmique, cliquez dessus, à côté du tempo, et choisissez-en une, de 2/2 à 15/8. Elle est à 4/4 sauf si vous en choisissez une autre.
- Cliquez sur le bouton de lecture pour démarrer le transport au début de la mesure 1, et cliquez de nouveau pour l’arrêter.

Le tempo et la signature rythmique sont enregistrés avec le preset, et dans les [scènes](presets.md) chaque scène a les siens. Les plug-ins qui suivent les mesures de l’hôte utilisent la signature rythmique, et le Looper et le Metronome y comptent leurs temps. Le transport n’est pas enregistré et il est arrêté au démarrage de Curve.

## Ouvrir la fenêtre d’un plug-in

Double-cliquez sur le nœud, ou cliquez sur son bouton de fenêtre. Le bouton est bleu tant que la fenêtre est ouverte : cliquez de nouveau dessus pour fermer la fenêtre.

Les fenêtres qui s’ouvrent au chargement du preset, même lorsque l’éditeur est fermé, et leur emplacement, forment la disposition des fenêtres du preset. Voir Dispositions des fenêtres, plus bas.

## Fenêtres des plug-ins

Les fenêtres de plug-ins d’un preset passent ensemble au premier plan lorsqu’il est chargé ou change de scène.

- **Les masquer et les afficher ensemble :** cliquez sur Hide Plug-in Windows dans le [panneau de la barre des menus](menu-bar-panel.md), ou utilisez le Plug-in Windows Shortcut ([Raccourcis clavier](keyboard-shortcuts.md)) ou une [commande MIDI](midi-control.md).
- **Les ranger :** cliquez sur le bouton de disposition des fenêtres, à côté du cadenas dans la barre supérieure de l’éditeur, et sélectionnez Arrange Plug-in Windows pour les ranger en rangées sur leur écran.
- **Les aligner :** déposez une fenêtre à quelques points d’un alignement et elle s’aligne d’elle-même : bord à bord avec la fenêtre voisine, au-dessus ou en dessous, alignée sur ses bords, ou contre les bords de l’écran ou juste sous la barre des menus. Redimensionnez une fenêtre et les bords que vous avez fait glisser s’alignent de la même façon, si le plug-in accepte cette taille. Les fenêtres s’alignent avec leur barre de titre, que les fenêtres verrouillées gardent pour afficher leur nom, de sorte qu’une disposition reste la même une fois verrouillée. Si les barres de titre des fenêtres verrouillées sont réglées pour ne rien afficher (Nothing), les fenêtres s’alignent plutôt selon leur contenu, de sorte qu’une disposition est bord à bord une fois verrouillée, et vous pouvez glisser la barre de titre d’une fenêtre sous la fenêtre placée au-dessus.
- **En garder une au premier plan :** cliquez avec le bouton droit sur son nœud et sélectionnez Keep Plug-in Window on Top. Elle reste au-dessus des fenêtres des autres apps. Cela fait partie de la disposition des fenêtres.
- **En recadrer une :** pour n’afficher qu’une partie d’un plug-in, par exemple pour masquer son navigateur de presets sur scène, cliquez avec le bouton droit sur son nœud et sélectionnez Crop Plug-in Window. Faites glisser les bords de la fenêtre vers l’intérieur pour recadrer le plug-in, qui reste en place, ou vers l’extérieur pour en montrer davantage. Pendant le recadrage, l’éditeur a une bordure de couleur et le nœud est entouré, comme en MIDI Learn. Pour terminer, appuyez sur Échap dans l’éditeur ou sélectionnez Done Cropping Plug-in Window. Le plug-in lui-même ne change pas. Pour modifier le recadrage plus tard, sélectionnez Change Plug-in Window Crop. Pour l’annuler, sélectionnez Remove Plug-in Window Crop. Le recadrage fait partie de la disposition des fenêtres, comme l’emplacement de la fenêtre. Un plug-in redimensionnable le reste, avec la même partie recadrée. Les fenêtres verrouillées ne peuvent pas être recadrées : déverrouillez-les d’abord.
- **Ne montrer que les commandes que vous choisissez :** les fenêtres de certains plug-ins, comme les simulateurs d’amplis, sont trop grandes pour jouer en live à côté d’autres. Cliquez avec le bouton droit sur le nœud et sélectionnez Plug-in Window Shows, puis Custom Controls. La fenêtre ne montre alors que quelques commandes, sous forme de potentiomètres, d’interrupteurs et de listes propres à Curve, à côté d’un footswitch qui met le plug-in en bypass.
  - **Choisir les commandes :** Curve en choisit quelques-unes pour commencer, comme les niveaux, les réglages de tonalité ou les macros d’un instrument. Pour les changer, cliquez sur le + après les commandes, ou cliquez avec le bouton droit sur la fenêtre et sélectionnez Choose Controls..., puis cochez-en jusqu’à huit. Vous pouvez chercher dans la liste par nom.
  - **Les réordonner ou les renommer :** cliquez avec le bouton droit sur une commande et sélectionnez Move Left ou Move Right. Pour l’afficher sous un autre nom, saisissez-le dans la colonne Name Shown de la liste ; laissez-la vide pour garder le nom de la commande.
  - **Parcourir les presets :** les commandes d’un plug-in pour le preset suivant et le précédent, s’il en a, s’affichent sous forme de boutons. S’il a des programmes, comme les sons d’un instrument, un sélecteur de programme peut les montrer. Il s’affiche par défaut pour les instruments et pour les plug-ins dont les programmes ont leurs propres noms. Pour l’afficher ou le masquer, cochez Program selector dans la liste des commandes, ou sélectionnez Show Program Selector dans le menu contextuel de la fenêtre.
  - **Utiliser un contrôleur MIDI :** activez [MIDI Learn](midi-control.md), bougez un potentiomètre dans la fenêtre, puis bougez la commande de votre contrôleur. Le footswitch choisit le bypass du nœud.
  - **Voir la fenêtre d’origine du plug-in :** cliquez sur le bouton vert de la barre de titre de la fenêtre, ou sélectionnez Show Native UI dans son menu contextuel. Cliquez de nouveau sur le bouton vert pour revenir au graphique. Pour revenir définitivement à la fenêtre d’origine du plug-in, sélectionnez Native UI sous Plug-in Window Shows.
  - Les commandes que vous choisissez font partie de la disposition des fenêtres, et la fenêtre s’ouvre toujours avec elles. Une fenêtre qui montre Custom Controls ne peut pas être recadrée.
- **Les verrouiller :** cliquez sur le cadenas dans la barre supérieure de l’éditeur, ou sélectionnez Lock Plug-in Windows for This Preset dans le menu en forme d’engrenage du panneau. Les fenêtres verrouillées ne peuvent pas être déplacées ni redimensionnées par leurs bords, même si un plug-in peut toujours se redimensionner lui-même, et leurs barres de titre n’affichent que le nom de chaque fenêtre, sans les boutons. C’est le nom du nœud, si vous l’avez renommé, sinon celui du plug-in, ou pour les effets de Curve, le modèle, comme Rodent ou Optical Filter. Réglez les barres de titre sur Nothing et seuls les plug-ins sont visibles. Le verrouillage est enregistré avec le preset, et dans les [scènes](presets.md) chaque scène a le sien. Cliquez de nouveau sur le cadenas pour les déverrouiller. Les fenêtres que vous avez déplacées vers un autre Space y restent lorsque vous les verrouillez, et leur arrière-plan apparaît lorsque vous allez sur ce Space. Si les fenêtres diffèrent de la disposition du preset lorsque vous les verrouillez, Curve vous propose d’enregistrer la disposition. Save Layout Only enregistre les fenêtres et le verrouillage, et aucune de vos autres modifications. Si vous choisissez Don't Save, Curve ne vous le redemande pas avant le prochain chargement du preset.
- **En ajouter une pendant qu’elles sont verrouillées :** la fenêtre d’un plug-in que vous venez d’ajouter, ou que vous n’avez jamais ouvert, s’ouvre déverrouillée : vous pouvez la déplacer, la redimensionner ou la rogner pendant que les autres restent verrouillées. Le cadenas porte un point jusqu’à ce que vous cliquiez dessus pour verrouiller aussi la nouvelle fenêtre, là où elle se trouve. Dans le menu en forme d’engrenage du panneau, sélectionnez Lock New Plug-in Windows Too. Si vous remplacez un plug-in, la fenêtre du nouveau est verrouillée là où était celle de l’ancien.

Dans l’onglet General des Preferences, vous pouvez choisir ce qu’affichent les barres de titre des fenêtres verrouillées, si elles affichent derrière elles un arrière-plan qui couvre le bureau, et si les fenêtres de plug-ins apparaissent sur tous les Spaces. Voir [Référence des réglages](settings.md).

## Dispositions des fenêtres

La disposition des fenêtres d’un preset indique quelles fenêtres de plug-ins s’ouvrent à son chargement et, pour chacune, son emplacement, sa taille et son écran, si elle reste au premier plan, son recadrage et ce qu’elle montre. Dans les [scènes](presets.md), chaque scène a son propre état.

Ouvrir, fermer, déplacer ou recadrer des fenêtres ne modifie pas le preset. Pour garder les fenêtres telles qu’elles sont :

- **Enregistrer seulement la disposition :** cliquez sur le bouton de disposition des fenêtres, à côté du cadenas dans la barre supérieure de l’éditeur, et sélectionnez Save Window Layout to, suivi du nom du preset. Cela enregistre les fenêtres directement dans le preset, et rien d’autre : les autres modifications restent non enregistrées. Un preset que vous n’avez pas encore enregistré n’a pas de disposition : enregistrez-le d’abord. Curve vous demande d’abord de confirmer.
- **L’enregistrer avec le preset :** la fenêtre Save Preset a une option Save window layout. Elle est activée lorsque vous enregistrez un nouveau preset ou une nouvelle scène, ou sous un autre nom, et désactivée lorsque vous enregistrez par-dessus le preset actuel, qui garde alors sa disposition. Avec ⌘S, Curve vous demande s’il faut aussi enregistrer la disposition si les fenêtres en diffèrent.

Tant que les fenêtres diffèrent de la disposition du preset, le bouton de disposition des fenêtres affiche un point bleu.

Pour remettre les fenêtres comme le prévoit la disposition, sélectionnez Restore Window Layout dans le bouton de disposition des fenêtres, le menu de Curve ou le menu de l’engrenage du panneau de la barre des menus, ou utilisez le Window Layout Shortcut ([Raccourcis clavier](keyboard-shortcuts.md)) ou une [commande MIDI](midi-control.md). Cela ouvre les fenêtres de la disposition, les remet en place et ferme les autres. Rien d’autre ne change, pas même les modifications non enregistrées.

Charger un preset ferme les fenêtres du preset précédent et ouvre sa disposition. Changer de scène déplace les fenêtres là où la nouvelle scène les place.

Les presets enregistrés avec des versions précédentes de Curve ouvrent les mêmes fenêtres qu’avant : celles qui étaient réglées pour s’ouvrir avec le preset.

## Menu du nœud

Cliquez avec le bouton droit sur un nœud pour accéder aux options suivantes :

| Élément | Fonction |
|---|---|
| Bypass | Active ou désactive le contournement. Absent pour les nœuds d’E/S et les indicateurs de niveau. |
| Mute | Coupe ou rétablit le son du nœud. Un nœud coupé ne laisse rien passer. Voir ci-dessus. Pour un nœud qui ne transmet rien, comme un Meter, l’élément s’appelle Turn Off. |
| Replace With | Met un autre plug-in à la place du nœud, en gardant ses connexions. Non affiché pour les nœuds d’entrée, de sortie et master, ni pour les outils. |
| Send to Master Instead, Send to Audio Output Instead | Affiché sur les nœuds Audio Output et Master d’un preset. Met l’autre à la place du nœud, avec ses connexions. Voir [Le master](master.md). |
| Delete This Node | Supprime le nœud. |
| Disconnect All Pins | Supprime toutes les connexions du nœud. |
| Rename This Node | Modifie le nom affiché sur le nœud. |
| Clear MIDI Mappings | Supprime les assignations MIDI du nœud. Affiché uniquement s’il en a. |
| Vary by Scene | Donne à chaque [scène](presets.md) ses propres réglages pour le nœud. |
| Keep Plug-in Window on Top | Garde la fenêtre du plug-in au-dessus des fenêtres des autres apps. Fait partie de la disposition des fenêtres. |
| Crop Plug-in Window | N’affiche qu’une partie de la fenêtre du plug-in. Faites glisser ses bords vers l’intérieur, puis sélectionnez Done Cropping Plug-in Window. Une fois la fenêtre recadrée, l’élément devient Change Plug-in Window Crop. Voir ci-dessus. |
| Remove Plug-in Window Crop | Supprime le recadrage. Affiché uniquement si la fenêtre est recadrée. |
| Plug-in Window Shows | Définit ce que montre la fenêtre du plug-in. Pour les plug-ins propres à Curve qui ont un footswitch : Native UI, Live Controls, Custom Controls (celles de votre choix) ou Footswitch Only ; voir [Les plug-ins de Curve](curve-plugins.md). Pour les autres plug-ins : Native UI, la fenêtre propre du plug-in, ou Custom Controls, seulement les commandes jouées en direct, avec un footswitch ; voir ci-dessus. Pour le Parametric EQ, EQ Graph remplace Custom Controls ; voir [EQ et correction pour casque](eq-and-autoeq.md). |
| Show in Menu Bar Panel | Liste le plug-in dans le [panneau de la barre des menus](menu-bar-panel.md). Activé par défaut, désactivé pour les plug-ins du master. |
| Import EQ from AutoEQ... | Affiché sur les nœuds Parametric EQ. Voir [EQ et correction pour casque](eq-and-autoeq.md). |
| Import EQ from file... | Affiché sur les nœuds Parametric EQ. Voir [EQ et correction pour casque](eq-and-autoeq.md). |
| Configure Audio I/O | Modifie les dispositions de canaux d’un plug-in, et désactive ou masque ses broches. Voir ci-dessous. |
| Exclude from Multi-Core Processing | Affiché pour les plug-ins. Tient le plug-in à l’écart des autres cœurs qu’utilise Multi-Core Processing, pour un plug-in qui craque ou plante seulement quand ce réglage est activé. S’applique à toutes les instances du plug-in et n’accélère rien. Voir [Référence des réglages](settings.md). |
| Use Curve's Bypass | Affiché pour les plug-ins qui ont leur propre contournement, utilisé par le bouton de contournement. Certains plug-ins n’appliquent pas le leur : activez cette option, et Curve contourne lui-même le plug-in en laissant passer son entrée telle quelle. Tant que Curve le contourne, un plug-in ayant de la latence ne retarde pas le son, et les autres chemins ne l’attendent pas : leur calage se décale donc quand vous le basculez. Activez aussi cette option si le son d’un plug-in contourné n’est plus en retard mais que Curve compte encore sa latence. |
| Delay Live Sound to Match | Affiché pour les plug-ins ayant de la latence par lesquels ce que vous jouez en direct ne passe pas. Retarde votre son en direct pour l’aligner sur celui de ce plug-in là où les deux se rejoignent. Désactivé par défaut. |
| Apps Excluded from Loopback... | Affiché sur les nœuds Interface Loopback (In). Choisit des apps dont le son va directement à l’interface de sortie. Voir [Loopback et audio du système](loopback.md). |
| Audio Settings... | Affiché sur les nœuds d’entrée et de sortie audio. Ouvre Audio Settings. |
| Save Plug-in State | Enregistre les réglages du plug-in dans un fichier. |
| Load Plug-in State | Charge les réglages du plug-in depuis un fichier. |

## Configurer les entrées et sorties d’un plug-in

Cliquez avec le bouton droit sur le nœud d’un plug-in et sélectionnez Configure Audio I/O. Les broches d’un plug-in sont regroupées en bus, comme une entrée stéréo principale et une entrée sidechain. Sélectionnez un bus par son numéro, puis utilisez :

- **Channel Layout :** définit le nombre de canaux du bus. Les dispositions de plus de deux canaux sont regroupées par nombre de canaux. Un plug-in surround ou ambisonique peut traiter différemment deux dispositions ayant le même nombre de canaux : choisissez celle qui correspond à votre audio.
- **Enabled :** désactive le bus, ce qui retire ses broches. L’option est grisée si le plug-in ne peut pas fonctionner sans ce bus.
- **Shown :** masque les broches du bus dans le graphe, mais le bus continue de fonctionner. Servez-vous-en pour ranger un bus que vous n’utilisez pas et qui ne peut pas être désactivé. Masquer un bus supprime ses connexions, et une entrée masquée reçoit du silence. Shown est grisé tant que le bus est désactivé.

Un plug-in à plusieurs sorties, comme un instrument multisortie, démarre avec seulement sa sortie principale activée, comme dans la plupart des DAW. Activez les autres ici. Si un plug-in ne peut pas les désactiver, elles sont masquées. Toutes les entrées, comme un sidechain, démarrent activées.

Si le plug-in a une broche MIDI, MIDI Port a son propre réglage Shown. Un côté qui n’a que du MIDI, comme l’entrée d’un instrument, n’a que ce réglage.

Changer une disposition, ou activer ou désactiver un bus, déconnecte toutes les broches du nœud. Les réglages sont enregistrés avec le preset. Quand vous pointez un nœud dont des broches sont masquées, la barre d’état l’indique.
