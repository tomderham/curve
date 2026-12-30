# Contrôle MIDI

Un contrôleur ou un clavier MIDI peut jouer des plug-ins d’instrument, modifier des paramètres de plug-ins, contourner des nœuds ou en couper le son, et changer de preset. Activez-le sous les entrées MIDI dans [Audio Settings](audio-settings.md).

## Choisir comment contrôler un plug-in

Il existe deux façons de contrôler un plug-in depuis votre contrôleur :

- **Connecter le MIDI au plug-in.** Un nœud MIDI Input envoie le MIDI directement à la broche d’entrée ambre du plug-in, et le plug-in décide quoi en faire. Utilisez cette méthode pour jouer d’un instrument et pour profiter de toute assignation MIDI intégrée au plug-in.
- **Utiliser MIDI Learn de Curve.** Curve lit lui-même le contrôleur, puis modifie pour vous les paramètres, le contournement ou la coupure du son du plug-in. Cela ne nécessite ni nœud MIDI Input ni connexion. Utilisez cette méthode pour les plug-ins sans broche d’entrée ambre, et pour le contournement et la coupure du son.

MIDI Learn n’atteint que les paramètres qu’un plug-in met à la disposition de son hôte. Certains plug-ins, surtout les gros instruments, ne rendent disponible qu’une partie de leurs commandes. Si le déplacement d’une commande dans la fenêtre du plug-in pendant MIDI Learn n’a aucun effet, Curve ne peut pas assigner cette commande.

Si un plug-in possède une broche d’entrée ambre et sa propre fonction MIDI Learn, c’est souvent le choix le plus simple, car elle atteint généralement toutes les commandes. Connectez un nœud MIDI Input au plug-in, puis configurez l’assignation dans la fenêtre du plug-in. Son manuel explique comment faire.

Utilisez une seule méthode pour chaque bouton ou potentiomètre. Une commande assignée avec MIDI Learn de Curve n’atteint pas les plug-ins par le nœud MIDI Input : le plug-in n’y réagira donc pas.

## Jouer d’un plug-in d’instrument

1. Cliquez avec le bouton droit sur l’arrière-plan de l’éditeur et ajoutez votre plug-in d’instrument.
2. Cliquez avec le bouton droit sur l’arrière-plan de l’éditeur et sélectionnez MIDI I/O > MIDI Input.
3. Faites glisser la broche ambre du nœud MIDI Input vers la broche ambre en haut de l’instrument. Les broches et connexions MIDI sont de couleur ambre, et les broches et connexions audio sont grises.
4. Faites glisser les broches de sortie grises de l’instrument vers le nœud Audio Output.
5. Sélectionnez Save As Preset... pour conserver la configuration.

Les plug-ins d’effet qui réagissent au MIDI se connectent de la même manière. Pour envoyer du MIDI d’un plug-in vers un appareil externe, activez l’appareil comme sortie MIDI dans Audio Settings, puis connectez la broche de sortie ambre du plug-in à un nœud MIDI Output.

## Assigner une commande avec MIDI Learn

1. Cliquez sur l’icône de menu en haut à gauche de l’éditeur et sélectionnez MIDI Learn. L’éditeur reçoit une bordure en surbrillance, et la barre d’état vous guide.
2. Choisissez ce que vous voulez contrôler :
   - Pour un paramètre de plug-in, ouvrez la fenêtre du plug-in et déplacez la commande. Sur les plug-ins de Curve, comme le Looper, cliquez sur le bouton.
   - Pour le contournement d’un nœud, cliquez sur son bouton d’alimentation.
   - Pour couper le son d’un nœud, cliquez dessus avec le bouton droit et sélectionnez Mute.
   - Pour le tempo, Tap ou Start/Stop, cliquez dessus dans la barre supérieure de l’éditeur, ou dans la fenêtre de l’outil Transport.
3. Déplacez un potentiomètre, un fader ou un bouton de votre contrôleur. L’assignation est faite immédiatement, et vous pouvez continuer à assigner d’autres commandes.
4. Appuyez sur Échap, ou sélectionnez de nouveau MIDI Learn, pour terminer.

Les assignations sont enregistrées avec le preset : utilisez donc Save As Preset... pour les conserver.

Les nœuds du master s’assignent de la même façon, et ces assignations sont enregistrées avec le preset de master. Voir [Le master](master.md).

## Supprimer une assignation

- Pour supprimer l’assignation du paramètre, du contournement ou de la coupure du son sélectionné, appuyez sur Delete pendant MIDI Learn.
- Pour supprimer toutes les assignations d’un nœud, cliquez dessus avec le bouton droit et sélectionnez Clear MIDI Mappings.
- Pour attribuer une commande à une autre cible, supprimez son ancienne assignation, car l’assigner de nouveau ajoute une cible.

## Comportement des commandes assignées

- Les potentiomètres et les faders (CC) couvrent toute la plage d’un paramètre. Vous pouvez la restreindre dans MIDI Mappings... (voir ci-dessous).
- Les notes et les changements de programme basculent la cible.
- Pour le contournement et la coupure du son, et pour les paramètres marche/arrêt comme Record, Curve détermine si un bouton CC est momentané, chaque pression basculant l’état, ou à verrouillage, l’état suivant celui du bouton.
- Une commande peut piloter plusieurs cibles : assignez-la de nouveau avec MIDI Learn pour en ajouter une. Une commande à plusieurs cibles ne modifie pas les paramètres des nœuds coupés : dans les [scènes](presets.md), un même potentiomètre peut ainsi piloter l’instrument qu’utilise la scène.
- Un potentiomètre ou un fader assigné au tempo couvre de 40 à 240 BPM, plage que vous pouvez restreindre dans MIDI Mappings.... Un bouton sur Tap tape le tempo, et un bouton sur Start/Stop démarre et arrête le transport.

Les nœuds comportant des assignations affichent une petite icône de prise MIDI. Survolez le nœud pour voir ses assignations dans la barre d’état.

Les messages MIDI assignés ne sont pas transmis aux plug-ins par le nœud MIDI Input. Tous les autres messages MIDI le sont.

## Ajuster une assignation

Cliquez sur l’icône de menu en haut à gauche de la fenêtre de l’éditeur et sélectionnez MIDI Mappings... pour voir les assignations du preset chargé et celles du master. La fenêtre peut rester ouverte pendant que vous utilisez MIDI Learn ou changez de preset. Pour chaque assignation, vous pouvez régler :

- **Mode :** Range, où un potentiomètre ou un fader règle la valeur ; Toggle, où chaque pression bascule entre deux valeurs ; ou Follow, où la cible suit un bouton et est activée tant qu’il est maintenu ou verrouillé.
- **Input :** les valeurs qu'un bouton, un fader ou une pédale envoie d'un bout à l'autre de sa course, 0–127 sauf si vous les changez. Si une pédale d'expression n'atteint pas 0 ou 127, de sorte que le paramètre n'arrive jamais tout à fait à From ou To, cliquez sur Learn, déplacez la pédale d'un bout à l'autre puis cliquez sur Done. Ou tapez les deux valeurs, par exemple 5–120. Input ne concerne que le mode Range.
- **From et To :** les valeurs entre lesquelles se déplace un potentiomètre ou un fader. Une plage plus étroite donne des pas plus fins, par exemple de -20 dB à +6 dB sur un nœud Gain. Pour Toggle et Follow, ce sont les valeurs d’arrêt et de marche. Saisissez une valeur dans l’unité du paramètre, ou un pourcentage comme 25%.
- **Invert :** inverse la commande.

Les assignations de contournement et de coupure du son n’ont pas de From ni de To. Cliquez sur × pour supprimer une assignation. Les assignations sont enregistrées avec le preset : utilisez Save As Preset... pour conserver vos modifications.

## Changer de preset depuis un contrôleur

Sélectionnez Settings > Preferences..., puis l’onglet MIDI. Ces réglages s’appliquent à tous les presets :

- **Program Change Selects Preset :** désactivé par défaut. Les changements de programme sélectionnent les presets par ordre alphabétique : le programme 1 charge le premier preset, 2 le deuxième, et ainsi de suite. Les numéros sont ceux qu’affichent la plupart des contrôleurs, à partir de 1. Le MIDI lui-même envoie un de moins : un contrôleur qui affiche de 0 à 127 sélectionne donc le premier preset avec 0.
- **Program Numbers... :** donne à un preset son propre numéro, qui ne change pas lorsque des presets sont ajoutés ou renommés. Les autres presets prennent les numéros restants.
- **Next Preset Control** et **Previous Preset Control :** cliquez sur MIDI Learn... à côté de l’un d’eux, puis appuyez sur le bouton de votre contrôleur que vous souhaitez utiliser. Ils parcourent les presets dans l’ordre du [panneau de la barre des menus](menu-bar-panel.md), chaque groupe de scènes étant réuni.
- **Clear Preset Controls :** supprime ces deux assignations de boutons.

Si le preset chargé ou le master assigne lui-même cette commande, c’est cette assignation qui est utilisée. Les presets ne changent pas par MIDI tant qu’une fenêtre comme Save As Preset... ou Audio Settings est ouverte.

## Commandes globales

Sous Plug-in Windows, Output et Master dans le même onglet, vous pouvez assigner des boutons qui fonctionnent dans tous les presets :

- **Show/Hide Windows :** affiche ou masque ensemble les fenêtres de plug-ins du preset. Voir [Fenêtres des plug-ins](editor.md).
- **Restore Layout :** remet les fenêtres de plug-ins du preset comme le prévoit sa disposition des fenêtres.
- **Mono**, **Dim** et **Mute Output :** les commutateurs de sortie du [panneau de la barre des menus](menu-bar-panel.md).
- **Next Master** et **Previous Master :** passent au [preset de master](master.md) suivant ou précédent.

Cliquez sur MIDI Learn... à côté de l’un d’eux, puis appuyez sur le bouton de votre contrôleur. Chaque pression l’active ou le désactive, ou, pour Next Master et Previous Master, change de preset de master. Cliquez sur Clear pour supprimer l’assignation.

## Commandes des plug-ins de Curve

| Plug-in | Commandes |
|---|---|
| Gain | Gain et coupure du son |
| Volume | Mode, Curve, Restart, Position, Min Volume, Rise et Sensitivity |
| Pan | Pan |
| Clipper | Plafond (Ceiling) |
| Tuner | Mute, Reference et Tone |
| Chords | Delay, Capo et Spelling |
| Harmony Ideas | Genre, Ideas, Section, Level, After My Loop, Mute Input, Chords, Bass et Drums |
| Stereo Utility | Mode et largeur |
| Widener | Modèle, ses boutons et ses potentiomètres |
| Headphone Crossfeed | Modèle, Amount et Angle |
| Headphone Speaker Emulation | Modèle, Finish, Monitors, Console, Hold Level et ses potentiomètres |
| A/B Switch | Select |
| Audio Recorder | Démarrage et arrêt de l’enregistrement, et Auto (démarrage au son) |
| Looper | Loop, Stop/Play, Undo/Redo, Clear, Play Once, Loop Volume, Older Layers, Reverse et Half Speed |
| Player | Play/Pause, Stop, Next Track, Previous et Level |
| Loop Player | Play/Pause, Stop/Play, Play Slot 1–8, Next Slot, Previous Slot, Launch, Pitch, Speed, Sync, Time et Level |
| Metronome | Volume, Accent et Clicks |
| Music Remote | Play/Pause, Next Track, Previous Track et Volume |
| Score Viewer | Next Page et Previous Page |
| IR Loader | Next IR et Previous IR, et ses boutons |
| NAM Loader | Next Model et Previous Model, Output Mode et ses boutons |
| Les autres effets, comme Compressor, Drive, Phaser et Reverb | Le modèle, s’il y en a plusieurs, leurs boutons et leurs potentiomètres |

Invert Phase, Mid/Side Encoder et Mid/Side Decoder n’ont aucun réglage : assignez plutôt leur contournement. Sample Delay n’est pas assignable.
