# Curve Plugins

Curve comprend les plug-ins suivants. Pour ajouter un plug-in à un preset, cliquez avec le bouton droit sur l’arrière-plan de l’éditeur et sélectionnez Curve Plugins. Ils y sont regroupés sous les mêmes rubriques que ci-dessous, les outils en premier.

Placez le pointeur sur une commande dans l’une de leurs fenêtres pour voir ce qu’elle fait, que l’éditeur soit ouvert ou non.

Réduisez la fenêtre du Meter, d’Audio Recorder, du Looper, du Player, du Metronome ou de Music Remote, par exemple pour l’intégrer à une disposition de scène : elle garde les commandes dont vous jouez et laisse de côté des options à mesure qu’elle rétrécit. Agrandissez-la pour les retrouver.


Les fenêtres de Gain, Compressor, Clipper, Pan, Stereo Utility, Delay, Headphone Crossfeed et des effets (BBD Modulation, Phaser, Reverb, Saturation et Tremolo) peuvent prendre n’importe quelle taille, et leurs commandes grandissent ou rétrécissent en conséquence. Celles qui ont un footswitch, assez petites, n’affichent plus que le footswitch, sous le nom du plug-in, par exemple pour l’activer depuis une disposition de scène.
## Outils (Tools)

Les outils n’ont pas d’audio, seulement une fenêtre : Transport, Score Viewer et Music Remote. Ils apparaissent en premier sous Curve Plugins, et dans l’éditeur ils s’affichent sous forme de puces dans une bande en haut, en dehors du flux du signal, plutôt que comme des nœuds à connecter. Double-cliquez sur une puce, ou cliquez sur son bouton de fenêtre, pour ouvrir sa fenêtre, et cliquez de nouveau sur le bouton pour la fermer. Cliquez dessus avec le bouton droit pour obtenir les mêmes options que pour un nœud. Un preset a au plus un exemplaire de chacun : en choisir un qu’il a déjà, coché dans le menu, place sa fenêtre au premier plan. Le [panneau de la barre des menus](menu-bar-panel.md) peut afficher un bouton pour chacun, dans sa section Tools, désactivée tant que vous ne l’activez pas dans Preferences > Menu Bar.

### Transport

Le tempo du preset, sa signature rythmique, Tap et Play/Stop, ainsi que Mono, Dim, Mute, le volume et le niveau de sortie, dans une fenêtre à part. C’est la barre supérieure de l’éditeur et les sections Tempo et Sortie du [panneau de la barre des menus](menu-bar-panel.md), pour une disposition de scène où vous ne voulez pas garder l’éditeur ouvert. Il n’a pas d’audio. Dans une fenêtre étroite, il place les commandes de sortie sur une deuxième rangée, et dans une fenêtre étroite et haute il utilise quatre rangées. Ses commandes s’agrandissent pour remplir une fenêtre plus haute.

Le tempo et la signature rythmique sont ceux du preset, et les commandes de sortie sont celles de Curve : ils sont donc identiques où que vous les changiez. Sa fenêtre s’ouvre avec le preset et reste là où vous la placez, comme les fenêtres des autres plug-ins.

### Score Viewer

Affiche un PDF ou une image d’une partition, d’une grille d’accords ou de paroles. Il n’a pas d’audio. Cliquez sur Open..., ou faites glisser un fichier sur sa fenêtre. Les fichiers PDF, PNG, JPEG, TIFF, GIF et HEIC sont pris en charge.

Tournez les pages avec ses boutons, d’un balayage sur le trackpad ou, lorsque Curve est l’app active, avec les touches fléchées, Page Up et Page Down, ou la barre d’espace, ce qu’envoient la plupart des pédales tourne-pages Bluetooth. Vous pouvez aussi assigner Next Page et Previous Page à un contrôleur avec [MIDI Learn](midi-control.md). Cliquez sur Two Pages pour afficher deux pages côte à côte.

Le fichier et la page sont enregistrés avec le preset. Réglez-le sur Vary by Scene pour donner à chaque [scène](presets.md) sa propre page. Lorsque les fenêtres de plug-ins du preset sont [verrouillées](editor.md) avec leurs barres de titre masquées, il n’affiche que la partition. Open... s’ouvre sur votre dossier Documents, ou sur le dossier choisi dans l’onglet Files des Preferences.

### Music Remote

Pilote l’app Musique ou Spotify, pour jouer sur un morceau sans quitter Curve. Il n’a pas d’audio propre. Pour entendre l’app à travers vos plug-ins, utilisez le [loopback](loopback.md).

Sa fenêtre affiche ce qui est en cours de lecture, avec la pochette, et permet de lire et de mettre en pause, de passer au morceau suivant ou précédent, et de se déplacer dans le morceau.

- **Musique :** recherchez dans votre bibliothèque dans l’onglet Library, ou lancez l’une de vos playlists. Search Apple Music ouvre la recherche dans l’app Musique, pour les morceaux qui ne sont pas dans votre bibliothèque.
- **Spotify :** Curve ne peut pas faire de recherche dans Spotify. Dans Spotify, sélectionnez Partager > Copier le lien sur un morceau, un album ou une playlist, puis collez le lien dans Music Remote et appuyez sur Retour.

Dans une fenêtre plus petite, la lecture en cours et les commandes partagent une rangée, la bibliothèque restant en dessous. Plus petite encore, jusqu’à environ 200 points de haut, les onglets et la recherche partagent une rangée, à côté d’une image plus petite, avec une courte liste de résultats. Une fenêtre large et basse, comme une bande en bas d’une disposition de scène, place plutôt la bibliothèque à côté de la lecture en cours. Seule une fenêtre très basse et étroite n’affiche que la lecture en cours.

La première fois, macOS demande si Curve peut contrôler Musique ou Spotify. Autorisez-le, sinon Music Remote ne peut pas fonctionner.

## EQ

- **Parametric EQ :** un raccourci vers AUNBandEQ, l’EQ paramétrique multibande d’Apple, souvent utilisé pour l’étalonnage. Multicanal. Le même menu permet d’[importer un profil de casque ou un fichier d’EQ](eq-and-autoeq.md).

## Casque (Headphones)

- **Headphone Crossfeed :** crossfeed pour une image stéréo plus naturelle au casque, avec une quantité réglable. Le footswitch de la fenêtre l’active et le désactive, pour comparer, et fait la même chose que le bouton de bypass du nœud. Stéréo.
- **Headphone Speaker Emulation :** émule au casque des enceintes de studio de champ moyen, crossfeed compris. Stéréo.

## Niveau (Level)

- **Gain :** réglage du volume de -96 dB à +24 dB, avec un bouton de coupure du son. Multicanal. 0 dB se trouve au milieu du bouton. Pour plus de gain, ajoutez un second nœud Gain.
- **Compressor :** deux pédales de compression classiques, un amplificateur de nivellement et un limiteur (Limiter). Choisissez-en un avec les boutons du haut ; le changement se fait en fondu enchaîné. L'indicateur du bas montre de combien le gain est réduit ou, avec **Output** sélectionné à côté, le niveau de sortie, comme le montre le Meter : RMS, crête réelle et une ligne à la crête réelle maintenue.
  - **OTA** est modélisé sur une pédale de compression des années 1970 dans le style de la Dyna Comp, construite autour d'une puce OTA (amplificateur opérationnel à transconductance) : un sustain écrasé et régulier, avec un clic à l'attaque de chaque note, car le gain baisse un instant après le début de la note. **Sensitivity** règle de combien les notes faibles sont remontées, d'environ 13 à 39 dB. **Output** règle le niveau. Après chaque note, le gain met une ou deux secondes à remonter.
  - **VCA** est modélisé sur une pédale de compression des années 1980 dans le style de la CS-3, construite autour d'une puce VCA (amplificateur commandé en tension) : plus doux, avec beaucoup de sustain. **Sustain** règle de combien les notes faibles sont remontées, d'environ 7 à 46 dB. **Attack** règle la vitesse à laquelle le gain remonte entre les notes, d'environ une seconde à un dixième de seconde : plus haut laisse passer davantage l'attaque de chaque note, et tout en haut les notes graves prennent un peu de grain, car le gain suit chaque cycle. **Tone** atténue ou accentue les aigus, jusqu'à 10 dB. **Level** règle le niveau de sortie.
  - **Optical** est modélisé sur un amplificateur de nivellement à transistors dans le style du LA-3A, dont le gain est fixé par une cellule optique, un panneau lumineux qui éclaire une photorésistance : doux et régulier, pour les voix, la basse et les mixages. **Peak Reduction** règle la quantité de compression, et **Gain** le niveau ensuite. Avec **Limit** désactivé, le taux est d'environ 2,5:1 ; activé, d'environ 4:1 en compression profonde. Il réagit en une milliseconde environ, revient à mi-chemin en 60 ms environ, puis lentement, en quelques secondes, ou jusqu'à 15 après une compression longue et forte, comme la cellule.
  - **Limiter** est un limiteur propre à anticipation (lookahead) : sa sortie ne dépasse pas **Ceiling**, de -12 à 0 dBTP, mesuré en crête réelle (true peak), comme le mesure le Meter. **Input** règle le gain en entrée, de -12 à +24 dB : plus haut limite davantage et sonne plus fort. **Release** règle la vitesse à laquelle le gain revient après de brèves crêtes, de 10 ms à 1 seconde. Après une longue limitation, il revient jusqu'à 5 fois plus lentement, pour que les sons tenus ne pompent pas.
  - OTA et VCA ont **Drive**, de -24 à +12 dB, qui règle la force avec laquelle le signal attaque la pédale. Le niveau de sortie reste à peu près le même, mais plus de Drive comprime plus tôt et ajoute davantage du grain du circuit.
  - **Link**, activé par défaut, donne à tous les canaux un seul détecteur, pour qu'ils soient réduits ensemble et que l'image stéréo tienne. Désactivez-le pour compresser chaque canal séparément. **Reset** remet les réglages du modèle à leurs valeurs par défaut ; double-cliquez sur un bouton pour ne réinitialiser que celui-ci. Avec **Output**, **Level** ou **Gain** à 50 %, la sortie reste sous -1 dBFS quels que soient les autres réglages, même sur les attaques les plus dures. Les valeurs par défaut retirent environ 10 dB à un jeu dont les crêtes tournent autour de -12 dBFS ; pour un jeu plus doux, vers -24 dBFS, montez Sensitivity, Sustain ou Peak Reduction vers 75 %. Sur Optical, plus de Peak Reduction baisse aussi le niveau, comme sur l'original : remontez-le avec Gain, qui arrondit plutôt que de dépasser la pleine échelle. Les valeurs par défaut du Limiter laissent un tel jeu intact et n'attrapent que les crêtes. Le footswitch de la fenêtre fait la même chose que le bouton de bypass du nœud, et son voyant est allumé tant que l’effet est actif.
  - 2 ms de latence (96 échantillons à 48 kHz), la même pour chaque modèle, car le Limiter anticipe. Curve la compense, et Bypass garde le même retard, donc changer de modèle ou passer en bypass ne décale pas le placement dans le temps. Multicanal.
- **Clipper :** écrête chaque canal à un plafond compris entre -50 et 0 dBFS, comme protection contre les accentuations d’EQ, avec un indicateur d’écrêtage. Il n’apporte une protection que si le plafond est inférieur à 0 dBFS. Le footswitch de la fenêtre fait la même chose que le bouton de bypass du nœud. Aucune latence. Multicanal.
- **Meter :** affiche l’une de quatre vues de ce que vous y connectez. Levels affiche le RMS, moyenné sur environ 300 ms (une sinusoïde se lit 3 dB sous sa crête), le true peak en dBTP et la corrélation stéréo, où +1 correspond au mono et -1 à une opposition de phase. VU affiche des vumètres à aiguille avec un temps de montée de 300 ms, et vous pouvez choisir le niveau qui indique 0 VU : -20, -18, -14 ou -10 dBFS. Loudness affiche les LUFS momentané, court terme et intégré (ITU-R BS.1770 / EBU R128), avec l’historique de la dernière minute. Spectrum affiche la puissance combinée des deux canaux, et L/R les superpose séparément. Clip s’allume lorsqu’un échantillon dépasse 0 dBFS et reste allumé jusqu’à ce que vous cliquiez dessus. Il mesure tant que sa fenêtre est ouverte, ou que le [panneau de la barre des menus](menu-bar-panel.md) l’affiche, et la sonie intégrée repart de zéro à chaque ouverture de la fenêtre. Par défaut, il n’a pas de sorties : connectez-le donc en dérivation depuis n’importe quelle broche. Pour l’insérer dans la chaîne, ajoutez des sorties avec Configure Audio I/O ; l’audio le traverse alors sans modification. Aucune latence. Mono ou stéréo.

## Stéréo (Stereo)

- **Pan :** place une entrée mono dans la sortie stéréo, avec une loi de panoramique de 0, -3, -4,5 ou -6 dB au centre. Avec une entrée stéréo, définie à l’aide de Configure Audio I/O, il agit comme une commande de balance.
- **Stereo Utility :** inversion gauche/droite, somme mono, gauche ou droite seule, et largeur stéréo de 0 à 200 %. Stéréo.
- **Mid/Side Encoder :** convertit la gauche et la droite en Mid sur la première broche et en Side sur la seconde. Stéréo.
- **Mid/Side Decoder :** reconvertit Mid et Side en gauche et droite. Placez un encodeur et un décodeur de part et d’autre du traitement séparé des deux broches. L’aller-retour est exact au bit près. Stéréo.

## Temps et phase (Time and Phase)

- **Delay :** retard par échantillons entiers allant jusqu’à 2 secondes, affiché en échantillons, millisecondes ou centimètres, pour aligner des enceintes ou synchroniser l’audio avec la vidéo. Le modifier pendant la lecture peut provoquer un bref clic. Multicanal.
- **Invert Phase :** inverse la polarité de chaque canal. Multicanal.

## Effets (Effects)

- **BBD Modulation :** un flanger, un chorus stéréo, un délai analogique et un vibrato, chacun modélisé d’après le circuit d’une pédale BBD (bucket-brigade delay) classique des années 1980. Choisissez-en un avec les boutons en haut.
  - **Flanger** a les quatre réglages de la pédale. **Manual** règle le retard, de 6,4 ms à 0,5 ms. **Depth** règle l’ampleur du balayage du LFO ; à 100 %, Manual n’a plus d’effet, comme sur la pédale. **Rate** règle la vitesse du LFO, d’un balayage toutes les 14 secondes à 12 par seconde, et le balayage se resserre aux vitesses élevées. **Res** (résonance) ajoute de la réinjection pour un son métallique et résonant. Près du maximum, elle peut osciller d’elle-même aux retards courts : baissez-la si elle siffle.
  - **Chorus** a **Rate**, d’un balayage toutes les 3 secondes à presque 4 par seconde, et **Depth**, l’ampleur du balayage du retard par le LFO autour de 5 ms. **Mode** règle ce que donnent les deux sorties de la pédale, à gauche et à droite : en **I**, le son sec plus le chorus à gauche et le son sec moins le chorus à droite, pour un chorus stéréo large qui reste un chorus normal en mono ; en **II**, le chorus seul à gauche, pour un vibrato, et le son sec à droite. Les canaux impairs reçoivent la sortie gauche et les canaux pairs la droite. **Width**, un ajout de Curve, règle l’écart entre la gauche et la droite : à 100 %, la valeur par défaut, ce sont les deux sorties de la pédale ; baissez-le pour rapprocher la droite de la sortie gauche, et à 0 % les deux côtés reçoivent la sortie gauche, comme la pédale sonne dans un seul ampli.
  - **Analog Delay** a **Repeat Rate**, le retard de 300 ms à 20 ms, l’essentiel du changement se faisant en haut de la course du bouton, comme sur la pédale ; **Echo**, le niveau des échos ; et **Intensity**, le nombre de répétitions. Chaque répétition est plus sombre que la précédente. À partir de 90 % environ, les échos s’accumulent et s’emballent d’eux-mêmes : baissez Intensity si cela s’emballe. Comme sur la pédale, un compandeur maintient bas le souffle de la puce à retard : vous ne l’entendez que sous les échos. Aux retards longs, la puce ajoute aussi un léger grésillement métallique au-dessus des échos, que le haut-parleur d’un ampli guitare masquerait normalement. **Smooth** le supprime. La pédale ne l’a pas : il est donc désactivé par défaut.
  - **Vibrato** ne donne que le signal traité : la hauteur de tout le son ondule. **Rate** règle la vitesse, de 2 à 14 ondulations par seconde, et l’amplitude se resserre aux vitesses élevées, comme sur la pédale. **Depth** règle l’ampleur de l’ondulation ; en haut de sa course, elle devient très profonde. **Rise Time** règle le temps que met le vibrato à atteindre son plein effet chaque fois que l’effet est activé, d’immédiat à environ 3 secondes, comme sur la pédale.
  - Les quatre ont **Drive**, qui règle l’intensité avec laquelle le signal attaque le circuit, pour plus ou moins de saturation, sans changer le niveau de sortie. Plus haut, le son est davantage compressé et coloré, comme une guitare au signal fort dans la pédale ; cela s’entend plus sur le chorus que sur le flanger. **Noise** règle le souffle de la puce à retard, de désactivé, par défaut, jusqu’à 0 dB, le niveau de la pédale elle-même. Le footswitch de la fenêtre fait la même chose que le bouton de bypass du nœud, et son voyant est allumé tant que l’effet est actif.
  - Aucune latence. Multicanal, avec un seul LFO ou une seule horloge pour tous les canaux, pour que l’image stéréo reste en place.
- **Phaser :** trois phasers, chacun modélisé sur le circuit d'une pédale phaser classique des années 1970. Choisissez-en un avec les boutons du haut. Un phaser mélange le son avec une copie passée dans une chaîne d'étages passe-tout, ce qui creuse des encoches dans le spectre, et un LFO les déplace de haut en bas.
  - **JFET** a quatre étages, balayés par des transistors, pour un balayage doux et vocal à deux encoches. **Speed** règle le LFO, d'un balayage toutes les 7 secondes à 8 par seconde, et le balayage se resserre aux vitesses élevées, comme sur la pédale. **Feedback** renvoie le dernier étage dans le deuxième, comme la version ultérieure de la pédale, pour un balayage plus fort et plus marqué.
  - **Optical** a dix étages, dont six balayés par des photorésistances, pour cinq encoches et un son riche et liquide. Le balayage monte vite et redescend lentement, car les résistances mettent du temps à se remettre de la lumière. **Speed** règle le LFO, d'un balayage toutes les 10 secondes à 10 par seconde. **Intensity** fonctionne comme le sélecteur de la pédale : **1** un balayage étroit, **2** un large, **3** et **4** les mêmes avec réinjection.
  - **OTA** a quatre étages construits autour d'amplificateurs à transconductance, qui ajoutent un peu de grain aux signaux forts. **Rate** règle le LFO, d'un balayage toutes les 11 secondes à 16 par seconde. **Color** renvoie la sortie vers l'entrée, pour un balayage profond et résonant, proche du sifflement. Comme sur la pédale, il élargit aussi le balayage et ralentit le LFO d'environ un tiers.
  - Les trois ont **Drive**, qui règle la force avec laquelle le signal attaque le circuit, sans changer le niveau de sortie. Plus haut fait ressortir le grain des transistors et des amplificateurs, surtout sur JFET. Le footswitch de la fenêtre fait la même chose que le bouton de bypass du nœud, et son voyant est allumé tant que l’effet est actif. Comme sur les pédales, l'effet est plus fort que le son sec, jusqu'à 6 dB aux crêtes entre les encoches.
  - Aucune latence. Multicanal, avec un seul LFO pour tous les canaux afin que l'image stéréo reste stable.
- **Reverb :** une réverbération stéréo douce pour un usage courant, d’une petite pièce à une grande salle, réglée pour les synthés et autres sons tenus. Sa sortie est stéréo, avec une entrée mono ou stéréo : un synthé mono obtient donc une réverbération stéréo.
  - **Mix** règle la quantité de réverbération entendue, du son sec à la réverbération seule. Quand le Reverb est sur une branche à part, remélangée à côté du son sec, réglez-le sur 100 %.
  - **Pre-delay** laisse un intervalle de 250 ms au plus avant le début de la réverbération, ce qui garde nette l’attaque de chaque note. **Size** règle la taille de l’espace, et **Decay** le temps que met la réverbération à s’éteindre, de 0,2 à 30 secondes (le temps pour baisser de 60 dB).
  - **Modulation** ajoute un mouvement lent à la queue, qui adoucit les résonances métalliques. Baissez-la si les notes tenues ondulent en hauteur.
  - **Low Cut** et **High Cut** filtrent ce qui entre dans la réverbération. **Low Decay** et **High Decay** règlent la durée de résonance des graves, sous 200 Hz environ, et des aigus, au-dessus de 4 kHz environ, en proportion de Decay. Un Low Decay plus bas évite que la basse et les nappes deviennent confuses, et un High Decay plus bas donne une queue plus sombre et plus douce. **Width** resserre la réverbération, de la stéréo complète au mono.
  - **Freeze** fige la réverbération telle quelle, tant qu’il est activé, et ne laisse rien entrer de nouveau, pour un drone ou une nappe sous votre jeu. Le footswitch de la fenêtre fait la même chose que le bouton de bypass du nœud, et son voyant est allumé tant que l’effet est actif. Réactivé, le Reverb repart sans queue.
  - Aucune latence. Il utilise très peu de CPU, et presque rien en l’absence de son.
- **Saturation :** saturation de bande (Tape), de transformateur (Transformer) et de lampe (Tube). Choisissez-en une avec les boutons du haut. La bande suit le modèle de bande analogique de Jatin Chowdhury, et la lampe Airwindows Tube2 de Chris Johnson.
  - **Tape** modélise l'hystérésis magnétique de la bande, qui arrondit et comprime les crêtes avec surtout des harmoniques impaires, puis la tête de lecture. **Saturation** abaisse le niveau où la bande sature, pour qu'elle comprime plus tôt. **Bias** règle la prémagnétisation de la bande : plus haut est plus propre ; plus bas élargit l'hystérésis pour un son plus rugueux, et sous 25 % environ les sons faibles disparaissent, comme sur une bande sous-polarisée. **Speed** règle la vitesse de défilement, 7,5, 15 ou 30 pouces par seconde : plus lente perd plus d'aigus et abaisse le head bump, une légère bosse de basses d'environ 3 dB (38, 76 ou 152 Hz).
  - **Transformer** modélise le noyau d'un transformateur, qui sature d'abord dans le grave, et d'autant plus que la note est grave, avec des harmoniques impaires qui épaississent la basse tandis que médiums et aigus restent propres. **Core Size** règle à quel moment le noyau sature : un petit sature plus tôt et plus haut, et amincit un peu l'extrême grave, comme les petits transformateurs ; un grand reste propre jusqu'à ce qu'on le pousse fort.
  - **Tube** est un étage de préampli à lampe, avec des harmoniques paires pour un son chaud et épais. **Character** règle à quel moment et avec quelle douceur il sature : plus haut sature plus tôt et ajoute plus d'harmoniques paires. Poussé fort, il arrondit en douceur au lieu d'écrêter.
  - Les trois ont **Drive**, de −24 à +24 dB, qui règle la force avec laquelle le signal attaque le modèle. Le niveau est égalisé : un signal à −12 dBFS ressort au même niveau quel que soit le Drive, donc les passages forts sont compressés et les faibles remontent. Le footswitch de la fenêtre fait la même chose que le bouton de bypass du nœud, et son voyant est allumé tant que l’effet est actif.
  - 4 échantillons de latence, les mêmes pour chaque modèle : ils tournent à 8 fois la fréquence d'échantillonnage, pour que la distorsion ne se replie pas en sons inharmoniques. Curve la compense, et Bypass garde le même retard pour que le placement dans le temps ne bouge pas. Multicanal, chaque canal saturé séparément. Tape est celui des trois qui utilise le plus de CPU.
- **Tremolo :** trois trémolos, chacun modélisé sur le circuit d'un trémolo classique : une pédale des années 1990 et deux amplis des années 1960. Choisissez-en un avec les boutons du haut. Un trémolo monte et baisse le niveau, avec un LFO.
  - **VCA** est la pédale, d'une pulsation douce à un hachage net. **Rate** règle le LFO, d'environ une fois par seconde à 13 fois par seconde. **Wave** règle sa forme : tout en bas, un triangle, pour une pulsation douce et régulière ; en montant, le triangle est écrêté vers un carré, qui garde le niveau en haut pendant la plus grande partie de chaque cycle et découpe un court silence dans le son, comme sur la pédale. **Depth** règle jusqu'où le niveau descend : à 0 %, pas de trémolo ; à 100 %, les creux vont presque jusqu'au silence. Comme sur la pédale, l'extrême grave, sous 85 Hz environ, est un peu allégé tant que l'effet est actif.
  - **Optical** est le trémolo d'un ampli du milieu des années 1960 : une lampe néon s'allume brièvement une fois par cycle face à une résistance photosensible, qui tire le niveau vers le bas. Le niveau chute vite à chaque éclair et remonte plus lentement pendant que la résistance récupère, pour une pulsation profonde. **Speed** règle le LFO, d'environ 4 à 12 fois par seconde. Aux vitesses élevées, la résistance ne récupère pas complètement entre les éclairs, si bien que le trémolo devient moins profond, comme sur l'ampli. **Intensity** règle jusqu'où le niveau est tiré vers le bas.
  - **Harmonic** est le trémolo harmonique d'un ampli du début des années 1960 : il sépare le son en graves et en aigus, et monte les uns pendant qu'il baisse les autres, pour un mouvement plus doux et tournoyant plutôt qu'une pulsation. **Speed** règle le LFO, d'environ 3 à 9 fois par seconde ; l'amplitude se resserre aux vitesses élevées, comme sur l'ampli. **Intensity** règle jusqu'où les bandes montent et descendent ; l'essentiel du changement se fait dans le dernier quart du bouton. **Drive** règle la force avec laquelle le signal attaque la lampe, de −24 à +6 dB, sans changer le niveau : plus haut ajoute de la chaleur et de la compression, et resserre l'amplitude. Comme sur l'ampli, les médiums où les bandes se croisent, vers 400 Hz, sont plus faibles que les graves et les aigus, même avec Intensity à 0.
  - Sur les trois, le niveau ne dépasse jamais celui du son sec, sauf les bandes de Harmonic au sommet de leur mouvement.
  - **Sync**, un ajout de Curve, cale la vitesse sur le tempo du preset : la vitesse devient une valeur de note, de la ronde à la triple croche, avec notes pointées et triolets. Pendant que le transport joue, le LFO suit le temps : sur chaque temps de la valeur de note, le niveau de VCA et d'Optical est tout en haut, et les aigus de Harmonic sont au plus fort. Les oscillateurs des amplis tournent librement, comme sur les amplis : Sync règle donc leur vitesse et les ramène doucement sur le temps. Démarrés sur le temps, ils sont en place tout de suite ; sinon, ils se calent en quelques secondes. Une valeur plus rapide ou plus lente que ce que permet le circuit est tenue à sa vitesse la plus rapide ou la plus lente, et l'affichage sous les boutons l'indique ; le LFO tourne alors librement.
  - L'affichage sous les boutons indique la vitesse actuelle du LFO. Le footswitch de la fenêtre fait la même chose que le bouton de bypass du nœud, et son voyant est allumé tant que l’effet est actif. À l'activation, ou au changement de modèle, le LFO repart en haut de son cycle.
  - Aucune latence. Multicanal, avec un seul LFO pour tous les canaux afin que l'image stéréo reste stable. Harmonic est celui des trois qui utilise le plus de CPU.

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

Met en boucle ce qui arrive en entrée, comme une pédale de looper. Stéréo. Assignez ses boutons à des footswitchs avec [MIDI Learn](midi-control.md) pour en jouer sans les mains.

- **Le bouton principal** enregistre, ferme la boucle et la lit, superpose une nouvelle couche, puis relit la boucle, tour à tour. Il indique ce qu’il fera ensuite.
- **Stop** arrête la boucle. Assigné à un contrôleur, il relance aussi une boucle arrêtée. **Undo** annule la dernière superposition, et Redo la rétablit. **Clear** efface la boucle.
- **Start :** si le premier enregistrement démarre tout de suite (Immediately), après un décompte d’une mesure au tempo et à la signature rythmique du preset (After a 1-Bar Count-in), ou quand le son arrive (When Sound Starts).
- **Sync to Tempo :** arrondit la première boucle à un nombre entier de mesures au [tempo et à la signature rythmique](editor.md) du preset.
- **Loop Volume :** le volume de lecture de la boucle.
- **Older Layers :** la part de ce qui existe déjà que garde chaque superposition, à partir de 100 %. Des valeurs plus basses laissent les couches anciennes s’estomper.
- **Reverse** et **Half Speed :** lisent la boucle à l’envers, ou à mi-vitesse, une octave plus bas.
- **Fade Out on Stop :** Stop fait disparaître la boucle en fondu sur 3 secondes. Appuyez de nouveau sur Stop pour l’arrêter tout de suite.
- **Save as File... :** enregistre la boucle dans un fichier WAV 24 bits. Les boucles ne sont pas enregistrées avec les presets.

Dans une fenêtre plus petite, le Looper garde les commandes dont vous jouez et affiche autant d’options que la place le permet, en commençant par Loop Volume et Start.

Une boucle peut durer jusqu’à 60 secondes.

### Player

Lit des fichiers audio depuis une playlist, comme des pistes d’accompagnement. Il n’a que des sorties, comme un instrument : connectez-le donc au nœud Audio Output avec le reste de votre audio. Stéréo, ou mono avec les deux côtés de la piste mixés.

- Cliquez sur Add..., ou faites glisser des fichiers sur sa fenêtre, pour ajouter des fichiers WAV, AIFF, FLAC, MP3, M4A, AAC, CAF ou Ogg. Faites glisser les pistes pour les réordonner.
- Utilisez les boutons lecture/pause, arrêt, précédent et suivant, et cliquez sur la forme d’onde pour vous déplacer dans la piste.
- Le menu au-dessus de la playlist définit ce qui se passe à la fin d’une piste : Stop at End, Play Next Track ou Repeat Track.

La playlist et la piste en cours sont enregistrées avec le preset. Réglez le Player sur Vary by Scene pour donner à chaque [scène](presets.md) les siennes. Add... ouvre votre dossier Musique, ou le dossier choisi dans l’onglet Files des Preferences.

### Metronome

Joue un clic sur chaque temps pendant la lecture du transport, au tempo du preset et dans sa signature rythmique, le premier temps de chaque mesure étant plus aigu. Comme le Player, il n’a que des sorties : connectez-le au nœud Audio Output pour l’entendre. Connectez-le seulement à certaines sorties, comme celles de vos retours intra-auriculaires ou de votre casque, pour garder le clic hors du mix principal.

Sa fenêtre affiche les temps de la mesure, celui en cours étant allumé, et comporte le [tempo et le transport](editor.md), pour le démarrer et l’arrêter depuis là.

- **Volume :** le volume du clic.
- **Clicks :** sur chaque temps pendant la lecture du transport (Continuous), ou seulement pendant la première mesure après le démarrage (Count-in (First Bar Only)). Après un décompte, la fenêtre indique Count-in complete.
- **Accent First Beat :** le premier temps de chaque mesure est plus aigu. Désactivé, tous les temps sonnent de la même façon.

Le transport démarre au début de la mesure 1 : le premier clic est donc le premier temps d’une mesure. Dans une petite fenêtre, le Metronome n’affiche que les temps et le transport.

## Commandes assignables avec MIDI Learn

Consultez [Contrôle MIDI](midi-control.md) pour savoir ce que chaque plug-in expose.
