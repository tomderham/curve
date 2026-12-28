# EQ et correction pour casque

Les casques sonnent rarement de façon équilibrée, et ils placent le son à l’intérieur de votre tête. Curve peut corriger les deux :

- **Parametric EQ** égalise la réponse en fréquence de votre casque, à partir d’un profil mesuré.
- **Headphone Crossfeed** laisse chaque oreille entendre un peu de l’autre côté, comme avec des enceintes.
- **Headphone Speaker Emulation** va plus loin, et place deux enceintes dans une pièce autour de vous.

Pour les utiliser avec plusieurs presets, placez-les dans [le master](master.md). Pour corriger aussi le son de votre Mac, voir [Loopback et audio du système](loopback.md).

## Utiliser un profil de casque AutoEQ

Cette opération nécessite une connexion Internet.

1. Cliquez avec le bouton droit sur l’arrière-plan de l’éditeur et sélectionnez Curve Plug-ins > Parametric EQ (import from AutoEQ...).
2. Dans le champ de recherche, saisissez le modèle de votre casque, par exemple HD 650 ou AirPods.
3. Sélectionnez un résultat pour voir sa courbe de réponse et ses filtres.
4. Cliquez sur Use this EQ. Curve crée un nœud Parametric EQ avec ces réglages.
5. [Connectez le nœud](editor.md) à votre chaîne.
6. Sélectionnez Save As Preset... pour le conserver.

Pour mettre à jour un nœud Parametric EQ existant, cliquez dessus avec le bouton droit et sélectionnez Import EQ from AutoEQ...

Si un modèle de casque est absent, cliquez sur Sync Index pour vérifier les ajouts récents à la base de données AutoEQ.

## Affiner ou trouver d’autres profils

- Pour ajuster les courbes cibles et la signature sonore, utilisez [autoeq.app](https://autoeq.app) et exportez la courbe d’EQ.
- Si votre casque n’est pas répertorié, vous pouvez aussi essayer [squig.link](https://squig.link), qui propose des mesures de casques et d’IEM issues de la communauté.

## Importer un fichier d’EQ

Curve importe les courbes d’EQ d’AutoEQ, de Squig.link et de REW, dans des fichiers `.txt`, `.csv`, `.tsv` ou `.eq`.

- Pour créer un nœud, cliquez avec le bouton droit sur l’arrière-plan de l’éditeur et sélectionnez Curve Plug-ins > Parametric EQ (import from file...), ou faites glisser le fichier sur la fenêtre de l’éditeur.
- Pour mettre à jour un nœud Parametric EQ existant, cliquez dessus avec le bouton droit et sélectionnez Import EQ from file... Vous pouvez aussi faire glisser le fichier sur sa fenêtre.

## Ajuster l’EQ à la main

Double-cliquez sur le nœud Parametric EQ pour ouvrir sa fenêtre. Elle montre l’EQ sous forme de graphique. Pour avoir plutôt la fenêtre d’Apple, faites un clic droit sur le nœud et choisissez Plug-in Window Shows, puis Native UI.

- Le graphique montre la réponse de l’EQ, telle que l’EQ d’Apple la calcule, avec un point numéroté pour chaque bande activée.
- Faites glisser un point pour changer la fréquence et le gain de sa bande. Maintenez Maj pour des réglages plus fins.
- Faites défiler ou balayez vers le haut sur un point pour resserrer sa bande, ou vers le bas pour l’élargir. Vous pouvez aussi pincer.
- Double-cliquez sur un endroit vide pour y activer une bande. Double-cliquez sur un point pour désactiver sa bande.
- Faites un clic droit sur un point pour changer le type de filtre de sa bande.
- Derrière la réponse s’affiche en temps réel le spectre du son qui entre dans l’EQ, avec son échelle en dBFS à droite. Pour voir le son qui en sort, les deux ou aucun, faites un clic droit sur le graphique et choisissez Spectrum, puis Output, Input and Output ou Off. Ce choix est enregistré avec le preset.
- La liste sous le graphique montre toutes les bandes, avec leur largeur à la fois en Q et en octaves. Faites glisser une valeur vers le haut ou le bas pour la changer, ou double-cliquez dessus pour en saisir une nouvelle.

Pour revoir la fenêtre d’Apple, cliquez sur le bouton vert de la barre de titre de la fenêtre, ou faites un clic droit sur le graphique et choisissez Show Native UI. Cliquez de nouveau sur le bouton vert pour revenir au graphique.

## Headphone Crossfeed

Au casque, chaque oreille n’entend que son propre canal. Le crossfeed laisse chaque oreille entendre aussi l’autre canal, plus doux et un peu plus tard, comme elle entendrait l’autre enceinte, pour une stéréo plus naturelle. Stéréo.

- **Classic** est un crossfeed avec un fort mélange des graves.
- **Natural** est comme des enceintes placées à un angle (**Angle**) de chaque côté de vous (15 à 60 degrés), avec le retard entre les oreilles d’une vraie tête, si bien que les sons se placent plus loin sur les côtés. Un son au centre ressort exactement comme il est entré.
- **Amount** règle la quantité de crossfeed.

Utilisez le bouton d’alimentation de sa fenêtre pour comparer avec et sans.

## Headphone Speaker Emulation

Deux enceintes dans une pièce, au casque. Choisissez un modèle avec les boutons en haut. Dans les deux modèles, **Ambience** règle le volume de la pièce par rapport aux enceintes (tout en bas, Off, il ne reste que le son direct des enceintes). Stéréo.

![Headphone Speaker Emulation, avec son modèle Natural](images/speaker-emulation@2x.png)

### Classic

Le son d’une régie : le Headphone Crossfeed, avec quelques premières réflexions et le son de la pièce.

- **Size** fait arriver les réflexions de la pièce plus tard et durer son son plus longtemps, ou l’inverse.
- **Damping** raccourcit la durée de résonance des aigus, pour une pièce plus mate et plus sombre.

### Natural

Une pièce que vous configurez. Il calcule les réflexions sur chaque mur, le sol et le plafond, les résonances graves de la pièce et la durée de sa réverbération, le tout entendu par une tête mesurée en chambre anéchoïque. Au départ, c’est une régie bien traitée : à partir de là, changez la taille de la pièce, baissez Treatment pour une pièce plus réverbérante, ou montez Reflections pour entendre ses murs plus clairement.

La pièce :

- **Width**, **Length** et **Height** règlent sa taille.
- **Treatment** règle l’absorption de ses murs, de nus à très traités.
- **Finish** détermine les matériaux du traitement et du sol. **Panels**, des panneaux poreux et de la moquette, absorbe les aigus au moins autant que les médiums, si bien que le son s’assombrit en s’éteignant. **Wood**, des lattes de bois et un plancher, absorbe les médiums plus que les aigus, pour une pièce plus brillante.
- **Reflections** règle la part du son qui revient en réflexions nettes, plutôt que dispersée dans le son de la pièce.
- **Console** ajoute une console de mixage devant vous, dont le dessus renvoie une partie du son des enceintes vers vos oreilles et bloque une partie de ce qui vient du sol.
- **Room EQ** corrige les graves de la pièce, comme le ferait l’égaliseur d’une cabine de mixage.

Les enceintes :

- **Monitors** détermine leur type : **Mains**, encastrées dans le mur avant, ou enceintes **Midfield**, **Coaxial** ou **Nearfield** à hauteur d’oreille. Les Mains dispersent moins le son que les autres et descendent plus bas dans les graves.
- **Distance** et **Angle** déterminent leur emplacement. Chaque type d’enceinte commence à la distance d’où on l’écoute habituellement, jusqu’à ce que vous régliez Distance vous-même. Si la pièce est trop petite pour un réglage, Distance et Angle affichent ce qui tient, et une pièce plus grande rétablit votre réglage.
- **Hold Level** garde les enceintes aussi fortes à toute Distance : les éloigner fait donc surtout ressortir la pièce. Désactivé, elles sont moins fortes en s’éloignant, comme de vraies enceintes.
- Avec Mains, vous êtes assis là où Distance vous place. Avec les autres, vous êtes assis à 38 % de la longueur de la pièce depuis le mur avant, ou plus loin si les enceintes l’exigent.

Votre tête :

- **Head** et **Pinna** adaptent cette tête à la vôtre : une tête plus grande entend les enceintes plus écartées, et des oreilles plus grandes abaissent les pics et creux des aigus.
- Charger l’un de ses [presets](curve-plugins.md#presets-d-un-seul-plug-in) laisse **Head** et **Pinna** tels quels, car ils correspondent à votre tête et non à la pièce.

Après un changement, Natural affiche **Updating…** le temps de calculer la nouvelle pièce, ce qui peut prendre quelques secondes si elle est grande et nue. D’ici là, vous entendez les réglages précédents.

### Comment Natural calcule sa pièce

Natural ne lit pas l’enregistrement d’une pièce. Il la calcule à partir de vos réglages, sous la forme de quatre réponses impulsionnelles, de chaque enceinte à chaque oreille, et y fait passer votre son sans latence. Il suppose que votre tête reste à une position fixe, toujours orientée dans la même direction. Elles se composent de ces parties :

- **Le son direct** vient de la direction de chaque enceinte, avec les différences de temps, de niveau et de timbre entre les oreilles que présente une tête artificielle. Elles proviennent des mesures SADIE II de l’université de York.
- **Les premières réflexions** sont calculées par la méthode des sources images : chaque mur, le sol et le plafond agissent comme un miroir acoustique, si bien qu’une réflexion s’entend comme une autre enceinte placée derrière. Natural trouve tous les trajets comptant jusqu’à trois rebonds, une quarantaine par enceinte. La longueur du trajet détermine son retard et son affaiblissement, chaque surface rencontrée en absorbe une partie et l’air retire un peu d’aigus. Les enceintes envoient moins d’aigus sur les côtés, donc un trajet qui part de biais est plus sourd. Chaque réflexion atteint ensuite les oreilles depuis sa propre direction, à travers la tête.
- **Les surfaces** absorbent une part différente à chaque fréquence, d’après des mesures publiées, et d’après la théorie dans l’extrême grave. Les murs nus sont en plaques de plâtre et le sol nu en béton, ou en parquet avec Wood. Treatment couvre une part croissante de chaque surface : de panneaux en fibre minérale, d’un piège à basses sur le mur arrière et de moquette ou, avec Wood, de lattes sur les murs latéraux.
- **La diffusion par les murs** est ce qu’un mur renvoie dans toutes les directions, plutôt que comme un miroir. Les surfaces irrégulières diffusent peu dans le grave et davantage plus haut, et Natural suit pour cela une courbe publiée. Reflections règle son intensité : ce qu’un mur diffuse est retiré des réflexions nettes et rejoint le son diffus.
- **Le son diffus** est ce qui reste quand les réflexions sont trop nombreuses pour être distinguées et viennent de partout. C’est du bruit, façonné par bandes de tiers d’octave. Chaque bande s’éteint dans le temps que donne la formule de réverbération d’Eyring pour la taille, les surfaces et l’air de la pièce. Son niveau dépend de la distance aux enceintes, de la largeur de leur rayonnement et de l’absorption de la pièce. Il s’installe à mesure que les premières réflexions arrivent, et se ressemble aux deux oreilles autant que pour une vraie tête : presque identique dans le grave, différent dans l’aigu.
- **Le grave de la pièce** est calculé à part, car les notes graves font résonner une pièce à des fréquences précises, ce que du bruit ne peut pas imiter. Sous la fréquence de Schroeder, environ 100 Hz dans la pièce de départ de Natural, il suit chaque réflexion jusqu’à l’extinction du son. Additionnées, elles forment les résonances de la pièce, ainsi que les bosses et les creux à votre place. Sur l’octave au-dessus, cela se fond dans les autres parties. Une grande pièce nue compte des millions de ces réflexions, c’est pourquoi sa mise à jour est la plus longue.
- **La console** est trop petite pour réfléchir les ondes longues : elle réfléchit donc les médiums et les aigus, mais peu de graves. De même, elle vous masque les médiums et les aigus des réflexions qui la traverseraient.

La pièce est toujours une boîte rectangulaire, vide à part la console.
