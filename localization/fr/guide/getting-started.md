# Prise en main de Curve

Curve nécessite macOS Sonoma 14.2 ou version ultérieure, sur Apple silicon ou Intel.

## Installer Curve

1. Téléchargez Curve depuis la [dernière version](https://github.com/tomderham/curve/releases/latest/download/Curve_Installer.dmg).
2. Ouvrez l’image disque et faites glisser `Curve.app` sur le dossier Applications situé à côté.
3. Ouvrez Curve depuis votre dossier Applications. Si vous l’ouvrez depuis l’image disque, Curve propose de s’y déplacer : cliquez sur Move to Applications.

Curve s’exécute dans la barre des menus. La fenêtre de l’éditeur s’ouvre à la première utilisation. Ensuite, Curve démarre sans aucune fenêtre ouverte, et n’apparaît dans le Dock que lorsque l’éditeur ou une fenêtre de plug-in est ouvert.

Cliquez sur l’icône de Curve dans la barre des menus pour ouvrir le [panneau de la barre des menus](menu-bar-panel.md), où vous changez de preset et ouvrez l’éditeur. Le menu de Curve est l’icône de menu en haut à gauche de la fenêtre de l’éditeur. Les éléments de réglage, comme Audio Settings... et Preferences..., se trouvent dans son sous-menu Settings, ainsi que dans le menu en forme d’engrenage en haut à droite du panneau.

## Rechercher des plug-ins

Ignorez cette étape si vous souhaitez uniquement utiliser les plug-ins intégrés de macOS, comme AUNBandEQ, ou [les plug-ins de Curve](curve-plugins.md).

À sa première ouverture, Curve propose de scanner les plug-ins déjà présents sur votre Mac : cliquez sur Scan Now. Pour scanner plus tard, ou à nouveau :

1. Sélectionnez Settings > Plug-in Manager.
2. Cliquez sur Scan for New Plug-ins. Curve recherche les plug-ins AU, VST3 et LV2, en ignorant un format dont aucun plug-in n’est installé. Cela peut prendre un certain temps, et macOS peut vous demander d’autoriser Curve à accéder aux dossiers utilisés par les plug-ins.
3. Fermez la fenêtre.

More..., juste à côté, propose les autres options, comme vider la liste. Sous Plug-in Formats, décochez un format que vous n’utilisez pas, par exemple VST3 si vous n’utilisez que des plug-ins AU : ses plug-ins sont retirés de la liste et les recherches l’ignorent. Les presets qui en utilisent un le chargent toujours, et les AU intégrés de macOS sont toujours conservés. Cochez-le de nouveau pour le rechercher.

Lorsque des plug-ins sont installés, mis à jour ou supprimés, même pendant que Curve est ouvert, Curve demande s’il faut mettre à jour la liste, pour qu’elle ne devienne pas obsolète. Cliquez sur Update List pour ne rechercher que ceux qui ont changé. Si l’un d’eux est un plug-in que vous avez utilisé depuis l’ouverture de Curve, Curve propose ensuite de redémarrer, car macOS continue d’exécuter la version chargée en premier jusqu’à ce que Curve quitte. Pour ne plus être sollicité, décochez Ask When Plug-ins Change dans More....

## Choisir vos appareils audio

1. Sélectionnez Settings > Audio Settings...
2. Sélectionnez l’interface de sortie et, sauf si vous utilisez le [loopback](loopback.md), l’interface d’entrée. Tant qu’il n’y a pas d’interface de sortie, la barre d’état en bas de l’éditeur indique No audio interface : cliquez dessus pour ouvrir Audio Settings.
3. Sélectionnez les canaux souhaités, ainsi que la fréquence d’échantillonnage et la taille de la mémoire tampon.
4. Si vous utilisez le MIDI, sélectionnez vos interfaces MIDI.
5. Fermez la fenêtre.

## Créer votre premier preset

Un preset est une chaîne de nœuds connectés dans l’éditeur. Si l’éditeur n’est pas ouvert, cliquez sur Show Editor en bas du panneau de la barre des menus.

1. Vous voyez les nœuds Audio Input, Interface Loopback (In) et Audio Output, avec des broches grises pour les canaux activés.
2. Cliquez avec le bouton droit sur l’arrière-plan de l’éditeur et sélectionnez un plug-in. Son nœud apparaît avec les entrées en haut et les sorties en bas. Ou cliquez sur le + en haut à gauche de l’éditeur et cherchez-en un.
3. Faites glisser une broche grise du nœud d’entrée vers une broche d’entrée du plug-in.
4. Faites glisser les broches de sortie du plug-in vers le nœud Audio Output.
5. Double-cliquez sur le nœud du plug-in pour ouvrir sa fenêtre et le régler.
6. Sélectionnez Save As Preset... dans le menu de Curve et donnez un nom au preset.

Un preset n’a besoin de rien d’autre. Si vous voulez la même correction pour casque ou enceintes, ou d’autres plug-ins, après chaque preset, vous pourrez plus tard relier vos presets à un nœud Master au lieu de les relier directement à Audio Output. Voir [Le master](master.md).

Si un preset n’utilise pas le nœud Interface Loopback (In), supprimez-le ou laissez au moins ses broches non connectées. Sinon, il peut couper votre audio.

Soyez prudent avec les routages inhabituels. Curve offre une certaine protection contre les boucles de rétroaction, mais une mauvaise configuration peut tout de même endommager votre matériel ou votre audition.

## Terminer la configuration

- À sa première ouverture, Curve demande s’il doit s’ouvrir à l’ouverture de session. Pour changer cela plus tard, sélectionnez Settings > Preferences... et activez ou désactivez Open at Login.
- La recherche automatique de mises à jour est activée par défaut. Pour la désactiver, sélectionnez Settings > Preferences... et désactivez Auto-Check for App Updates.

## Étapes suivantes

- [Le panneau de la barre des menus](menu-bar-panel.md)
- [Presets](presets.md)
- [Le master](master.md)
- [EQ et correction pour casque](eq-and-autoeq.md)
- [Loopback et audio du système](loopback.md)
