# EQ et dynamique

## Parametric EQ

Un raccourci vers AUNBandEQ, l’EQ paramétrique multibande d’Apple, souvent utilisé pour l’étalonnage. Multicanal. Le même menu permet d’[EQ et correction pour casque](eq-and-autoeq.md). Sa fenêtre montre l’EQ sous forme de graphique dont vous pouvez faire glisser les bandes, sur un spectre en temps réel ; voir [EQ et correction pour casque](eq-and-autoeq.md).

## Graphic EQ

Une pédale d’EQ graphique à sept bandes, pour guitare ou basse. Choisissez **Guitar** ou **Bass** avec les boutons du haut ; chacun garde ses propres réglages, et le changement se fait en fondu enchaîné de l’un à l’autre. La courbe au-dessus des curseurs montre ce qu’elle fait à chaque fréquence, à mesure que vous la réglez.

![Graphic EQ, réglé pour renforcer les médiums d’un solo](images/graphic-eq@2x.png)

- **Guitar** (Boss GE-7) est modélisé sur le circuit d’une pédale d’EQ pour guitare, avec des bandes à 100, 200, 400 et 800 Hz et 1,6, 3,2 et 6,4 kHz. La bande de 6,4 kHz est un plateau : elle relève ou abaisse tout ce qui est au-dessus d’environ 4 kHz.
- **Bass** (Boss GE-7B) est modélisé sur le circuit de la version basse de la même pédale, avec des bandes à 62, 125, 250 et 500 Hz et 1 et 2 kHz. La bande de 4 kHz est un plateau à partir d’environ 4 kHz.
- Chaque curseur accentue ou atténue sa bande jusqu’à 15 dB, et son nombre indique de combien, au centre de la bande ; la bande la plus haute, un plateau, atteint environ 11 dB sur Guitar et 12 dB sur Bass. Comme sur la pédale, les bandes interagissent : plus un curseur va loin, plus sa bande est étroite, et les bandes voisines s’additionnent, si bien que deux curseurs montés ensemble relèvent les fréquences entre eux davantage que chacun seul. **Level** règle le niveau de sortie, de -15 à +15 dB. Double-cliquez sur un curseur pour le recentrer.
- Par exemple : montez 800 Hz et 1,6 kHz, et un peu Level, pour un boost de médiums à enclencher pendant les solos ; avant une saturation, baissez 100 et 200 Hz pour des graves plus serrés ; après, baissez 3,2 et 6,4 kHz pour adoucir le grésillement.
- Le souffle et l’écrêtage de la pédale ne sont pas modélisés : elle reste propre, si loin que vont les curseurs. Aucune latence. Multicanal.

## Exciter

Apporte de la brillance et de la présence comme un exciter de studio classique. Il prend les aigus au-dessus de **Tune**, en tire des harmoniques, et ne mélange que celles-ci au signal sec. Contrairement à une montée des aigus, il ajoute de nouveaux harmoniques au-dessus des notes au lieu de renforcer ce qui est là, si bien qu’un enregistrement terne sonne plus clair sans devenir dur aussi vite. Un jeu doux et un jeu fort reçoivent la même proportion d’harmoniques, et le début de chaque note en reçoit davantage, ce qui fait ressortir son attaque.

- **Tune** règle où commence la bande, de 800 Hz à 10 kHz : plus bas donne de la présence aux voix et aux guitares, plus haut ajoute de l’air.
- **Drive**, de -24 à +12 dB, règle la force avec laquelle les aigus génèrent les harmoniques, quel que soit le niveau de votre jeu : baissez-le pour une excitation plus légère et plus propre, montez-le pour des harmoniques plus nombreux et plus durs.
- **Harmonics** va de subtil et doux, surtout une octave au-dessus, à riche et granuleux.
- **Mix** règle la quantité ajoutée. Le signal sec reste toujours à son plein niveau, et un peu suffit : montez Mix jusqu’à entendre l’effet, puis redescendez légèrement. 100 %, c’est plus que ce dont la plupart des sons ont besoin.
- **Solo** ne joue que ce qui est ajouté, pour l’entendre seul pendant que vous réglez les autres commandes.
- Ce n’est pas un treble booster (le Boost de Drive), qui accentue et sature tout le signal, pour une guitare dans un ampli. L’exciter laisse le signal sec tel quel et y ajoute, il convient donc aux voix, aux batteries et aux mixages autant qu’aux guitares après l’ampli.
- 15 échantillons de latence : les harmoniques sont créés au double de la fréquence d’échantillonnage, pour ne pas se replier en sons inharmoniques. Curve la compense, et Bypass garde le même retard pour que le placement dans le temps ne bouge pas. Multicanal, chaque canal séparément.

## Noise Gate

Coupe le bruit entre les notes, comme le souffle et le ronflement d'une guitare quand vous ne jouez pas. Placez-le en début de chaîne, juste après l'entrée de l'interface, ou plus loin dans la chaîne avec **Sidechain** (ci-dessous).

Choisissez un modèle avec les boutons du haut ; changer n'interrompt pas le son. L'indicateur sous les boutons de modèle montre ce qu'entend le gate, face au point où il s'ouvre (la ligne claire) et où il se ferme (la ligne atténuée), avec le gain en dessous. Le voyant à côté est vert quand le gate est ouvert, orange pendant qu'il atténue une note, et rouge quand il est fermé.

- **Guitar** a deux boutons. **Threshold** règle le point d'ouverture, et **Decay** la vitesse de fermeture quand vous arrêtez, en temps pour descendre de 60 dB, de 30 ms à 1,5 s. Une note qui s'éteint lentement est atténuée avec elle, sur les derniers dB au-dessus du bruit, au lieu d'être coupée. Il s'ouvre en une fraction de milliseconde, si bien que l'attaque du médiator passe entière.
- **Studio** a toutes les commandes, pour la batterie, la voix et le mixage autant que pour la guitare. Ses réglages plus fins, **Hysteresis**, **Knee**, **SC HPF**, **SC LPF** et **Lookahead Time**, s'ouvrent depuis **Advanced**.
  - **Hysteresis** règle de combien sous **Threshold** il se ferme, de 0 à 20 dB, pour qu'il ne batte pas sur un son qui hésite à ce niveau.
  - **Ratio** va jusqu'à ∞:1, un gate ; des rapports plus bas baissent le son progressivement sous le seuil, comme un expandeur, et suivent un son qui décroît.
  - **Range** est l'atténuation maximale, de 0 dB à Mute : de -10 à -20 dB sonne naturel sur une batterie.
  - **Knee** adoucit le passage au seuil.
  - **Attack**, de 0,02 à 50 ms, règle la vitesse d'ouverture : plus lente pour les swells.
  - **Hold**, jusqu'à 500 ms, le garde ouvert après que le son est passé sous le point de fermeture, et **Release**, de 5 ms à 4 s, règle la vitesse de fermeture ensuite, en temps pour descendre de 60 dB.
  - **SC HPF** et **SC LPF** filtrent ce qu'écoute le gate, à 24 dB/oct, par exemple pour ignorer un ronflement ou la repisse de la grosse caisse dans un micro de caisse claire, et **Sidechain Listen** fait entendre ce qu'il entend à travers eux.
  - **Link**, activé par défaut, donne un seul détecteur à tous les canaux, pour qu'ils s'ouvrent et se ferment ensemble.
- **Calibrate** règle le seuil pour vous. Étouffez les cordes et appuyez sur **Start** : il écoute le bruit pendant environ 4 secondes. Jouez ensuite quelques notes isolées, aussi doucement que vous jouez jamais. Il s'arrête de lui-même après quatre notes, ou appuyez sur **Done**. Il montre de combien vos notes les plus douces dépassent le bruit, le seuil choisi, et combien de temps une note aussi douce résonne avant que le gate l'atténue. Appuyez sur **Apply** pour l'utiliser. **Skip** le règle d'après le bruit seul. Si votre jeu le plus doux est trop proche du bruit pour que le gate les distingue, il le dit : montez le volume de la guitare, ou réduisez le bruit à sa source. Calibrez avec la configuration avec laquelle vous jouez, puisqu'il mesure ce qu'entend le gate. Si le bruit monte plus tard de 6 dB au-dessus de ce qu'il a mesuré, un point apparaît sur le bouton Calibrate.
- **Sidechain** : le gate écoute ses broches de sidechain au lieu de son entrée. Pour couper aussi le bruit qu'ajoute un drive ou un simulateur d'ampli, placez le gate après eux, et reliez aussi l'entrée de l'interface aux broches de sidechain. Le gate décide alors d'après la guitare propre, qui distingue le jeu du bruit bien mieux qu'un signal distordu, et coupe tout le bruit que la chaîne a ajouté. Curve aligne les broches de sidechain sur l'entrée du gate, quelle que soit la latence des plug-ins intermédiaires. Si rien n'arrive aux broches de sidechain, le gate écoute son entrée à la place, et la fenêtre l'indique.
- **Lookahead**, désactivé par défaut, ouvre le gate juste avant chaque note, pour que même son premier instant passe. Il ajoute 5 ms de latence (240 échantillons à 48 kHz), que Curve compense ; en bypass, il n'en ajoute aucune. Sur Studio, **Lookahead Time** règle l'avance d'ouverture, jusqu'à 5 ms ; sur Guitar, elle est de 2 ms.
- Chaque modèle a un preset par défaut, **Guitar Default** et **Studio Default**, qui remet ses commandes à leurs valeurs par défaut ; double-cliquez sur un bouton pour ne réinitialiser que celui-ci. Pas de latence sans Lookahead. Multicanal ; les broches de sidechain sont mono ou stéréo.

## Compressor

Deux pédales de compression classiques, un limiteur de crêtes de studio, un amplificateur de nivellement, deux compresseurs à lampes et un limiteur transparent (Limiter). Choisissez-en un avec les boutons du haut ; le changement se fait en fondu enchaîné.

L'indicateur du bas montre de combien le gain est réduit ou, avec **Output** sélectionné au-dessus, le niveau de sortie, comme le montre le Meter : RMS, crête réelle et une ligne à la crête réelle maintenue.

- **OTA** (MXR Dyna Comp) est modélisé sur une pédale de compression des années 1970, construite autour d'une puce OTA (amplificateur opérationnel à transconductance) : un sustain écrasé et régulier, avec un clic à l'attaque de chaque note, car le gain baisse un instant après le début de la note. **Sensitivity** règle de combien les notes faibles sont remontées, d'environ 13 à 39 dB. **Output** règle le niveau. Après chaque note, le gain met une ou deux secondes à remonter.
- **VCA** (Boss CS-3) est modélisé sur une pédale de compression des années 1980, construite autour d'une puce VCA (amplificateur commandé en tension) : plus doux, avec beaucoup de sustain. **Sustain** règle de combien les notes faibles sont remontées, d'environ 7 à 46 dB. **Attack** règle la vitesse à laquelle le gain remonte entre les notes, d'environ une seconde à un dixième de seconde : plus haut laisse passer davantage l'attaque de chaque note, même en jouant vite, et tout en haut les notes graves prennent un peu de grain, car le gain suit chaque cycle. **Tone** atténue ou accentue les aigus, jusqu'à 10 dB. **Level** règle le niveau de sortie.
- **FET** (UREI 1176) est modélisé sur le circuit d'un limiteur de crêtes de studio des années 1970, dont le gain est commandé par un FET (transistor à effet de champ) : très rapide, avec un peu de mordant, pour la voix, la basse et la batterie. Il n'a pas de seuil : **Input** règle combien il compresse, et **Output** le niveau ensuite, qui reste sous -1 dBFS avec Output à 0 dB. Les valeurs par défaut enlèvent jusqu'à environ 7 dB à un jeu dont les crêtes sont vers -12 dBFS ; montez Input pour compresser davantage. **Attack**, de 20 à 800 µs, et **Release**, de 50 ms à 1,1 seconde, règlent la vitesse à laquelle le gain baisse et remonte. Plus bas, c'est plus rapide, à l'inverse des boutons de l'original. **Ratio** va de 4:1 à 20:1 ; **All** correspond à l'original avec tous les boutons de taux enfoncés à la fois, pour un son agressif qui pompe. Avec Attack et Release au plus rapide, les notes graves saturent, car le gain suit chaque cycle. Après un long passage fort, les derniers dB mettent environ une seconde à revenir, même avec le Release le plus rapide.
- **Optical** (UREI LA-3A) est modélisé sur un amplificateur de nivellement à transistors, dont le gain est fixé par une cellule optique, un panneau lumineux qui éclaire une photorésistance : doux et régulier, pour les voix, la basse et les mixages. **Peak Reduction** règle la quantité de compression, et **Gain** le niveau ensuite. Avec **Limit** désactivé, le taux est d'environ 2,5:1 ; activé, d'environ 4:1 en compression profonde. Il réagit en une milliseconde environ, revient à mi-chemin en 200 ms environ, puis lentement, en quelques secondes, ou jusqu'à 10 après une compression longue et forte, comme la cellule.
- **Variable-Mu** (Gates Sta-Level) est modélisé sur un amplificateur de nivellement à lampes des années 1950, avec tout son circuit, du transformateur d'entrée à celui de sortie : doux et dense, pour les voix, la basse et les mixages. Son gain est fixé par une lampe qui amplifie moins à mesure que le signal charge les condensateurs de temporisation. **Input** règle la quantité de compression, et **Output** le niveau ensuite. **Recovery** règle la vitesse à laquelle le gain remonte, d'environ une seconde sur Fast à plusieurs sur Slow. Avec **Double** activé, il remonte plus tôt après des crêtes brèves, mais lentement après de longs passages forts. **Balance** à 0 % a des lampes de sortie parfaitement appariées ; plus haut, elles ne le sont plus, ce qui ajoute un peu de chaleur, surtout dans les graves. Vers 50 %, on est au plus près des enregistrements d'un appareil réel auxquels il a été comparé. La différence est subtile.
- **Tube Opto** (Tube-Tech CL 1B) est modélisé sur un compresseur à lampes, qui a une cellule optique comme Optical, mais avec des réglages de temps et un amplificateur à lampes derrière : propre et régulier, pour les voix, la basse et les instruments acoustiques. Un son constant au niveau de **Threshold**, de -50 à 0 dBFS, est baissé de 1 dB, et ce qui est plus fort l'est de plus en plus. **Ratio** va de 2:1 à 10:1, et **Gain** règle le niveau ensuite. **Timing** sur Fixed agit en quelques millisecondes et revient vite ; Manual suit **Attack** et **Release**, plus haut étant plus lent ; Both agit comme Fixed et revient selon Release. Les attaques fortes peuvent dépasser la pleine échelle quand Gain est monté.
- **Limiter** est un limiteur propre à anticipation (lookahead) : sa sortie ne dépasse pas **Ceiling**, de -12 à 0 dBTP, mesuré en crête réelle (true peak), comme le mesure le Meter. **Input** règle le gain en entrée, de -12 à +24 dB : plus haut limite davantage et sonne plus fort. **Release** règle la vitesse à laquelle le gain revient après de brèves crêtes, de 10 ms à 1 seconde. Après une longue limitation, il revient jusqu'à 5 fois plus lentement, pour que les sons tenus ne pompent pas.
- OTA et VCA ont **Drive**, de -24 à +12 dB, qui règle la force avec laquelle le signal attaque la pédale. Le niveau de sortie reste à peu près le même, mais plus de Drive comprime plus tôt et ajoute davantage du grain du circuit.
- **Link**, activé par défaut, donne à tous les canaux un seul détecteur, pour qu'ils soient réduits ensemble et que l'image stéréo tienne. Désactivez-le pour compresser chaque canal séparément.
- Chaque modèle a un preset par défaut, **OTA Default**, **VCA Default**, **FET Default**, **Optical Default**, **Variable-Mu Default**, **Tube Opto Default** et **Limiter Default**, qui remet ses réglages à leurs valeurs par défaut ; double-cliquez sur un bouton pour ne réinitialiser que celui-ci.
- Avec **Output**, **Level** ou **Gain** à 50 %, la sortie reste sous -1 dBFS quels que soient les autres réglages, même sur les attaques les plus dures. Les valeurs par défaut retirent environ 10 dB à un jeu dont les crêtes tournent autour de -12 dBFS ; pour un jeu plus doux, vers -24 dBFS, montez Sensitivity, Sustain ou Peak Reduction vers 75 %. Sur Optical, plus de Peak Reduction baisse aussi le niveau, comme sur l'original : remontez-le avec Gain, qui arrondit plutôt que de dépasser la pleine échelle. Les valeurs par défaut du Limiter laissent un tel jeu intact et n'attrapent que les crêtes.
- Variable-Mu et Tube Opto calculent un circuit à lampes entier pour chaque échantillon ; ils utilisent donc davantage le processeur que les autres modèles.
- Presque aucune latence (4 échantillons), sauf avec le Limiter : 2 ms (96 échantillons à 48 kHz), car il anticipe. Curve la compense, et Bypass garde le même retard, donc passer en bypass ne décale pas le placement dans le temps. Passer au Limiter ou le quitter le décale légèrement. Multicanal.

## De-Esser

Adoucit les « s » et les « ch » perçants d'une voix, et laisse le reste intact. Il les compare au niveau récent de la voix : il fonctionne donc de la même façon que l'on chante doucement ou fort, et il n'y a pas de seuil à régler.

- **Split**, le choix par défaut, ne baisse que les aigus, et la voix garde son corps. **Wide** baisse tout le son pendant cet instant, ce qui peut être plus naturel sur la voix parlée.
- **Frequency** règle où commencent les sons perçants, de 2 à 12 kHz : plus bas pour une voix grave, plus haut pour une voix aiguë. Activez **Listen** pour n'entendre que ce qu'il enlève : ce devrait être les « s » et rien d'autre. Si vous y entendez des mots, montez Frequency ou baissez Sensitivity.
- **Sensitivity** règle à quel point un « s » peut être faible et être encore détecté. Si les mots ordinaires deviennent ternes, baissez-le.
- **Reduction** règle de combien il les baisse au maximum, jusqu'à 20 dB. Trop, et la voix zézaie.
- La barre du bas montre de combien il baisse en ce moment.
- Placez-le après un compresseur, qui fait ressortir les « s », et avant un delay ou une réverbération, qui les répéteraient. Aucune latence. Multicanal, tous les canaux sont baissés ensemble.

## Clipper

Écrête chaque canal à un plafond compris entre -50 et 0 dBFS, comme protection contre les accentuations d’EQ, avec un indicateur d’écrêtage. Il n’apporte une protection que si le plafond est inférieur à 0 dBFS. Aucune latence. Multicanal.

## Volume

Une pédale de volume et une montée de volume automatique. Choisissez un modèle avec les boutons du haut. Multicanal, chaque canal au même niveau. Sans latence, sauf en Swell avec **Every Note**.

- **Curve** règle la façon dont le niveau suit la pédale, ou la montée. **Linear** est régulière, **Audio**, le réglage par défaut, est comme la courbe logarithmique d'une vraie pédale, et **Steep** garde l'essentiel du volume pour la fin. Un ampli ou un drive saturé égalise le niveau, donc devant lui le son semble arriver tôt : essayez **Steep**, ou placez Volume après.
- **Pedal** est une pédale de volume.
  - **Position** va du talon à 0 % à la pointe à 100 %. Avec la courbe Audio, à mi-course le niveau est 12 dB plus bas. Assignez-y une pédale d'expression avec [MIDI Learn](midi-control.md).
  - **Min Volume** règle le niveau au talon : Off pour le silence, ou jusqu'à 0 dB, pour que la pédale passe d'un niveau plus bas à un plus haut, par exemple un niveau rythmique et un niveau solo.
- **Swell** fait monter chaque note depuis le silence, pour des montées façon violon sans tourner le bouton de volume de la guitare.
  - **Rise** règle le temps de montée de chaque note, de 50 ms à 4 secondes.
  - **Sensitivity** règle à quel point une note peut être douce et monter quand même ; les plus douces restent muettes.
  - **Restart** règle ce qui lance la montée suivante. Avec **After Pause**, le réglage par défaut, une note reste au plein niveau jusqu'à l'arrêt du son, donc rejouer sonne à plein volume. Avec **Every Note**, une nouvelle note relance la montée, même sur une note qui sonne encore, qui descend de 20 dB puis remonte, mais une note dans la première moitié de **Rise**, ou très proche de la précédente, comme la corde suivante d'un accord gratté, rejoint la montée en cours. Une note qui s'éteint est tenue jusqu'à 10 dB sous **Sensitivity**, puis disparaît en fondu, prête pour la suivante.
  - Placez Swell avant un délai ou une réverbération pour des nappes ambiantes. Position règle toujours le niveau, donc une pédale d'expression reste le volume général. Avec **Every Note**, le son est retardé de 10 ms, que Curve compense, pour baisser l'ancienne note avant l'arrivée de la nouvelle. En bypass, il n'y a pas de retard.
- La barre sous les boutons montre le gain du moment.

Les noms de produits et de sociétés cités sur cette page sont des marques de leurs propriétaires, qui ne sont pas affiliés à Curve et ne le cautionnent pas. Consultez [Noms de produits](curve-plugins.md#noms-de-produits).
