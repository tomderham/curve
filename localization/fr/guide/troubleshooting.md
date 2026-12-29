# Dépannage

## Il n’y a aucun son, ou certains canaux sont muets

- Si la barre d’état en bas de l’éditeur affiche un message en orange, cliquez dessus. Il ouvre ce qui corrige le problème, par exemple la page de Réglages Système où vous autorisez Curve à utiliser le micro ou à enregistrer l’audio du système. Le panneau de la barre des menus affiche le même avertissement sous son en-tête.
- Vérifiez que les nœuds sont connectés jusqu’à Audio Output.
- Si le nœud Interface Loopback (In) se trouve dans un preset mais que vous ne l’utilisez pas, supprimez-le ou laissez ses broches non connectées. Voir [Loopback](loopback.md).
- Si vous avez débranché l’interface sélectionnée, Curve reste silencieux jusqu’à son retour, au lieu d’utiliser une autre sortie. Pour en utiliser une autre, sélectionnez-la dans Audio Settings.
- Si le son s’arrête avec un preset exigeant, attendez quelques secondes : lorsque macOS cesse de demander de l’audio à Curve, Curve redémarre l’interface et l’indique dans la barre d’état. Si cela se reproduit, contournez certains plug-ins ou choisissez un tampon plus grand dans Audio Settings.
- Vérifiez qu’aucun nœud n’est contourné ou coupé, et que les bons canaux sont activés dans [Audio Settings](audio-settings.md).

## Curve Help indique que le contenu n’est pas disponible

Curve Help ne s’ouvre que si Curve se trouve dans votre dossier Applications. Déplacez-le à cet endroit et réessayez.

## Je ne trouve plus Curve après l’avoir ouvert

Curve s’exécute dans la barre des menus et n’ouvre normalement aucune fenêtre. Cliquez sur son icône dans la barre des menus, puis sur Show Editor en bas du panneau. Par défaut, Curve n’apparaît dans le Dock que lorsque l’éditeur ou une fenêtre de plug-in est ouvert. Pour l’y garder, sélectionnez Settings > Preferences... et réglez Show Dock Icon sur Always.

## Un clic sur l’icône de Curve dans la barre des menus m’envoie sur un autre Space

Lorsque Show Dock Icon est réglé sur Never, Curve n’a pas de barre des menus propre : tant qu’il est l’app active, la barre des menus appartient encore à l’app utilisée juste avant. Un clic sur la barre des menus réactive cette app, et si l’option « Lors du changement d’application, activer un Space avec les fenêtres de l’application » est activée dans Réglages Système > Bureau et Dock, macOS passe sur le Space de cette app. Réglez Show Dock Icon sur While a Window Is Open ou Always dans Settings > Preferences....

## Mes modifications d’un preset ont disparu

Curve n’enregistre pas automatiquement les modifications dans le preset. Utilisez Save As Preset... et remplacez le preset existant. Curve conserve les modifications non enregistrées lorsqu’il quitte, mais charger un autre preset les abandonne. Voir [Presets](presets.md).

## Un plug-in est absent du menu

Sélectionnez Settings > Plug-in Manager et cliquez sur Scan for New Plug-ins. Voir [Prise en main](getting-started.md).

S’il apparaît en rouge en bas de la liste du Plug-in Manager, avec Scan failed comme catégorie, le plug-in a planté ou a mis plus de 30 secondes à se charger, et les recherches l’ignorent désormais. Cliquez dessus avec le bouton droit et sélectionnez Retry Scan, ou sélectionnez Remove from List pour le retirer. Pour réessayer tous les plug-ins en échec, cliquez sur More... et sélectionnez Retry Failed Plug-ins.

## Un plug-in n’a pas le bon nombre de broches

Cliquez avec le bouton droit sur son nœud et sélectionnez Configure Audio I/O.

## La fréquence d’échantillonnage change sans cesse

Une autre app modifie peut-être la fréquence d’échantillonnage du matériel. Pour que Curve la rétablisse, activez Always enforce sample rate dans [Audio Settings](audio-settings.md).

## La barre d’état indique Released while idle

Release audio interface when idle est activé, et Curve a libéré l’interface parce que rien n’était lu. Il la reprend dès que le son commence. Voir [Réglages audio et appareils](audio-settings.md).

## Un plug-in reste actif lorsqu’il est contourné

Certains plug-ins ont leur propre contournement, qu’utilise le bouton de contournement de leur nœud, mais ne l’appliquent pas. Le bouton indique alors le plug-in comme contourné alors qu’il continue de traiter le son. Cliquez avec le bouton droit sur le nœud et sélectionnez Use Curve's Bypass : Curve contourne alors lui-même le plug-in. Voir [Menu du nœud](editor.md).

## Le son craque avec un preset lourd

Cliquez avec le bouton droit sur l’arrière-plan de l’éditeur et sélectionnez Show Processing Load pour voir quels plug-ins prennent le plus. Vérifiez que Multi-Core Processing est réglé sur Automatic dans Preferences. Ce réglage répartit sur plusieurs cœurs les plug-ins de branches séparées, mais les plug-ins qui se suivent dans une chaîne passent toujours à tour de rôle sur un seul cœur : une longue chaîne de plug-ins lourds peut donc rester trop lourde. Une taille de mémoire tampon plus grande dans [Audio Settings](audio-settings.md) donne plus de temps à chaque plug-in, au prix de la latence. Voir [Voir ce que prend chaque nœud](editor.md).

## Un plug-in craque ou plante seulement avec Multi-Core Processing

Quelques plug-ins anciens ne fonctionnent pas quand deux copies d’eux tournent en même temps. Cliquez avec le bouton droit sur le nœud du plug-in et sélectionnez Exclude from Multi-Core Processing, qui garde toutes ses copies sur un seul cœur. Si cela ne suffit pas, réglez Multi-Core Processing sur Off dans Preferences.

## Je ne trouve pas l’origine de craquements, de coupures ou de latence

Dans Preferences, activez Record audio diagnostics for 24 hours, utilisez Curve jusqu’à ce que le problème survienne et notez l’heure. Cliquez sur Show Log in Finder pour voir le journal. Il indique chaque bloc que Curve n’a pas terminé à temps et les plug-ins qui ont pris le plus de temps, chaque fois que macOS a appelé Curve en retard, chaque fois que le [loopback](loopback.md) a manqué de données, la latence de l’interface et de chaque plug-in, et la répartition du travail entre les cœurs. Si rien n’est indiqué à cette heure, Curve suivait : vérifiez les plug-ins eux-mêmes, l’interface et ses câbles, ainsi que les autres apps.

Le journal reste sur votre Mac, sauf si vous l’envoyez à quelqu’un. Il contient les noms de vos appareils audio, de vos presets et de vos plug-ins, mais aucun son. Si vous signalez un problème, joignez le journal et précisez quand le problème est survenu.

## Un plug-in ne s’arrête pas avec Bypass Effects

Bypass Effects ne contourne que les effets. Les sources audio, comme les instruments, le Player et le Looper, ainsi que les Meters, continuent de fonctionner, car les contourner ne ferait que les rendre silencieux. Pour en arrêter un, utilisez son propre interrupteur.

## Les AirPods ne basculent pas automatiquement

Vérifiez si quelque chose est connecté à un nœud Audio Input dans votre preset. macOS ne bascule pas les AirPods tant que Curve a une entrée audio ouverte : déconnectez-la si vous n’en avez pas besoin. Pour entendre ce que joue votre Mac, utilisez plutôt le nœud Interface Loopback (In). Si vous avez besoin d’Audio Input avec un appareil virtuel comme BlackHole, sélectionnez Settings > Preferences... et activez Release audio interface when idle. Voir [Réglages audio et appareils](audio-settings.md).

## Les touches de volume ne changent pas le volume de Curve

- Vérifiez que Volume Keys, dans l’onglet Keyboard de Settings > Preferences..., n’est pas réglé sur Off.
- Si l’onglet Keyboard affiche Allow Accessibility Access..., cliquez dessus et activez Curve dans Accessibilité. Si Curve y est déjà activé, désactivez-le puis réactivez-le.
- Avec When macOS Can't Control the Interface's Volume, macOS garde les touches s’il peut régler le volume des canaux par lesquels Curve joue, ou si la sortie de macOS n’est pas l’interface de sortie de Curve. Activez Force macOS system output to this interface dans Audio Settings ou sélectionnez Always. Voir [Raccourcis clavier](keyboard-shortcuts.md).
- Avec Control Interface Loopback Volume, Curve ne prend les touches que tant que le preset a un nœud Interface Loopback (In) connecté. Voir [Loopback](loopback.md).

## Curve ne réagit pas à mon contrôleur MIDI

Vérifiez que le contrôleur est activé sous les entrées MIDI dans Audio Settings et que l’assignation a bien été enregistrée avec le preset. Voir [Contrôle MIDI](midi-control.md).

## Rien de tout cela ne vous aide

Posez votre question sur le [Curve Forum](https://tomderham.github.io/curve/forum/). Il se trouve aussi dans le menu Settings, sous Curve Forum. Indiquez ce qui s’est passé, vos versions de Curve et de macOS, ainsi que l’interface audio et les plug-ins que vous utilisez. Tout le monde peut lire le forum. Pour écrire, il faut un compte gratuit.
