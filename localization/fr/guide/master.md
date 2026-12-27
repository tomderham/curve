# Le master

Le master est un second graphe qui s’exécute après votre preset. Il a ses propres presets, que vous choisissez indépendamment de vos presets. Utilisez-le pour tout ce que vous voulez garder en changeant de preset, ou changer sans changer de preset, au lieu de l’ajouter à chaque preset. Par exemple :

- **Correction pour casque ou enceintes, ou limiteur :** ayez un preset de master pour votre casque et un autre pour vos enceintes de studio, et choisissez l’un ou l’autre avec vos presets de guitare, de piano ou de piste d’accompagnement.
- **Outils que vous voulez toujours sous la main :** un Audio Recorder qui enregistre tout ce que vous jouez, ou un Meter.
- **Un instrument à côté de votre preset :** un preset de master contenant un piano vous permet de jouer du piano un moment sans toucher au preset qui contient votre rig de guitare.
- **Le son de votre Mac :** un nœud [Interface Loopback (In)](loopback.md) dans le master fait entrer ce que jouent les autres apps, quel que soit le preset utilisé.

Associez n’importe quel preset à n’importe quel preset de master. Passer d’un preset à l’autre, lorsqu’ils envoient au master, ne recharge pas ses plug-ins, et il continue de jouer pendant le changement.

## Fonctionnement

- Un preset envoie au master via un nœud **Master**. Connectez-y tout ce que le master doit traiter, comme vous le feriez avec Audio Output.
- Dans le master, le nœud **From Preset** restitue ce que le preset a envoyé. Un nouveau preset de master commence avec From Preset connecté à Audio Output.
- Le master envoie à votre interface via son propre Audio Output : c’est donc lui qui décide quelles sorties reçoivent quelle correction. Par exemple, il peut prendre un mixage stéréo du preset et l’envoyer à votre casque sur les sorties 1–2 avec un EQ, et à vos enceintes sur les sorties 3–4 avec un autre.
- Un preset sans nœud Master n’utilise pas du tout le master : il sonne exactement comme avant, et le master ne consomme aucune puissance de calcul.
- Un preset peut aussi envoyer directement à Audio Output, en plus du nœud Master. Par exemple, une piste de clic peut aller directement vers une sortie de retour, sans la correction du master. Curve la retarde de la latence du master, pour que les deux restent synchronisés.

## Envoyer un preset au master

1. Dans l’éditeur, cliquez avec le bouton droit sur le graphe et sélectionnez Master. Un preset peut en avoir un.
2. Connectez ce que vous voulez envoyer. C’est généralement ce qui était connecté à Audio Output.
3. Enregistrez le preset.

Pour modifier un preset déjà connecté à Audio Output, cliquez avec le bouton droit sur Audio Output et sélectionnez Send to Master Instead. Master prend sa place, avec ses connexions. Les connexions aux sorties que le bus du master n’a pas restent sur Audio Output. Send to Audio Output Instead, dans le menu du nœud Master, fait l’inverse.

Le nœud Master indique quel preset de master est chargé, par exemple Master: Headphones.

![Un rig de guitare dans l’éditeur, envoyé au master par son nœud Master](images/editor@2x.png)

## Modifier le master

Double-cliquez sur le nœud Master, ou cliquez dessus avec le bouton droit et sélectionnez Show Master. L’éditeur affiche alors le graphe du master au lieu de celui du preset, avec Master et le nom du preset de master en haut. Ajoutez des plug-ins et connectez-les comme dans un preset. Pour ajouter une correction de casque, cliquez avec le bouton droit sur le graphe et sélectionnez Parametric EQ (import from AutoEQ...). Voir [EQ et correction pour casque](eq-and-autoeq.md).

Pour revenir au preset, cliquez sur Preset en haut à gauche, ou appuyez sur Échap.

Si le preset actuel n’a pas de nœud Master, vous pouvez quand même modifier le master, mais vous ne l’entendrez pas. Le menu du master le signale.

## Presets de master

Dans l’éditeur du master, cliquez sur l’icône de menu en haut à gauche pour :

- **New Master Preset** : repart de From Preset connecté à Audio Output.
- **Save** et **Save Master Preset As...** : les presets de master sont enregistrés dans un dossier Master à l’intérieur de votre dossier de presets, à part de vos presets. Save As ouvre la fenêtre Save Master Preset, qui liste vos presets de master. Cliquez sur l’un d’eux avec le bouton droit pour le renommer ou le placer dans la Corbeille. Dans l’éditeur du master, ⌘S enregistre, ⇧⌘S enregistre sous, et ⌘N commence un nouveau preset de master.
- **Master Presets** : vos presets de master. Sélectionnez-en un pour y basculer. Le master s’atténue puis revient autour du changement. Sélectionnez à nouveau le preset actuel pour le retrouver tel qu’il a été enregistré, en abandonnant vos modifications.
- **Show Master Presets in Finder**.
- **Bus from Presets** : le nombre de canaux du nœud Master et de From Preset. Il est le même pour tous les presets, stéréo par défaut. Le modifier supprime les connexions aux canaux qui n’existent plus.

Curve retient le dernier preset de master choisi et le charge quand il est nécessaire. Quand vous passez à un preset sans nœud Master, les plug-ins du master sont déchargés, pour qu’un master lourd, par exemple avec un instrument, n’occupe pas de mémoire quand rien ne passe par lui. Les modifications non enregistrées du master sont alors perdues, comme celles d’un preset quand vous passez à un autre. Passer d’un preset à un autre qui ont tous deux un nœud Master garde le master tel quel.

## Changer de preset de master

Tant que le preset actuel comporte un nœud Master, le [panneau de la barre des menus](menu-bar-panel.md) affiche une colonne Master à côté de vos presets. Cliquez sur un preset de master pour y basculer. La colonne n’est pas affichée pour un preset sans nœud Master.

Vous pouvez aussi parcourir les presets de master depuis un contrôleur MIDI. Voir [Contrôle MIDI](midi-control.md).

## À savoir

- Le master suit le tempo et le transport du preset. Il n’a pas les siens.
- Le MIDI de vos contrôleurs atteint l’entrée MIDI du master comme celle du preset.
- MIDI Learn fonctionne aussi avec les nœuds du master, par exemple pour assigner un potentiomètre au gain de la correction de vos enceintes. Ces assignations sont enregistrées avec le preset de master : elles fonctionnent donc avec tous les presets qui envoient au master, et MIDI Mappings... les affiche sous un titre Master. Une commande assignée à la fois dans le preset et dans le master modifie les deux. Le tempo, Tap et Start/Stop appartiennent au preset, même si vous cliquez dessus dans une fenêtre Transport du master.
- Show/Hide Plug-in Windows et Restore Window Layout, dans la barre des menus, agissent sur les fenêtres du preset, pas sur celles du master.
- Le master a sa propre disposition des fenêtres : ouvrez ses fenêtres de plug-ins, puis choisissez Save Window Layout dans l’éditeur du master. Ses fenêtres s’ouvrent quand vous choisissez le preset de master, et quand vous passez d’un preset sans nœud Master à un preset qui en a un. Elles se ferment quand vous passez à un preset sans nœud Master.
- Les fenêtres de plug-ins du master ont leur propre verrou, enregistré avec le preset de master : cliquez sur le cadenas dans l’éditeur du master. Verrouillées, elles ont leur propre arrière-plan, et la partie de l’écran qu’elles occupent leur est réservée : les fenêtres du preset s’alignent sur son bord, et les nouvelles fenêtres et Arrange Plug-in Windows utilisent l’espace à côté, s’il y a la place. Les dispositions de fenêtres déjà enregistrées restent où elles sont.
- Un preset de master n’a pas de nœud Audio Input : faites entrer ce son par le preset.
- Un preset de master peut avoir un nœud [Interface Loopback (In)](loopback.md), depuis Audio I/O dans le menu contextuel. Par exemple, il peut envoyer ce que joue votre Mac directement à la correction de vos enceintes, et vous pouvez utiliser des presets pour les instruments. Il ne fonctionne que tant que le preset comporte un nœud Master : avec les autres presets, le son de votre Mac va directement à l’interface, sans la correction, sauf si le preset a son propre nœud Interface Loopback (In) connecté. Si le preset a lui aussi un nœud Interface Loopback (In) connecté, on entend les deux, et le son est donc doublé s’ils atteignent les mêmes sorties.
- Les presets de master n’ont pas de scènes.
- Les modifications non enregistrées du master sont conservées quand Curve quitte, et sauvegardées, avec celles du preset (voir [Référence des réglages](settings.md)). Charger un autre preset de master les abandonne.
