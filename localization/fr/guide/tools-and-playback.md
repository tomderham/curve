# Outils et lecture

Transport, Score Viewer et Music Remote sont des outils : ils n’ont pas d’audio, seulement une fenêtre. Dans l’éditeur, ils apparaissent comme des puces dans une bande en haut, plutôt que comme des nœuds à relier.

- Double-cliquez sur une puce, ou cliquez sur son bouton de fenêtre, pour ouvrir sa fenêtre. Cliquez à nouveau sur le bouton pour la fermer.
- Cliquez dessus avec le bouton droit pour obtenir les mêmes options que pour un nœud.
- Un preset en a au plus un de chaque. Si vous en choisissez un qu’il a déjà, coché dans le menu, sa fenêtre passe au premier plan.
- Le [panneau de la barre des menus](menu-bar-panel.md) peut avoir un bouton pour chacun, dans sa section Tools. Activez cela dans Preferences > Menu Bar.

## Transport

Le tempo du preset, sa signature rythmique, Tap et Play/Stop, ainsi que Mono, Dim, Mute, le volume et le niveau de sortie, dans une fenêtre à part. C’est la barre supérieure de l’éditeur et les sections Tempo et Output du [panneau de la barre des menus](menu-bar-panel.md), pour une disposition de scène où vous ne voulez pas garder l’éditeur ouvert. Il n’a pas d’audio. En haut figure le nom du preset chargé. À côté se trouvent les temps de la mesure, celui que vous entendez étant allumé pendant la lecture du transport, pour rester en rythme sans clic. Dans une fenêtre étroite, il place les commandes de sortie sur une deuxième rangée. Faites glisser un coin de la fenêtre pour tout agrandir ou réduire, ou un côté pour la rendre seulement plus large ou plus haute.

Le tempo et la signature rythmique sont ceux du preset, et les commandes de sortie sont celles de Curve : ils sont donc identiques où que vous les changiez. Sa fenêtre s’ouvre avec le preset et reste là où vous la placez, comme les fenêtres des autres plug-ins.

## Score Viewer

Affiche un PDF ou une image d’une partition, d’une grille d’accords ou de paroles. Il n’a pas d’audio. Cliquez sur Open..., ou faites glisser un fichier sur sa fenêtre. Les fichiers PDF, PNG, JPEG, TIFF, GIF et HEIC sont pris en charge.

Tournez les pages avec ses boutons, d’un balayage sur le trackpad ou, lorsque Curve est l’app active, avec les touches fléchées, Page Up et Page Down, ou la barre d’espace, ce qu’envoient la plupart des pédales tourne-pages Bluetooth. Vous pouvez aussi assigner Next Page et Previous Page à un contrôleur avec [MIDI Learn](midi-control.md). Cliquez sur Two Pages pour afficher deux pages côte à côte.

Le fichier et la page sont enregistrés avec le preset. Réglez-le sur Vary by Scene pour donner à chaque [scène](presets.md) sa propre page. Lorsque les fenêtres de plug-ins du preset sont [verrouillées](editor.md), il n’affiche que la partition. Open... s’ouvre sur votre dossier Documents, ou sur le dossier choisi dans l’onglet Files des Preferences.

## Music Remote

Pilote l’app Musique ou Spotify, pour jouer sur un morceau sans quitter Curve. Il n’a pas d’audio propre. Pour entendre l’app à travers vos plug-ins, utilisez le [loopback](loopback.md).

Sa fenêtre affiche ce qui est en cours de lecture, avec la pochette, et permet de lire et de mettre en pause, de passer au morceau suivant ou précédent, et de se déplacer dans le morceau.

Le curseur situé après les commandes règle le volume dans Musique ou Spotify, c’est-à-dire le volume propre à l’app, pas celui de votre Mac. Associez Volume à un potentiomètre ou à une pédale d’expression avec [MIDI Learn](midi-control.md) pour le modifier en jouant. Un changement fait dans l’app elle-même s’affiche la prochaine fois que Music Remote demande à l’app ce qu’elle lit, ce qui peut prendre jusqu’à 15 secondes. Une petite fenêtre omet le curseur quand il n’y a pas la place.

- **Musique :** recherchez dans votre bibliothèque dans l’onglet Library, ou lancez l’une de vos playlists. Search Apple Music ouvre la recherche dans l’app Musique, pour les morceaux qui ne sont pas dans votre bibliothèque.
- **Spotify :** Curve ne peut pas faire de recherche dans Spotify. Dans Spotify, sélectionnez Partager > Copier le lien sur un morceau, un album ou une playlist, puis collez le lien dans Music Remote et appuyez sur Retour.

Dans une fenêtre plus petite, la lecture en cours et les commandes partagent une rangée, la bibliothèque restant en dessous. Plus petite encore, jusqu’à environ 200 points de haut, les onglets et la recherche partagent une rangée, à côté d’une image plus petite, avec une courte liste de résultats. Une fenêtre large et basse, comme une bande en bas d’une disposition de scène, place plutôt la bibliothèque à côté de la lecture en cours. Seule une fenêtre très basse et étroite n’affiche que la lecture en cours.

La première fois, macOS demande si Curve peut contrôler Musique ou Spotify. Autorisez-le, sinon Music Remote ne peut pas fonctionner.

## Audio Recorder

Enregistre tout ce que vous y connectez. Multicanal. Cliquez sur le bouton d’enregistrement pour démarrer et arrêter. Pendant l’enregistrement, la fenêtre affiche la durée et une forme d’onde qui défile.

- **Name :** le nom des enregistrements. Avec un nom, comme Couplet, ils sont numérotés Couplet 1, Couplet 2, etc. Sans nom, ils s’appellent Curve Recording suivi de la date et de l’heure.
- **Format :** WAV 16-bit, WAV 24-bit, WAV 32-bit Float, FLAC 16-bit, FLAC 24-bit ou AIFF 24-bit. Le FLAC est sans perte et pèse environ la moitié d’un WAV. Les formats 16 et 24 bits reçoivent un dither : les sons les plus faibles se fondent dans un léger souffle régulier au lieu de devenir granuleux, et le silence reste parfaitement silencieux.
- **Normalize :** enregistre chaque prise avec sa crête la plus forte à −1 dBFS, en montant ou en baissant son niveau. Curve enregistre d’abord dans un fichier masqué, puis sauvegarde l’enregistrement au format choisi une fois arrêté, pendant que la fenêtre affiche Normalizing. Un enregistrement silencieux n’est pas monté. Si un enregistrement ne peut pas être normalisé, par exemple parce que le disque est plein, il est conservé tel qu’il a été enregistré, en fichier WAV 32-bit Float avec (not normalized) dans son nom, et la fenêtre affiche Not normalized. Il en va de même, à la prochaine ouverture, pour un enregistrement que Curve enregistrait ou normalisait quand il s’est fermé de façon inattendue.
- **Pre-roll :** Off, ou les 10, 30 ou 60 secondes qui précèdent Record. Curve garde alors en mémoire la dernière minute de ce qu’il entend : si vous jouez quelque chose qui vous plaît avant d’appuyer sur Record, l’enregistrement l’inclut quand même.
- **Start on sound, stop after :** enregistre tout seul, en démarrant quand le son commence, pré-roll compris, et en s’arrêtant après la durée de silence choisie, de 2 à 60 secondes.

Le dernier enregistrement est affiché en bas. Double-cliquez dessus pour l’ouvrir, faites-le glisser dans une autre app, ou cliquez dessus avec le bouton droit pour l’ouvrir, l’afficher dans le Finder, le renommer ou le placer dans la Corbeille. Cliquez sur Show in Finder pour le voir dans le dossier des enregistrements.

Les enregistrements sont enregistrés sur votre Bureau, ou dans le dossier choisi dans l’onglet Files des Preferences. Si un enregistrement ne peut pas être écrit, par exemple parce que le disque est plein, il s’arrête et indique Recording failed, avec la raison lorsque vous placez le pointeur dessus. Si un enregistrement ne peut pas démarrer, par exemple parce que son dossier a disparu, il l’indique, et Start on sound attend que vous le désactiviez puis le réactiviez.

## Player

Lit des fichiers audio depuis une playlist, comme des pistes d’accompagnement. Il n’a que des sorties, comme un instrument : connectez-le donc au nœud Audio Output avec le reste de votre audio. Stéréo, ou mono avec les deux côtés de la piste mixés.

- Cliquez sur Add..., ou faites glisser des fichiers sur sa fenêtre, pour ajouter des fichiers WAV, AIFF, FLAC, MP3, M4A, AAC, CAF ou Ogg. Faites glisser les pistes pour les réordonner.
- Utilisez les boutons lecture/pause, arrêt, précédent et suivant, et cliquez sur la forme d’onde pour vous déplacer dans la piste.
- Le menu au-dessus de la playlist définit ce qui se passe à la fin d’une piste : Stop at End, Play Next Track ou Repeat Track.

La playlist et la piste en cours sont enregistrées avec le preset. Réglez le Player sur Vary by Scene pour donner à chaque [scène](presets.md) les siennes. Add... ouvre votre dossier Musique, ou le dossier choisi dans l’onglet Files des Preferences.

## Metronome

Joue un clic sur chaque temps pendant la lecture du transport, au tempo du preset et dans sa signature rythmique, le premier temps de chaque mesure étant plus aigu. Comme le Player, il n’a que des sorties : connectez-le au nœud Audio Output pour l’entendre. Connectez-le seulement à certaines sorties, comme celles de vos retours intra-auriculaires ou de votre casque, pour garder le clic hors du mix principal.

Sa fenêtre affiche les temps de la mesure, celui en cours étant allumé, et comporte le [tempo et le transport](editor.md), pour le démarrer et l’arrêter depuis là.

- **Volume :** le volume du clic.
- **Clicks :** sur chaque temps pendant la lecture du transport (Continuous), ou seulement pendant la première mesure après le démarrage (Count-in (First Bar Only)). Après un décompte, la fenêtre indique Count-in complete.
- **Accent First Beat :** le premier temps de chaque mesure est plus aigu. Désactivé, tous les temps sonnent de la même façon.

Le transport démarre au début de la mesure 1 : le premier clic est donc le premier temps d’une mesure. Dans une petite fenêtre, le Metronome n’affiche que les temps et le transport. Les temps continuent de s’allumer en rythme lorsqu’il est coupé ou en bypass : vous pouvez donc couper le clic et continuer à les voir.
