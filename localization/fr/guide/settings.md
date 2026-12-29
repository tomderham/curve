# Référence des réglages

Le menu Settings est l’engrenage en haut à droite du [panneau de la barre des menus](menu-bar-panel.md), ainsi que le sous-menu Settings du menu de Curve, en haut à gauche de l’éditeur.

| Élément | Fonction |
|---|---|
| Audio Settings... | Choisir les appareils audio et MIDI. Voir [Réglages audio et appareils](audio-settings.md). |
| Plug-in Manager | Rechercher et gérer les plug-ins. Voir [Prise en main](getting-started.md). |
| Preferences... | Ouvre la fenêtre Preferences (voir ci-dessous). |
| Restore Window Layout | Dans le menu du panneau. Remet les fenêtres de plug-ins du preset comme le prévoit sa disposition. Voir [Dispositions des fenêtres](editor.md). |
| Lock Plug-in Windows for This Preset | Dans le menu du panneau. Verrouille en place les fenêtres de plug-ins du preset. Voir [Fenêtres des plug-ins](editor.md). |
| Curve Help | Ouvre ce guide. |
| Curve Forum | Ouvre le Curve Forum dans votre navigateur, pour demander de l’aide, partager des presets et proposer des idées. |
| About Curve | Affiche la version et les informations de licence. |
| Quit Curve | Quitte Curve et arrête son traitement audio. |

## Préférences (Preferences)

La fenêtre Preferences comporte cinq onglets. Elle peut rester ouverte pendant que vous utilisez Curve.

### Général (General)

| Élément | Rôle | Par défaut |
|---|---|---|
| Open at Login | Lance Curve à l’ouverture de session. | |
| Prevent macOS from automatically sleeping | Empêche votre Mac de se mettre en veille par inactivité pendant que l’audio de Curve fonctionne. | Désactivé |
| Release audio interface when idle | Libère l’interface après 5 secondes de silence, afin que les AirPods puissent basculer automatiquement même si votre preset utilise une entrée audio virtuelle. Voir [Réglages audio](audio-settings.md). | Désactivé |
| Protect against sudden loud output | Juste après une interruption du son, maintient la sortie de Curve à peu près au volume précédent et la coupe un instant si elle reste beaucoup plus forte, comme lors d'un larsen. Tout ne peut pas être arrêté immédiatement : gardez donc un volume raisonnable, surtout au casque. | Activé |
| Show plug-in windows on all Spaces | Affiche les fenêtres de plug-ins sur tous les Spaces, et pas seulement sur celui où elles se trouvent. | Désactivé |
| Show Dock Icon | Never, While a Window Is Open ou Always. While a Window Is Open couvre l’éditeur et les fenêtres de plug-ins, y compris celles qui sont masquées. Avec une icône dans le Dock, Curve apparaît aussi dans le sélecteur Commande-Tab, et un clic sur l’icône place ses fenêtres de plug-ins au premier plan, en les affichant si elles sont masquées, ainsi que l’éditeur s’il est ouvert. Si aucune fenêtre n’est ouverte, il ouvre l’éditeur. Cliquez avec le bouton droit sur l’icône pour retrouver les boutons de l’éditeur et des fenêtres de plug-ins du bas du panneau de la barre des menus. | While a Window Is Open |
| Multi-Core Processing | Automatic ou Off. Quand un preset est lourd, Automatic traite en même temps, sur d’autres cœurs, les plug-ins de branches séparées : par exemple des instruments avec leurs propres effets. Les plug-ins qui se suivent dans une chaîne passent toujours à tour de rôle sur un seul cœur. Off traite tout sur un seul cœur. Voir [Voir ce que prend chaque nœud](editor.md). | Automatic |
| When a preset's plug-in windows are locked: Title bars show | Only the Name : la barre de titre de chaque fenêtre verrouillée affiche son nom, sans les boutons, et les fenêtres restent comme elles ont été disposées. Nothing : les fenêtres de plug-ins verrouillées n’affichent que le plug-in. Voir [Fenêtres des plug-ins](editor.md). | Only the Name |
| When a preset's plug-in windows are locked: Show a backdrop behind them | Couvre le bureau derrière les fenêtres de plug-ins verrouillées. | Activé |
| Unsaved changes to current preset: Save when Curve quits and restore on re-open | Conserve les modifications non enregistrées du preset chargé, réglages des plug-ins compris, et les restaure à la prochaine ouverture de Curve. Le fichier du preset n’est pas modifié tant que vous ne l’enregistrez pas, et les modifications sont abandonnées si un autre preset est chargé. Curve demande confirmation avant de les restaurer s’il ne s’est pas fermé correctement, s’il lui a été demandé d’ouvrir un autre preset, ou si l’interface utilisée a un autre preset par défaut. | Activé |
| Unsaved changes to current preset: Save backup every 5 minutes and restore on re-open after unexpected quit | Les enregistre aussi pendant que Curve fonctionne, pour pouvoir les restaurer après un plantage. Quelques plug-ins interrompent brièvement leur audio pendant l’enregistrement de leurs réglages. | Désactivé |
| Auto-Check for App Updates | Recherche automatiquement de nouvelles versions. | Activé |
| Check for Updates... | Recherche immédiatement une nouvelle version. | |
| Record audio diagnostics for 24 hours | Consigne le fonctionnement de l’audio, pour aider à trouver l’origine de craquements, de coupures ou de latence. Se désactive après 24 heures. Show Log in Finder affiche le fichier. Voir [Dépannage](troubleshooting.md). | Désactivé |

### Barre des menus (Menu Bar)

| Élément | Rôle | Par défaut |
|---|---|---|
| Use legacy menu | Un clic sur l’icône de la barre des menus ouvre le menu de Curve au lieu du panneau. | Désactivé |
| Menu Bar Panel Shows | Les sections qu’affiche le panneau : Tools, Plug-ins, commandes de sortie (Output controls), volume de sortie (Output volume), indicateur de niveau de sortie (Output level meter), et tempo et transport (Tempo and transport). | Toutes sauf Tools, et Tempo and transport |
| Panel Background | Frosted (same as macOS menus), Liquid Glass, qui suit le réglage Liquid Glass de Réglages Système > Apparence, ou Solid. | Frosted |
| Panel Appearance | Follow System, Light ou Dark. | Follow System |

Voir [Le panneau de la barre des menus](menu-bar-panel.md).

### Fichiers (Files)

| Élément | Rôle | Par défaut |
|---|---|---|
| Recordings | L’endroit où Audio Recorder enregistre les enregistrements, et que le Looper propose en premier pour enregistrer les boucles. | Bureau |
| Scores | L’endroit où Score Viewer regarde en premier quand vous ouvrez une partition. | Documents |
| Backing Tracks | L’endroit où le Player regarde en premier quand vous ajoutez des pistes. | Musique |
| Impulse Responses | L’endroit où l’IR Loader regarde en premier quand vous ouvrez une IR, et les IR qu’il parcourt tant qu’aucune n’est ouverte. | Documents |
| NAM Models | L’endroit où le NAM Loader regarde en premier quand vous ouvrez un modèle, et les modèles qu’il parcourt tant qu’aucun n’est ouvert. | Documents |

Cliquez sur Choose... pour choisir un dossier. Si un dossier choisi n’existe plus, Curve utilise l’emplacement par défaut. Voir [Curve Plug-ins](curve-plugins.md).

### Clavier (Keyboard)

| Élément | Rôle | Par défaut |
|---|---|---|
| Volume Keys | Permet aux touches de volume du clavier de régler le volume de sortie de Curve, ou seulement le volume d’Interface Loopback (In), pour les interfaces sans réglage de volume propre. Voir [Raccourcis clavier](keyboard-shortcuts.md). | Désactivé |
| Show Volume Overlay | Affiche le volume de Curve sous l’icône Son de la barre des menus lorsque les touches de volume le modifient. | Activé |
| Global Menu Shortcut | Définit une combinaison de touches qui ouvre le panneau de la barre des menus depuis n’importe où. Voir [Raccourcis clavier](keyboard-shortcuts.md). | Désactivé |
| Plug-in Windows Shortcut | Définit une combinaison de touches qui affiche ou masque les fenêtres de plug-ins du preset depuis n’importe où. | Désactivé |
| Window Layout Shortcut | Définit une combinaison de touches qui remet les fenêtres de plug-ins du preset comme le prévoit sa disposition des fenêtres, depuis n’importe où. | Désactivé |
| Preset Keys | Cliquez sur Keys... pour voir la touche qui sélectionne chaque preset quand le panneau ou le menu de Curve est ouvert, et attribuer aux presets leurs propres touches. Voir [Raccourcis clavier](keyboard-shortcuts.md). | Automatique |

### MIDI

| Élément | Rôle | Par défaut |
|---|---|---|
| Program Change Selects Preset | Les changements de programme d’un contrôleur chargent des presets. Voir [Contrôle MIDI](midi-control.md). | Désactivé |
| Program Numbers... | Donne aux presets leurs propres numéros de programme. | Automatique |
| Next Preset Control, Previous Preset Control | Boutons d’un contrôleur qui parcourent les presets. | |
| Clear Preset Controls | Supprime ces deux assignations de boutons. | |
| Show/Hide Windows, Restore Layout, Mono, Dim, Mute Output | Boutons d’un contrôleur qui affichent ou masquent les fenêtres de plug-ins, les remettent comme le prévoit la disposition des fenêtres, ou actionnent les commutateurs de sortie de Curve. Voir [Commandes globales](midi-control.md). | |
| Next Master, Previous Master | Boutons d’un contrôleur qui passent au [preset de master](master.md) suivant ou précédent. | |

Les assignations MIDI propres au preset chargé se trouvent dans MIDI Mappings..., dans le menu de l’éditeur. Voir [Contrôle MIDI](midi-control.md).
