# Réglages audio et appareils

Sélectionnez Settings > Audio Settings... pour choisir vos appareils audio et MIDI.

## Choisir les interfaces et les canaux

Sélectionnez une interface de sortie, ainsi qu’une interface d’entrée si votre preset en utilise une. Activez ensuite les canaux souhaités. Ils apparaissent sous forme de broches grises sur les nœuds Audio Input et Audio Output.

Si vous utilisez le [nœud Interface Loopback (In)](loopback.md) de Curve, vous n’avez pas besoin d’interface d’entrée.

Curve n’ouvre l’interface d’entrée que tant que quelque chose est connecté à un nœud Audio Input dans votre preset. Le son peut s’interrompre brièvement à l’ouverture de l’entrée, puis à sa fermeture, quelques secondes après que vous l’avez déconnectée. L’entrée ne s’ouvre pas et ne se ferme pas pendant un enregistrement.

Curve mémorise la fréquence d’échantillonnage, la taille de la mémoire tampon et les canaux de sortie activés de chaque interface de sortie, et les rétablit lorsque vous revenez à cette interface.

Les connexions d’un preset vers des canaux que l’interface ne possède pas, ou que vous avez désactivés, sont conservées et restent silencieuses jusqu’à ce que ces canaux soient de nouveau disponibles. Désactiver toutes les entrées, par exemple, rend silencieux ce qu’alimentait le nœud Audio Input, et les réactiver le rétablit.

## Suivre la sortie de macOS

Activez **Use output interface selected in macOS** pour laisser macOS choisir la sortie de Curve. Lorsque vous choisissez une sortie dans Réglages Système, le Centre de contrôle ou la barre des menus, Curve y déplace son traitement en une seconde environ. Si votre preset utilise le loopback, le son des autres apps est coupé jusqu’à la fin du changement. Si cette interface est déconnectée, Curve passe à la sortie que macOS utilise ensuite. Le menu Output de Curve est grisé tant que cette option est activée.

Les connexions de votre preset vers des sorties que la nouvelle interface ne possède pas sont conservées, mais restent silencieuses jusqu’à ce que vous reveniez à une interface qui les possède. Une correction prévue pour une interface, comme l’EQ d’un casque précis, s’applique à toute sortie vers laquelle macOS bascule.

Lorsque cette option est activée, sélectionnez **Default Presets for each output interface...** pour choisir un preset pour chaque interface. Lorsque macOS bascule vers une interface, Curve charge son preset par défaut. Les interfaces réglées sur None conservent le preset chargé. Activez **Also load at launch** pour que Curve charge au démarrage le preset par défaut de l’interface utilisée par macOS, au lieu du dernier preset utilisé. Si un preset par défaut est introuvable, Curve conserve le preset actuel et l’indique dans la barre d’état de l’éditeur.

## Garder macOS sur l’interface de Curve

**Force macOS system output to this interface** est activé par défaut. Cette option maintient la sortie système de macOS sur l’interface de sortie de Curve, afin que le [nœud Interface Loopback (In)](loopback.md) reçoive tout l’audio du système. Désactivez-la si vous voulez choisir vous-même la sortie système. Elle est grisée tant que Use output interface selected in macOS est activé, car la sortie de macOS est alors toujours celle de Curve.

Sélectionnez **Apps Excluded from Loopback...** pour choisir des apps dont le son va directement à l’interface de sortie au lieu de passer par le loopback. Voir [Loopback et audio du système](loopback.md).

## Fréquence d’échantillonnage et taille de la mémoire tampon

C’est ici que vous sélectionnez la fréquence d’échantillonnage et la taille de la mémoire tampon. Une mémoire tampon plus petite réduit la latence, mais sollicite davantage votre Mac et peut provoquer des coupures.

**Always enforce sample rate** est désactivé par défaut. Lorsque cette option est désactivée, Curve s’adapte si l’interface audio ou une autre app modifie la fréquence d’échantillonnage du matériel. Lorsqu’elle est activée, Curve rétablit la fréquence que vous avez choisie.

## Appareils MIDI

Activez les entrées et la sortie MIDI que vous souhaitez utiliser. Utilisez un nœud MIDI Input ou MIDI Output pour les connecter aux plug-ins. Un contrôleur utilisé pour le [contrôle MIDI](midi-control.md) doit être activé ici.

## Lorsque les appareils changent

Curve gère pour vous les changements d’appareils courants :

- Il reste sur l’interface que vous avez sélectionnée, sauf si Use output interface selected in macOS est activé. Si cette interface est déconnectée, Curve devient silencieux au lieu de basculer vers une autre sortie, comme les haut-parleurs de votre Mac.
- Il se reconnecte et rétablit l’audio lorsque l’interface revient.
- Il relance l’audio lorsque votre Mac sort de veille.

## AirPods et bascule automatique

Les AirPods peuvent basculer automatiquement entre votre Mac et vos autres appareils pendant que Curve joue du son, à condition que rien ne soit connecté à un nœud Audio Input dans votre preset. macOS ne les bascule pas tant qu’une app a à la fois une entrée et une sortie audio ouvertes. Le nœud Interface Loopback (In) n’empêche pas la bascule.

Si votre preset utilise Audio Input avec un appareil virtuel comme BlackHole, les AirPods ne peuvent basculer que lorsque Curve a libéré l’interface. Pour le permettre, sélectionnez Settings > Preferences... et activez Release audio interface when idle.

Curve libère alors l’interface après 5 secondes de silence et la rouvre lorsqu’une autre app commence à l’utiliser. Tant qu’elle est libérée, le panneau de la barre des menus et la barre d’état de l’éditeur indiquent Released while idle. Cela ne se produit que si Curve peut se réveiller de façon fiable. L’interface n’est donc pas libérée dans les cas suivants :

- Un microphone physique ou une entrée ligne est connecté par le nœud Audio Input dans votre preset. Les appareils virtuels comme BlackHole ne posent pas de problème.
- Une autre app utilise l’appareil.
- Curve est occupé, par exemple par un enregistrement.
