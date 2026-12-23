# Outils et lecture

## Outils (Tools)

Les outils n’ont pas d’audio, seulement une fenêtre : Transport, Score Viewer et Music Remote. Ils apparaissent en premier sous Curve Plug-ins, et dans l’éditeur ils s’affichent sous forme de puces dans une bande en haut, en dehors du flux du signal, plutôt que comme des nœuds à connecter. Double-cliquez sur une puce, ou cliquez sur son bouton de fenêtre, pour ouvrir sa fenêtre, et cliquez de nouveau sur le bouton pour la fermer. Cliquez dessus avec le bouton droit pour obtenir les mêmes options que pour un nœud. Un preset a au plus un exemplaire de chacun : en choisir un qu’il a déjà, coché dans le menu, place sa fenêtre au premier plan. Le [panneau de la barre des menus](menu-bar-panel.md) peut afficher un bouton pour chacun, dans sa section Tools, désactivée tant que vous ne l’activez pas dans Preferences > Menu Bar.

### Transport

Le tempo du preset, sa signature rythmique, Tap et Play/Stop, ainsi que Mono, Dim, Mute, le volume et le niveau de sortie, dans une fenêtre à part. C’est la barre supérieure de l’éditeur et les sections Tempo et Output du [panneau de la barre des menus](menu-bar-panel.md), pour une disposition de scène où vous ne voulez pas garder l’éditeur ouvert. Il n’a pas d’audio. En haut figure le nom du preset chargé. Dans une fenêtre étroite, il place les commandes de sortie sur une deuxième rangée. Ses commandes suivent la taille de la fenêtre, qui garde leurs proportions quand vous l’agrandissez.

Le tempo et la signature rythmique sont ceux du preset, et les commandes de sortie sont celles de Curve : ils sont donc identiques où que vous les changiez. Sa fenêtre s’ouvre avec le preset et reste là où vous la placez, comme les fenêtres des autres plug-ins.

### Score Viewer

Affiche un PDF ou une image d’une partition, d’une grille d’accords ou de paroles. Il n’a pas d’audio. Cliquez sur Open..., ou faites glisser un fichier sur sa fenêtre. Les fichiers PDF, PNG, JPEG, TIFF, GIF et HEIC sont pris en charge.

Tournez les pages avec ses boutons, d’un balayage sur le trackpad ou, lorsque Curve est l’app active, avec les touches fléchées, Page Up et Page Down, ou la barre d’espace, ce qu’envoient la plupart des pédales tourne-pages Bluetooth. Vous pouvez aussi assigner Next Page et Previous Page à un contrôleur avec [MIDI Learn](midi-control.md). Cliquez sur Two Pages pour afficher deux pages côte à côte.

Le fichier et la page sont enregistrés avec le preset. Réglez-le sur Vary by Scene pour donner à chaque [scène](presets.md) sa propre page. Lorsque les fenêtres de plug-ins du preset sont [verrouillées](editor.md), il n’affiche que la partition. Open... s’ouvre sur votre dossier Documents, ou sur le dossier choisi dans l’onglet Files des Preferences.

### Music Remote

Pilote l’app Musique ou Spotify, pour jouer sur un morceau sans quitter Curve. Il n’a pas d’audio propre. Pour entendre l’app à travers vos plug-ins, utilisez le [loopback](loopback.md).

Sa fenêtre affiche ce qui est en cours de lecture, avec la pochette, et permet de lire et de mettre en pause, de passer au morceau suivant ou précédent, et de se déplacer dans le morceau.

Le curseur situé après les commandes règle le volume dans Musique ou Spotify, c’est-à-dire le volume propre à l’app, pas celui de votre Mac. Associez Volume à un potentiomètre ou à une pédale d’expression avec [MIDI Learn](midi-control.md) pour le modifier en jouant. Un changement fait dans l’app elle-même s’affiche la prochaine fois que Music Remote demande à l’app ce qu’elle lit, ce qui peut prendre jusqu’à 15 secondes. Une petite fenêtre omet le curseur quand il n’y a pas la place.

- **Musique :** recherchez dans votre bibliothèque dans l’onglet Library, ou lancez l’une de vos playlists. Search Apple Music ouvre la recherche dans l’app Musique, pour les morceaux qui ne sont pas dans votre bibliothèque.
- **Spotify :** Curve ne peut pas faire de recherche dans Spotify. Dans Spotify, sélectionnez Partager > Copier le lien sur un morceau, un album ou une playlist, puis collez le lien dans Music Remote et appuyez sur Retour.

Dans une fenêtre plus petite, la lecture en cours et les commandes partagent une rangée, la bibliothèque restant en dessous. Plus petite encore, jusqu’à environ 200 points de haut, les onglets et la recherche partagent une rangée, à côté d’une image plus petite, avec une courte liste de résultats. Une fenêtre large et basse, comme une bande en bas d’une disposition de scène, place plutôt la bibliothèque à côté de la lecture en cours. Seule une fenêtre très basse et étroite n’affiche que la lecture en cours.

La première fois, macOS demande si Curve peut contrôler Musique ou Spotify. Autorisez-le, sinon Music Remote ne peut pas fonctionner.

## Enregistrement et lecture (Record and Play)

### Audio Recorder

Enregistre tout ce que vous y connectez. Multicanal. Cliquez sur le bouton d’enregistrement pour démarrer et arrêter. Pendant l’enregistrement, la fenêtre affiche la durée et une forme d’onde qui défile.

- **Name :** le nom des enregistrements. Avec un nom, comme Couplet, ils sont numérotés Couplet 1, Couplet 2, etc. Sans nom, ils s’appellent Curve Recording suivi de la date et de l’heure.
- **Format :** WAV 16-bit, WAV 24-bit, WAV 32-bit Float, FLAC 16-bit, FLAC 24-bit ou AIFF 24-bit. Le FLAC est sans perte et pèse environ la moitié d’un WAV. Les formats 16 et 24 bits reçoivent un dither : les sons les plus faibles se fondent dans un léger souffle régulier au lieu de devenir granuleux, et le silence reste parfaitement silencieux.
- **Normalize :** enregistre chaque prise avec sa crête la plus forte à −1 dBFS, en montant ou en baissant son niveau. Curve enregistre d’abord dans un fichier masqué, puis sauvegarde l’enregistrement au format choisi une fois arrêté, pendant que la fenêtre affiche Normalizing. Un enregistrement silencieux n’est pas monté. Si un enregistrement ne peut pas être normalisé, par exemple parce que le disque est plein, il est conservé tel qu’il a été enregistré, en fichier WAV 32-bit Float avec (not normalized) dans son nom, et la fenêtre affiche Not normalized. Il en va de même, à la prochaine ouverture, pour un enregistrement que Curve enregistrait ou normalisait quand il s’est fermé de façon inattendue.
- **Pre-roll :** Off, ou les 10, 30 ou 60 secondes qui précèdent Record. Curve garde alors en mémoire la dernière minute de ce qu’il entend : si vous jouez quelque chose qui vous plaît avant d’appuyer sur Record, l’enregistrement l’inclut quand même.
- **Start on sound, stop after :** enregistre tout seul, en démarrant quand le son commence, pré-roll compris, et en s’arrêtant après la durée de silence choisie, de 2 à 60 secondes.

Le dernier enregistrement est affiché en bas. Double-cliquez dessus pour l’ouvrir, faites-le glisser dans une autre app, ou cliquez dessus avec le bouton droit pour l’ouvrir, l’afficher dans le Finder, le renommer ou le placer dans la Corbeille. Cliquez sur Show in Finder pour le voir dans le dossier des enregistrements.

Les enregistrements sont enregistrés sur votre Bureau, ou dans le dossier choisi dans l’onglet Files des Preferences. Si un enregistrement ne peut pas être écrit, par exemple parce que le disque est plein, il s’arrête et indique Recording failed, avec la raison lorsque vous placez le pointeur dessus. Si un enregistrement ne peut pas démarrer, par exemple parce que son dossier a disparu, il l’indique, et Start on sound attend que vous le désactiviez puis le réactiviez.

### Looper

Met en boucle ce qui arrive en entrée, comme une pédale de looper. Stéréo. Assignez ses footswitchs à de vrais footswitchs avec [MIDI Learn](midi-control.md) pour en jouer sans les mains.

Sa fenêtre est disposée comme une pédale : un écran qui montre ce que fait le Looper et la boucle, avec l’endroit où elle est lue ; des potentiomètres ; et une rangée de footswitchs, qui agissent dès que vous appuyez, et non quand vous relâchez.

- **Le footswitch principal** enregistre, ferme la boucle et la lit, superpose une nouvelle couche, puis relit la boucle, tour à tour. Son nom indique ce qu’il fera ensuite, et son voyant montre ce que fait la boucle : rouge pendant l’enregistrement, jaune pendant la superposition, vert pendant la lecture, clignotant pendant qu’il attend d’enregistrer.
- Pendant l’enregistrement ou une superposition, l’écran affiche REC. Pendant une superposition, il ombre aussi la partie de la boucle déjà enregistrée par-dessus.
- **Play Once** lit la boucle une fois depuis le début, puis s’arrête. Appuyez de nouveau pendant la lecture pour la reprendre au début, pour des effets de bégaiement et des phrases répétées. Pendant l’enregistrement, il ferme la boucle et la lit une fois. Une superposition pendant la lecture remet la boucle en boucle.
- **Stop** arrête la boucle. Pendant l’enregistrement, il ferme la boucle et la lit, comme le footswitch principal. Assigné à un contrôleur, il relance aussi une boucle arrêtée.
- **Undo** retire la dernière superposition de la boucle, et **Redo** la rétablit. L’écran indique ce qui a été fait, car la boucle peut sembler identique.
- **Clear** efface la boucle.
- **On** allume et éteint le Looper, comme le bypass de Curve. En bypass, il termine une prise ou une superposition en cours, arrête la boucle en la gardant, et laisse passer ce qui arrive. Ses autres footswitchs restent sans effet jusqu’à ce qu’il soit rallumé.
- **Loop Volume :** le volume de lecture de la boucle.
- **Older Layers :** la part de ce qui existe déjà que garde chaque superposition, à partir de 100 %. Des valeurs plus basses laissent les couches anciennes s’estomper.
- **Reverse** et **Half Speed :** lisent la boucle à l’envers, ou à mi-vitesse, une octave plus bas. Avec Half Speed activé pendant l’enregistrement de la première boucle, il enregistre à demi-vitesse : la boucle peut être deux fois plus longue, sonne comme vous l’avez jouée, et Half Speed désactivé la lit deux fois plus vite, une octave plus haut. Comme une bande ralentie, et comme sur les pédales de looper, Half Speed ne conserve pas la hauteur.

Sous le panneau :

- **Start :** si le premier enregistrement démarre tout de suite (Immediately), après un décompte d’une mesure au tempo et à la signature rythmique du preset (After a 1-Bar Count-in), ou quand le son arrive (When Sound Starts).
- **Sync to Tempo :** arrondit la première boucle à un nombre entier de mesures au [tempo et à la signature rythmique](editor.md) du preset.
- **Fade Out on Stop :** Stop fait disparaître la boucle en fondu sur 3 secondes. Appuyez de nouveau sur Stop pour l’arrêter tout de suite.
- **Save as File... :** enregistre la boucle dans un fichier WAV 24 bits. Les boucles ne sont pas enregistrées avec les presets.
- **Load File... :** charge un fichier audio, par exemple une boucle enregistrée, comme boucle, à la place de celle qui s’y trouve. Vous pouvez aussi déposer le fichier sur la fenêtre. S’il y a déjà une boucle, il demande d’abord confirmation. La boucle chargée est arrêtée, prête à être lue. D’un fichier plus long, seules les 60 premières secondes sont chargées.

Dans une fenêtre plus petite, le Looper garde l’écran et les footswitchs, puis les potentiomètres, et laisse de côté ce qui se trouve sous le panneau.

Une boucle peut durer jusqu’à 60 secondes, ou 120 secondes enregistrée à demi-vitesse.

### Player

Lit des fichiers audio depuis une playlist, comme des pistes d’accompagnement. Il n’a que des sorties, comme un instrument : connectez-le donc au nœud Audio Output avec le reste de votre audio. Stéréo, ou mono avec les deux côtés de la piste mixés.

- Cliquez sur Add..., ou faites glisser des fichiers sur sa fenêtre, pour ajouter des fichiers WAV, AIFF, FLAC, MP3, M4A, AAC, CAF ou Ogg. Faites glisser les pistes pour les réordonner.
- Utilisez les boutons lecture/pause, arrêt, précédent et suivant, et cliquez sur la forme d’onde pour vous déplacer dans la piste.
- Le menu au-dessus de la playlist définit ce qui se passe à la fin d’une piste : Stop at End, Play Next Track ou Repeat Track.

La playlist et la piste en cours sont enregistrées avec le preset. Réglez le Player sur Vary by Scene pour donner à chaque [scène](presets.md) les siennes. Add... ouvre votre dossier Musique, ou le dossier choisi dans l’onglet Files des Preferences.

### Loop Player

Joue des boucles depuis vos propres dossiers, comme des boucles de batterie et des riffs, calées sur le [tempo et le transport](editor.md) du preset. Il change le tempo d’une boucle sans changer sa hauteur : les boucles de batterie sont découpées en tranches et les boucles mélodiques étirées. Comme le Player, il n’a que des sorties : connectez-le donc au nœud Audio Output avec le reste de votre audio. Stéréo.

Pour ajouter des boucles, cliquez sur **Folders**, puis sur **Add Folder...**. Il trouve les fichiers WAV et AIFF du dossier et de ses sous-dossiers, et ne les modifie jamais. **Rescan All** recherche les fichiers nouveaux, modifiés ou supprimés.

Le tempo, la tonalité et le type d’une boucle proviennent des noms de son fichier et de ses dossiers, puis des informations enregistrées dans le fichier. Ce qui manque encore est déduit du son. Deux options de **Folders** ajoutent d’autres sources :

- **Use Logic Pro's loop analysis where it has one :** reprend les tempos, les tonalités et les étiquettes de Logic Pro, pour les dossiers qui sont aussi dans sa bibliothèque de boucles. Curve ne fait que les lire.
- **Use the system's music analysis for tempos and keys names don't give :** vérifie les tempos et les tonalités déduits du son. C’est plus lent, et cela nécessite macOS 27 ou une version ultérieure.

Pour choisir et jouer des boucles :

- Cherchez par nom, ou utilisez les boutons et les menus pour n’afficher qu’un type, un tempo, une tonalité ou un pack (un dossier dans celui que vous avez ajouté). Cliquez sur le titre d’une colonne pour trier selon elle. **Loops** laisse de côté les fichiers que Curve ne peut pas identifier comme des boucles, sauf si leurs noms ou les fichiers eux-mêmes indiquent un tempo ; **One-shots** n’affiche que ceux-ci, et **Loops and one-shots** affiche les deux.
- La deuxième rangée de boutons n’affiche qu’un genre, tiré des noms du pack et des dossiers de la boucle. **No Genre** affiche les boucles dont les noms n’en indiquent aucun. Pour attribuer un genre à tout un pack, faites un clic droit sur une de ses boucles. **New Genre...**, dans le même menu, en ajoute un à vous, que vous pouvez renommer ou supprimer d’un clic droit dans la rangée. Dans une fenêtre étroite, balayez l’une ou l’autre rangée sur le côté pour voir la suite.
- Cliquez sur l’étoile à côté d’une boucle pour l’ajouter à vos favoris. **★ Favorites** n’affiche que ceux-ci.
- Cliquez sur une boucle pour la jouer. Les flèches haut et bas choisissent ensuite celles du dessus et du dessous, et les jouent si une boucle est en cours. Le bouton rond **Play**, ou la barre d’espace, joue la boucle affichée à côté ou la met en pause, puis la reprend au même endroit. Si le transport est en lecture, la boucle reprend en mesure avec lui. Le bouton carré arrête la boucle et revient à son début.
- Transport arrêté, une boucle démarre aussitôt, au tempo du preset. Quand le transport démarre, la boucle repart de la mesure 1, et quand il s’arrête, la boucle s’arrête aussi.
- **Launch** définit quand démarre la boucle suivante : à la mesure suivante (Bar), au temps suivant (Beat) ou aussitôt (Immediately).
- **Slots** affiche huit emplacements où garder des boucles prêtes. Cliquez sur un emplacement vide pour y garder la boucle choisie, avec la hauteur, la vitesse et la partie que vous avez réglées, ou faites-en glisser une depuis la liste. Cliquez sur un emplacement rempli pour le jouer ou l’arrêter. Chaque emplacement a son propre volume et ses propres réglages. Faites un clic droit sur un emplacement pour ouvrir son menu. Les flèches à côté des emplacements jouent le précédent ou le suivant. Pour jouer les emplacements depuis des pads ou des footswitches MIDI, cliquez sur chacun pendant [MIDI Learn](midi-control.md). **Empty** vide tous les emplacements.

Les commandes du haut agissent sur la boucle qui y est affichée : celle en cours, ou la dernière que vous avez choisie :

- Faites glisser sur la forme d’onde pour ne jouer qu’une partie de la boucle, d’un temps à un autre. Faites glisser la partie pour la déplacer, ou ses bords pour la redimensionner. Double-cliquez pour revenir à la boucle entière. Pour la placer en dehors des temps, maintenez la touche Option enfoncée en faisant glisser, ou pointez sur la forme d’onde et choisissez dans **Snap** un pas plus fin, ou Off. Si Curve ne connaît pas le tempo de la boucle, il n’y a pas de temps sur lesquels se caler : faites un clic droit sur la forme d’onde et choisissez **Set Length to Snap**.
- **Pitch** décale sa hauteur, jusqu’à 12 demi-tons vers le haut ou le bas : cliquez sur **−** ou **+**, faites glisser la barre, ou cliquez sur le nombre pour en saisir un. La plus petite barre l’accorde finement en cents. Double-cliquez sur l’une ou l’autre pour revenir à 0.
- **Match Key** accorde sa hauteur au morceau. Choisissez la tonalité du morceau, et les boucles mélodiques passent dans cette tonalité, en se décalant de six demi-tons au plus. Une boucle mineure dans un morceau majeur passe dans la relative mineure. Pour une boucle de batterie, c’est **Tune Kick**, qui définit la note sur laquelle accorder les grosses caisses. **Original** laisse cette boucle à sa propre hauteur, quoi que fassent les autres.
- **Sync** la joue au tempo du preset. **½×** la joue deux fois plus lentement, **2×** deux fois plus vite, et **1×** normalement. Si Curve ne connaît pas le tempo de la boucle, il demande sa longueur.
- **Free** la joue à la vitesse de votre choix, de 50 % à 200 %, sans changer sa hauteur. Faites glisser la barre, ou cliquez sur le nombre pour saisir un tempo. Double-cliquez dessus, ou cliquez sur **1×**, pour revenir au tempo propre de la boucle.
- Si Curve a mal lu le tempo d’une boucle, faites un clic droit dessus dans la liste et choisissez sa longueur dans **Length**, ou **Halve the Tempo** ou **Double the Tempo**. Curve retient ce changement, et le fichier reste tel quel.

Les emplacements, leurs réglages et Launch sont enregistrés avec le preset.

### Metronome

Joue un clic sur chaque temps pendant la lecture du transport, au tempo du preset et dans sa signature rythmique, le premier temps de chaque mesure étant plus aigu. Comme le Player, il n’a que des sorties : connectez-le au nœud Audio Output pour l’entendre. Connectez-le seulement à certaines sorties, comme celles de vos retours intra-auriculaires ou de votre casque, pour garder le clic hors du mix principal.

Sa fenêtre affiche les temps de la mesure, celui en cours étant allumé, et comporte le [tempo et le transport](editor.md), pour le démarrer et l’arrêter depuis là.

- **Volume :** le volume du clic.
- **Clicks :** sur chaque temps pendant la lecture du transport (Continuous), ou seulement pendant la première mesure après le démarrage (Count-in (First Bar Only)). Après un décompte, la fenêtre indique Count-in complete.
- **Accent First Beat :** le premier temps de chaque mesure est plus aigu. Désactivé, tous les temps sonnent de la même façon.

Le transport démarre au début de la mesure 1 : le premier clic est donc le premier temps d’une mesure. Dans une petite fenêtre, le Metronome n’affiche que les temps et le transport.
