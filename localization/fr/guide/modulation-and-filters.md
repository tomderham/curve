# Modulation et filtres

## BBD Modulation

Un flanger, un chorus stéréo, un délai analogique, un vibrato et un chorus pour basse, chacun modélisé d’après le circuit d’une pédale BBD (bucket-brigade delay) classique des années 1980. Choisissez un modèle avec les boutons du haut.

![BBD Modulation, avec son modèle Chorus](images/bbd-modulation@2x.png)

- **Flanger** (Boss BF-2) a les quatre réglages de la pédale.
  - **Manual** règle le retard, de 6,4 ms à 0,5 ms.
  - **Depth** règle l’ampleur du balayage du LFO ; à 100 %, Manual n’a plus d’effet, comme sur la pédale.
  - **Rate** règle la vitesse du LFO, d’un balayage toutes les 14 secondes à 12 par seconde, et le balayage se resserre aux vitesses élevées.
  - **Res** (résonance) ajoute de la réinjection pour un son métallique et résonant. Près du maximum, elle peut osciller d’elle-même aux retards courts : baissez-la si elle siffle.
- **Chorus** (Boss CE-3) est un chorus stéréo.
  - **Rate** règle la vitesse du LFO, d’un balayage toutes les 3 secondes à près de 4 par seconde, et **Depth** l’ampleur du balayage du délai autour de 5 ms.
  - **Mode** règle ce que donnent les deux sorties de la pédale, à gauche et à droite : en **I**, le son sec plus le chorus à gauche et le son sec moins le chorus à droite, pour un chorus stéréo large qui reste un chorus normal en mono ; en **II**, le chorus seul à gauche, pour un vibrato, et le son sec à droite. Les canaux impairs reçoivent la sortie gauche et les canaux pairs la droite.
  - **Width**, un ajout de Curve, règle l’écart entre la gauche et la droite : à 100 %, la valeur par défaut, ce sont les deux sorties de la pédale ; baissez-le pour rapprocher la droite de la sortie gauche, et à 0 % les deux côtés reçoivent la sortie gauche, comme la pédale sonne dans un seul ampli.
- **Analog Delay** (Boss DM-2) donne des échos chaleureux, chacun plus sombre que le précédent.
  - **Repeat Rate** règle le délai, de 300 ms jusqu’à 20 ms, avec l’essentiel du changement près du haut du potentiomètre, comme sur la pédale.
  - **Echo** règle le niveau des échos, et **Intensity** le nombre de répétitions. À partir de 90 % environ, les échos s’accumulent et s’emballent d’eux-mêmes : baissez Intensity si cela s’emballe.
  - Comme sur la pédale, un compandeur maintient bas le souffle de la puce à retard : vous ne l’entendez que sous les échos. Aux retards longs, la puce ajoute aussi un léger grésillement métallique au-dessus des échos, que le haut-parleur d’un ampli guitare masquerait normalement. **Smooth** le supprime. La pédale ne l’a pas : il est donc désactivé par défaut.
- **Vibrato** (Boss VB-2) ne donne que le signal traité : la hauteur de tout le son ondule. **Rate** règle la vitesse, de 2 à 14 ondulations par seconde, et l’amplitude se resserre aux vitesses élevées, comme sur la pédale. **Depth** règle l’ampleur de l’ondulation ; en haut de sa course, elle devient très profonde. **Rise Time** règle le temps que met le vibrato à atteindre son plein effet chaque fois que l’effet est activé, d’immédiat à environ 3 secondes, comme sur la pédale.
- **Bass Chorus** (Boss CE-2B) est modélisé d’après le circuit d’une pédale de chorus pour basse BBD classique des années 1980. Il est mono : chaque canal reçoit le même chorus, séparément. **Rate** règle la vitesse, d’un balayage toutes les 3 secondes à environ 3,5 par seconde, et **Depth** l’ampleur du balayage du retard par le LFO autour de 5 ms. **E.Level** règle le chorus par rapport au son sec, de 16 dB en dessous jusqu’à l’égalité. Comme sur la pédale, plus E.Level est haut, plus il tient les graves à l’écart du chorus, pour que la fondamentale de la basse reste stable : le chorus s’amincit en dessous d’environ 60 Hz au minimum et en dessous d’environ 300 Hz au maximum.
  - **Low Filter**, un ajout de Curve repris d’une pédale de chorus pour basse plus récente (Boss CEB-3), écarte davantage de graves. Tout en haut, la valeur par défaut, c’est le son de la pédale elle-même ; baissez-le pour monter sa fréquence de coupure, à environ 130 Hz au milieu et 1 kHz tout en bas.
- Les cinq ont **Drive**, qui règle l’intensité avec laquelle le signal attaque le circuit, pour plus ou moins de saturation, sans changer le niveau de sortie. Plus haut, le son est davantage compressé et coloré, comme une guitare au signal fort dans la pédale ; cela s’entend plus sur le chorus que sur le flanger.
- **Noise** règle le souffle de la puce à retard, de désactivé, par défaut, jusqu’à 0 dB, le niveau de la pédale elle-même.
- Aucune latence. Multicanal, avec un seul LFO ou une seule horloge pour tous les canaux, pour que l’image stéréo reste en place.

## Phaser

Trois phasers, chacun modélisé sur le circuit d'une pédale phaser classique des années 1970. Choisissez un modèle avec les boutons du haut. Un phaser mélange le son avec une copie passée dans une chaîne d'étages passe-tout, ce qui creuse des encoches dans le spectre, et un LFO les déplace de haut en bas.

- **JFET** (MXR Phase 90) a quatre étages, balayés par des transistors, pour un balayage doux et vocal à deux encoches. **Speed** règle le LFO, d'un balayage toutes les 7 secondes à 8 par seconde, et le balayage se resserre aux vitesses élevées, comme sur la pédale. **Feedback** renvoie le dernier étage dans le deuxième, comme la version ultérieure de la pédale, pour un balayage plus fort et plus marqué.
- **Optical** (MXR Phase 100) a dix étages, dont six balayés par des photorésistances, pour cinq encoches et un son riche et liquide. Le balayage monte vite et redescend lentement, car les résistances mettent du temps à se remettre de la lumière. **Speed** règle le LFO, d'un balayage toutes les 10 secondes à 10 par seconde. **Intensity** fonctionne comme le sélecteur de la pédale : **1** un balayage étroit, **2** un large, **3** et **4** les mêmes avec réinjection.
- **OTA** (Electro-Harmonix Small Stone) a quatre étages construits autour d'amplificateurs à transconductance, qui ajoutent un peu de grain aux signaux forts. **Rate** règle le LFO, d'un balayage toutes les 11 secondes à 16 par seconde. **Color** renvoie la sortie vers l'entrée, pour un balayage profond et résonant, proche du sifflement. Comme sur la pédale, il élargit aussi le balayage et ralentit le LFO d'environ un tiers.
- Les trois ont **Drive**, qui règle la force avec laquelle le signal attaque le circuit, sans changer le niveau de sortie. Plus haut fait ressortir le grain des transistors et des amplificateurs, surtout sur JFET. L'effet est à peu près au niveau du son sec.
- Aucune latence. Multicanal, avec un seul LFO pour tous les canaux afin que l'image stéréo reste stable.

## Tremolo

Trois trémolos, chacun modélisé sur le circuit d'un trémolo classique : une pédale des années 1990 et deux amplis des années 1960. Choisissez un modèle avec les boutons du haut. Un trémolo monte et baisse le niveau, avec un LFO.

- **VCA** (Boss TR-2) est la pédale, d'une pulsation douce à un hachage net.
  - **Rate** règle le LFO, d'environ une fois par seconde à 13 fois par seconde.
  - **Wave** règle sa forme : tout en bas, un triangle, pour une pulsation douce et régulière ; en montant, le triangle est écrêté vers un carré, qui garde le niveau en haut pendant la plus grande partie de chaque cycle et découpe un court silence dans le son, comme sur la pédale.
  - **Depth** règle jusqu'où le niveau descend : à 0 %, pas de trémolo ; à 100 %, les creux vont presque jusqu'au silence. Comme sur la pédale, l'extrême grave, sous 85 Hz environ, est un peu allégé tant que l'effet est actif.
- **Optical** (Fender Deluxe Reverb, AB763) est le trémolo d'un ampli du milieu des années 1960 : une lampe néon s'allume brièvement une fois par cycle face à une résistance photosensible, qui tire le niveau vers le bas. Le niveau chute vite à chaque éclair et remonte plus lentement pendant que la résistance récupère, pour une pulsation profonde. **Speed** règle le LFO, d'environ 4 à 12 fois par seconde. Aux vitesses élevées, la résistance ne récupère pas complètement entre les éclairs, si bien que le trémolo devient moins profond, comme sur l'ampli. **Intensity** règle jusqu'où le niveau est tiré vers le bas.
- **Harmonic** (Fender Concert, 6G12-A) est le trémolo harmonique d'un ampli du début des années 1960 : il sépare le son en graves et en aigus, et monte les uns pendant qu'il baisse les autres, pour un mouvement plus doux et tournoyant plutôt qu'une pulsation. **Speed** règle le LFO, d'environ 3 à 9 fois par seconde ; l'amplitude se resserre aux vitesses élevées, comme sur l'ampli. **Intensity** règle jusqu'où les bandes montent et descendent ; l'essentiel du changement se fait dans le dernier quart du bouton. **Drive** règle la force avec laquelle le signal attaque la lampe, de −24 à +18 dB, sans changer le niveau : plus haut ajoute de la chaleur et de la compression, et resserre l'amplitude. Comme sur l'ampli, les médiums où les bandes se croisent, vers 400 Hz, sont plus faibles que les graves et les aigus, même avec Intensity à 0.
- Avec VCA et Optical, le niveau ne dépasse jamais celui du son sec. Les bandes de Harmonic le dépassent au sommet de leur mouvement, ce qui compense ses médiums plus faibles.
- **Sync**, un ajout de Curve, cale la vitesse sur le tempo du preset : la vitesse devient une valeur de note, de la ronde à la triple croche, avec notes pointées et triolets. Pendant que le transport joue, le LFO suit le temps : sur chaque temps de la valeur de note, le niveau de VCA et d'Optical est tout en haut, et les aigus de Harmonic sont au plus fort. Les oscillateurs des amplis tournent librement, comme sur les amplis : Sync règle donc leur vitesse et les ramène doucement sur le temps. Démarrés sur le temps, ils sont en place tout de suite ; sinon, ils se calent en quelques secondes. Une valeur plus rapide ou plus lente que ce que permet le circuit est tenue à sa vitesse la plus rapide ou la plus lente, et l'affichage en haut à droite de l'image l'indique ; le LFO tourne alors librement.
- L'affichage en haut à droite de l'image indique la vitesse actuelle du LFO. À l'activation, ou au changement de modèle, le LFO repart en haut de son cycle.
- Aucune latence. Multicanal, avec un seul LFO pour tous les canaux afin que l'image stéréo reste stable. Harmonic est celui des trois qui utilise le plus de CPU.

## Rotary

Un haut-parleur rotatif et son ampli à lampes, captés par deux micros. Quand il tourne, le son enfle et retombe, ondule en hauteur et se déplace d'un côté à l'autre. Choisissez l'une des deux cabines avec les boutons du haut.

- **Horn & Drum** est la cabine d'un orgue, dans le style d'une Leslie 122 : les aigus, au-dessus d'environ 800 Hz, sortent d'un pavillon tournant, et les graves d'un tambour tournant. Les deux tournent à des vitesses légèrement différentes, et le tambour, plus lourd, met bien plus longtemps que le pavillon à changer de vitesse.
- **Drum** est une cabine pour guitare, dans le style d'une Fender Vibratone : un seul haut-parleur qui joue dans un tambour tournant, pour un son plus sombre et plus simple.
- **Speaker**, sur Drum, est l'ampli et le haut-parleur de la cabine elle-même. Désactivez-le pour utiliser une IR de baffle à la place : il ne reste que le tambour tournant et la position des micros, et Drive disparaît.
- Le premier commutateur au pied passe de **Slow** à **Fast**, et les rotors prennent leur temps pour y arriver. **Brake** les laisse ralentir jusqu'à l'arrêt. Associez l'un ou l'autre à une pédale avec [MIDI Learn](midi-control.md).
- Les boutons **Slow** et **Fast** ajustent les deux vitesses ; 100 % est celle de la cabine, environ 40 et 400 tours par minute. **Acceleration** règle la rapidité avec laquelle les rotors changent de vitesse : à 200 %, deux fois plus vite.
- **Drive** règle à quel point l'ampli est poussé, du son clair au grondement.
- **Balance**, sur Horn & Drum, favorise le tambour vers la gauche et le pavillon vers la droite.
- **Distance** règle la distance entre les micros et la cabine : de près, le son est plus haché ; de loin, plus doux. **Width** règle leur écartement autour d'elle, pour un son stéréo plus large ; à 0 %, les deux sont au même endroit et le son est mono.
- L'image montre la cabine vue de dessus avec les micros, et la vitesse actuelle des rotors.
- Aucune latence. Entrée mono ou stéréo, sortie stéréo. La cabine n'a qu'un ampli : un son stéréo est donc mixé en mono à l'entrée.
- **Où le placer** : Rotary est une cabine complète, il n'a donc pas besoin d'IR de baffle.
  - Pour un orgue, un synthé ou une voix, placez-le après l'instrument, avec le delay et la réverb après lui.
  - Pour une guitare, placez Drum après le [Guitar Amp](amps-and-cabinets.md) ou un modèle d'ampli. Pour le son d'un haut-parleur précis, ou si un ampli saturé sonne trop grésillant, désactivez Speaker et ajoutez un **IR Loader** avec une IR de baffle, avant ou après Rotary. Placée après, une IR stéréo reste stéréo.

## Envelope Filter

Trois auto-wahs et une pédale wah. Choisissez un modèle avec les boutons du haut. Un auto-wah balaie un filtre résonant avec votre jeu : chaque note l'ouvre, et il se referme à mesure que la note s'éteint.

- **Optical** (DOD 440) est modélisé sur le circuit d'une pédale de filtre d'enveloppe classique des années 1970 à 1990. Votre jeu, amplifié, allume une LED, et une résistance sensible à la lumière accorde un pic résonant au-dessus du son sec, pour un balayage doux et vocal.
  - **Input** règle le niveau de votre signal à l'entrée du circuit : à travers une interface, une guitare est souvent bien plus faible qu'un micro dans une pédale, montez-le donc si Level doit être presque au maximum ; le niveau de sortie ne change pas.
  - **Level** règle la force de jeu nécessaire pour déplacer le filtre : le balayage commence au-delà d'un seuil et s'ouvre complètement environ 7 dB au-dessus, réglez-le donc pour que les notes douces le bougent à peine et que les notes fortes l'ouvrent complètement.
  - **Range** règle où commence le balayage, d'environ 40 Hz à 450 Hz ; le haut est vers 4 kHz. Le pic monte vite et redescend lentement, à mesure que la résistance se remet de la lumière.
- **Synth** (Mutronics Mutator) s'inspire d'un filtre d'enveloppe de studio classique des années 1990 : un passe-bas à 24 dB/oct, comme sur un synthé.
  - **Sensitivity** règle la force avec laquelle votre jeu pousse l'enveloppe.
  - **Attack** et **Release** ralentissent la vitesse à laquelle l'enveloppe peut monter, jusqu'à 2 secondes, et descendre, jusqu'à 5 secondes ; à 0 elle suit votre jeu.
  - **Env Sweep** règle jusqu'où l'enveloppe déplace la coupure, jusqu'à 10 octaves vers le haut ou vers le bas, et **Cut Off** où elle commence.
  - **Resonance** rend le filtre plus gras à bas réglage et lui donne un twang vocal plus haut ; près du maximum il oscille tout seul, à sa coupure.
  - **Gate** fait de l'enveloppe une porte : grande ouverte tant que vous jouez plus fort que le seuil de Sensitivity, fermée en dessous, mise en forme par Attack et Release.
  - **VCA** laisse aussi l'enveloppe régler le niveau, si bien que les notes douces sont plus douces et que le silence entre les notes reste silencieux, comme avec un noise gate.
  - Synth a aussi un LFO : **Rate** de 0,1 à 100 fois par seconde, une forme triangle, carrée ou en rampe, et **LFO Depth**, à 0 au départ, si bien que le LFO est coupé jusqu'à ce que vous le montiez. **LFO to** l'envoie au niveau (**VCA**), au filtre (**VCF**) ou aux deux.
  - **Stereo Inverted** retourne le LFO à droite, pour des balayages stéréo et un panoramique automatique.
  - Chaque canal a sa propre enveloppe ; **Linked** leur en donne une seule, tirée de leur mélange.
  - **Sidechain** fait plutôt suivre à l'enveloppe la deuxième paire de broches d'entrée du nœud, par exemple une boucle de batterie qui balaie une nappe de synthé.
- **Trigger** (Lovetone Meatball) s'inspire d'une pédale de filtre déclenché classique des années 1990. Chaque note plus forte que **Sensitivity** déclenche un balayage : il monte à la vitesse que règle **Attack** tant que la note tient le déclencheur, et redescend à la vitesse que règle **Decay**, si bien que le balayage a la même forme sur chaque note, quelle que soit la façon dont elle s'éteint. Un Attack lent avec un Decay court le bouge à peine, comme sur la pédale.
  - **Intensity** règle jusqu'où va le balayage, **Sweep** dans quel sens, **Up** ou **Down**.
  - **Filter** choisit un passe-haut (**HP**, 12 dB par octave), passe-bande (**BP**, 6 dB par octave de chaque côté) ou passe-bas (**LP**, 12 dB par octave), éclairé par une LED comme dans Optical, et **Range** le place, en quatre crans espacés d'une octave.
  - **Color** ajoute de la résonance, jusqu'au bord de l'oscillation.
  - **Blend** le mélange au son sec : le passe-bas et le passe-haut en sortent inversés, si bien qu'entre les deux ils annulent des parties du son, pour des effets proches du phaser avec un point idéal.
  - **Trigger** sur **Off** donne un filtre fixe que règle Intensity ; **½** ignore les basses sous 150 Hz, pour que les notes aiguës le déclenchent plus facilement.
  - **Supply**, **9 V** ou **12 V**, règle la marge : à 9 V les réglages élevés de Color saturent plus tôt.
- **Wah** (Dunlop Cry Baby) est modélisé sur le circuit d'une pédale wah classique, avec sa bobine, pour le balayage vocal familier d'environ 450 Hz talon baissé à 1,6 kHz pointe baissée.
- **Source**, sous le panneau, règle ce qui déplace le filtre.
  - **Envelope**, c'est votre jeu ; avec Wah, **Sensitivity**, **Attack** et **Release** règlent comment il ouvre le wah.
  - **Pedal** vous donne **Position**, du talon baissé à 0 % à la pointe baissée à 100 % : assignez-lui une pédale d'expression avec [MIDI Learn](midi-control.md), et les modèles Optical, Synth et Trigger deviennent des filtres manuels, Position prenant la place de l'enveloppe.
  - **LFO** balaie le filtre avec le LFO, de 0 jusqu'à sa Depth.
- L'affichage en haut à droite de l'image indique la fréquence actuelle du filtre, et le voyant à côté s'allume tant que le déclencheur de Trigger, ou la porte de Synth, est ouvert. À l'activation, ou au changement de modèle, l'effet repart de zéro.
- Aucune latence. Multicanal, chaque canal filtré séparément. Optical et Wah sont ceux des quatre qui utilisent le plus de CPU.

Les noms de produits et de sociétés cités sur cette page sont des marques de leurs propriétaires, qui ne sont pas affiliés à Curve et ne le cautionnent pas. Consultez [Noms de produits](curve-plugins.md#noms-de-produits).
