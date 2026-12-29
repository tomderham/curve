# Presets

Un preset stocke un graphe entier : ses plug-ins et leurs réglages, ses connexions, le routage des canaux audio et les assignations MIDI. Changer de preset vous permet de modifier les réglages des mêmes plug-ins, de passer à d’autres plug-ins ou de changer le routage des canaux.

## Enregistrer un preset

1. Cliquez sur Save... dans le [panneau de la barre des menus](menu-bar-panel.md), ou sélectionnez Save As Preset... dans le menu de Curve. Dans l’éditeur, appuyez sur ⇧⌘S.
2. Saisissez un nom et cliquez sur Save.

Les modifications ne sont pas enregistrées automatiquement dans le preset. Utilisez Save As Preset... chaque fois que vous souhaitez les conserver. Tant que le preset actuel comporte des modifications non enregistrées, l’en-tête Presets du panneau indique modified. Le titre de l’éditeur indique alors Edited après le nom du preset, avec un point dans son bouton de fermeture. Toute modification compte, y compris les réglages d’un plug-in, à la main ou par MIDI, ainsi que sa mise en bypass ou en sourdine. L’endroit où en est un Player, un Score Viewer ou un Loop Player ne compte pas. Certains plug-ins tiers ne signalent pas toutes les modifications faites dans leur propre fenêtre : elles peuvent n’être indiquées qu’à la prochaine ouverture de Curve, mais elles sont enregistrées avec le preset.

Dans l’éditeur, appuyez sur ⌘S, ou sélectionnez Save dans le menu de l’éditeur, pour enregistrer le preset actuel sous son propre nom. Une [scène](#scènes) ouvre plutôt la fenêtre Save Preset, qui indique quelles autres scènes l’enregistrement met à jour.

⌘S n’enregistre l’emplacement de vos fenêtres de plug-ins que si vous le confirmez. Le preset garde la disposition des fenêtres qu’il a déjà : les fenêtres que vous avez ouvertes ou déplacées un moment ne changent donc pas la façon dont il s’ouvrira la prochaine fois. Pour enregistrer les fenêtres telles qu’elles sont, cliquez sur le bouton de disposition des fenêtres, à côté du cadenas dans la barre supérieure de l’éditeur, et sélectionnez Save Window Layout to, suivi du nom du preset. Si elles diffèrent de la disposition enregistrée, le bouton porte un point, et ⌘S vous demande s’il faut aussi enregistrer la disposition. Si vous choisissez Save Preset Only, Curve ne vous le redemande pas avant le prochain chargement du preset. Ou utilisez Save As Preset... et cochez Save window layout : l’option est déjà cochée quand vous enregistrez sous un nouveau nom, mais pas quand vous remplacez le preset actuel. Voir [Dispositions des fenêtres](editor.md#dispositions-des-fenêtres).

Par défaut, si vous quittez Curve avec des modifications non enregistrées, il les conserve et les restaure à la prochaine ouverture, sans modifier le fichier du preset. Charger un autre preset les abandonne. Vous pouvez aussi demander à Curve de les sauvegarder toutes les 5 minutes, pour pouvoir les restaurer après une fermeture inattendue. Voir [Référence des réglages](settings.md).

## Modifier un preset existant

1. Chargez le preset en cliquant dessus dans le panneau de la barre des menus.
2. Effectuez vos modifications.
3. Sélectionnez Save As Preset..., choisissez le nom existant, puis confirmez que vous souhaitez le remplacer. Ou, dans l’éditeur, appuyez sur ⌘S.

## Changer de preset

Vos presets sont listés dans le [panneau de la barre des menus](menu-bar-panel.md), par ordre alphabétique, chaque groupe de scènes étant réuni, et le preset actuel est coché. Cliquez sur l’un d’eux pour y passer immédiatement. Curve ne demande pas de confirmation : enregistrez les modifications que vous voulez garder avant de changer. Ils sont aussi listés dans le menu de Curve.

Quand Curve est l’app active, par exemple avec une fenêtre de plug-in au premier plan, le nom du preset chargé figure dans la barre des menus de macOS, juste après Curve. Cliquez dessus et choisissez Show Presets pour ouvrir ce qu’ouvre l’icône de la barre des menus, le panneau ou son menu, où vous pouvez changer, ou Show Editor. Un preset pas encore enregistré apparaît sous le nom Untitled. La fenêtre [Transport](tools-and-playback.md#transport) affiche aussi le nom, ce qui est pratique dans une disposition de scène. Tant que le preset comporte un nœud Master, les deux affichent aussi le nom du preset de master, après un point.

Vous pouvez aussi changer de preset [au clavier](keyboard-shortcuts.md) ou [depuis un contrôleur MIDI](midi-control.md). Pour charger directement un fichier de preset, faites-le glisser sur la fenêtre de l’éditeur.

## Commencer un nouveau preset

Pour repartir de zéro, cliquez sur l’icône de menu en haut à gauche de la fenêtre de l’éditeur et sélectionnez New Preset, ou appuyez sur ⌘N dans l’éditeur. Choisissez avec quoi commence le nouveau preset :

- **Blank** : Audio Input, Interface Loopback (In) et Audio Output, qui ne sont pas connectés : il n’y a donc aucun son tant que vous ne les connectez pas.
- **Blank, with Master** : la même chose, avec un nœud Master à la place d’Audio Output, pour un preset qui envoie au [master](master.md). Ce choix est déjà sélectionné si c’est le cas du preset actuel.
- **System Sound with EQ** : Interface Loopback (In) vers Audio Output à travers un Parametric EQ, pour corriger ce que joue votre Mac selon votre casque ou votre pièce. Le son de votre Mac passe par Curve dès la création, et la fenêtre de l’EQ s’ouvre pour que vous le régliez. Voir [EQ et correction pour casque](eq-and-autoeq.md).

Tous les nœuds du graphe actuel sont remplacés. Sauf s’il ne contient que les nœuds avec lesquels commence un nouveau preset, Curve vous avertit, car les réglages modifiés dans la fenêtre d’un plug-in ne sont pas suivis comme des modifications. Sélectionnez Save As Preset... pour enregistrer d’abord la configuration actuelle, ou Discard and Create.

## Scènes

Si plusieurs presets ont des parties en commun, vous pouvez en faire des scènes. Par exemple, un rig de guitare pourrait avoir des scènes pour les sons clean, crunch et lead d’un morceau, avec le même ampli et les mêmes pédales, mais activées ou réglées différemment. Ou les scènes d’un set live pourraient partager une guitare, un piano et un synthé, avec un instrument différent qui joue dans chacune. Les scènes partagent leurs plug-ins et leurs connexions : il suffit de faire une modification une fois pour toutes les mettre à jour. Chaque scène reste dans le menu de Curve comme n’importe quel autre preset, et vous y passez de la même façon.

Pour avoir les mêmes plug-ins avec des presets qui n’ont rien d’autre en commun, utilisez plutôt [le master](master.md). Ce qu’il contient reste en place quel que soit le preset choisi, et il a ses propres presets, que vous choisissez séparément. Il convient à une correction pour casque ou enceintes, à un enregistreur, ou à un piano que vous voulez sous la main à côté de n’importe quel preset. Vous pouvez utiliser les deux : des scènes pour les parties d’un rig qui changent ensemble, et le master pour ce qui reste pareil.

Les scènes qui partagent entre elles sont marquées de la même couleur dans le panneau de la barre des menus, le menu de Curve et la fenêtre Save Preset.

Passer à une autre scène est rapide : Curve ne recharge pas ses plug-ins, mais règle chacun comme la scène l’a, y compris les réglages partagés modifiés depuis le chargement, de sorte que vous retrouvez la scène telle qu’enregistrée. Si vous avez ajouté ou supprimé des nœuds ou des connexions depuis l’enregistrement, ou si un plug-in manque, la scène est chargée entièrement.

Ce que chaque scène conserve pour elle-même :

- Son tempo et sa signature rythmique. Voir [Tempo et transport](editor.md).
- Si chaque nœud est contourné ou coupé. Un nœud contourné laisse passer son entrée telle quelle. Un nœud coupé ne laisse rien passer : il coupe le chemin sur lequel il se trouve. Voir [Couper le son d’un nœud](editor.md).
- Les réglages des nœuds réglés sur Vary by Scene. Cliquez sur un nœud avec le bouton droit et sélectionnez Vary by Scene : il affiche un petit badge de cartes empilées.
- Sa disposition des fenêtres : les fenêtres de plug-ins qui s’ouvrent avec elle, leur position, si chacune reste au premier plan et le recadrage de chacune. Un nœud ajouté à une scène ne s’ouvre pas avec les autres. Voir [Fenêtres des plug-ins](editor.md).
- Si ses fenêtres de plug-ins sont verrouillées.

Tout le reste est partagé : les autres nœuds et leurs réglages, les connexions, le routage des canaux et les assignations MIDI. Si vous modifiez un nœud partagé dans n’importe quelle scène et l’enregistrez, toutes les scènes reçoivent la modification. Un nœud réglé sur Vary by Scene partage toujours ses canaux et ses connexions.

Pour créer une scène :

1. Chargez le preset dont la nouvelle scène doit partir.
2. Pour chaque plug-in qui doit être réglé différemment dans la nouvelle scène, cliquez dessus avec le bouton droit et sélectionnez Vary by Scene.
3. Faites les modifications pour la nouvelle scène. Pour écarter un chemin, coupez le son d’un nœud de ce chemin.
4. Sélectionnez Save As Preset..., saisissez un nouveau nom, choisissez l’option Scene et cliquez sur Save.

![La fenêtre Save Preset, enregistrant une nouvelle scène d’un rig de guitare](images/save-preset@2x.png)

Avant l’enregistrement, la fenêtre Save Preset indique quelles autres scènes l’enregistrement met à jour et nomme les nœuds partagés dont les réglages y changeront. Si une modification ne concerne que cette scène, annulez, cliquez sur le nœud avec le bouton droit, sélectionnez Vary by Scene, puis enregistrez de nouveau. Chaque scène garde alors ses propres réglages pour ce nœud. Elle reste une scène, et les scènes partagent toujours tout le reste.

Pour modifier une scène, chargez-la, faites vos modifications, puis enregistrez-la sous le même nom. Enregistrer par-dessus une autre scène avec laquelle elle partage remplace cette scène, qui reste une scène. Un nœud que vous ajoutez apparaît aussi dans les autres scènes, contourné, pour qu’elles sonnent de la même façon jusqu’à ce que vous l’y activiez. Un nœud contourné laisse tout de même passer son entrée : pour qu’un nouveau chemin reste silencieux dans les autres scènes, coupez-y le son de l’un de ses nœuds.

Pour qu’une scène cesse de partager avec les autres, cliquez dessus avec le bouton droit dans la fenêtre Save Preset et sélectionnez Convert to Standalone Preset. Elle conserve ses réglages actuels.

## Touches et numéros de programme

Chaque preset a une touche qui le sélectionne lorsque le panneau ou le menu de Curve est ouvert, et un numéro de programme MIDI. Par défaut, ils suivent l’ordre des presets et changent donc lorsque vous ajoutez ou renommez des presets. Pour fixer la touche d’un preset, cliquez dessus avec le bouton droit dans le panneau de la barre des menus ou dans la fenêtre Save Preset et sélectionnez Key. Pour fixer son numéro de programme, sélectionnez Settings > Preferences..., puis l’onglet MIDI, et cliquez sur Program Numbers.... Voir [Raccourcis clavier](keyboard-shortcuts.md) et [Contrôle MIDI](midi-control.md). Vous pouvez aussi attribuer des touches aux presets dans Settings > Preferences..., onglet Keyboard : cliquez sur Keys... à côté de Preset Keys.

## Renommer ou supprimer un preset

Dans la fenêtre Save Preset, cliquez avec le bouton droit sur un preset pour le renommer, le placer dans la Corbeille ou l’afficher dans le Finder. La touche et le numéro de programme d’un preset le suivent lorsque vous le renommez.

Les presets sont des fichiers `.filtergraph` situés dans `~/Library/Application Support/Curve/Presets/`, vous pouvez donc aussi les gérer dans le Finder.

## Partager un preset

Dans la fenêtre Save Preset, faites un clic droit sur le preset pour l’afficher dans le Finder. Ce fichier est le preset complet : vous pouvez l’envoyer à quelqu’un ou le publier sur le [Curve Forum](https://tomderham.github.io/curve/forum/). Pour utiliser celui de quelqu’un d’autre, placez-le dans `~/Library/Application Support/Curve/Presets/`. Baissez le volume avant de le charger, car il a été conçu pour un autre équipement.

Un preset ne contient ni les plug-ins d’autres éditeurs, ni les fichiers qu’il utilise, comme les réponses impulsionnelles, les modèles NAM, les partitions et les pistes d’accompagnement. Précisez ceux dont il a besoin. La personne qui l’utilise doit installer les plug-ins et choisir à nouveau les fichiers dans les plug-ins qui s’en servent.
