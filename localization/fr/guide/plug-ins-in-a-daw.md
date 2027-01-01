# Les plug-ins de Curve dans un DAW

Beaucoup des plug-ins de Curve existent aussi en Audio Units et VST3, à utiliser dans un DAW comme Logic Pro, Ableton Live ou Cubase. Ils sont gratuits, et ce sont les mêmes plug-ins : le même son, les mêmes commandes et les mêmes presets. Curve les intègre déjà : vous n’avez donc pas besoin de ces versions pour les y utiliser, et Curve ne les affiche pas dans ses menus.

## Les installer

Ils nécessitent macOS 14.2 ou version ultérieure, sur un Mac avec puce Apple ou processeur Intel.

1. Téléchargez [Curve_FX_Installer.pkg](https://github.com/tomderham/curve/releases/latest/download/Curve_FX_Installer.pkg) et ouvrez-le. Il les installe tous, dans les deux formats. Pour en laisser de côté, cliquez sur « Personnaliser » à la page « Type d’installation ».
2. Ouvrez votre DAW, ou quittez-le puis rouvrez-le. Les noms des plug-ins commencent tous par Curve, et leur fabricant est Curve FX.

Chaque version de Curve a un programme d’installation portant le même numéro de version. Pour mettre à jour, lancez le nouveau.

Pour les supprimer, quittez votre DAW, puis supprimez ceux dont le nom commence par Curve dans `/Library/Audio/Plug-Ins/Components` et `/Library/Audio/Plug-Ins/VST3`.

## Lesquels existent

- [Amplis et baffles](amps-and-cabinets.md) : Guitar Amp, Bass Amp, IR Loader
- [Drive et Saturation](drive-and-saturation.md) : Drive, Saturation
- [EQ et dynamique](eq-and-dynamics.md) : Graphic EQ, Exciter, Noise Gate, Compressor, De-Esser
- [Modulation et filtres](modulation-and-filters.md) : BBD Modulation, Phaser, Tremolo, Rotary, Envelope Filter
- [Delay et Reverb](delay-and-reverb.md) : Digital Delay, Tape Echo, Granular, Reverb
- [Accordage et Pitch](tuning-and-pitch.md) : Chords, Harmony Ideas, Pitch, Resonator
- [Stéréo (Stereo)](stereo.md) : Widener
- [EQ et correction pour casque](eq-and-autoeq.md) : Headphone Speaker Emulation
- [Boucles](loops.md) : Looper

## Ce qui change dans un DAW

- **La fenêtre** affiche toujours toutes les commandes. Faites glisser son coin inférieur droit pour l’agrandir ou la réduire. Sa taille est enregistrée avec votre projet.
- **L’automation** fonctionne pour les potentiomètres et les interrupteurs, mais pas pour le choix du modèle, du circuit, du mode ou du genre, ni pour le caractère de Reverb. Votre projet les enregistre quand même.
- **MIDI Learn**, les scènes et les footswitchs sont propres à Curve. Dans un DAW, utilisez plutôt son automation et ses assignations de contrôleurs. Les boutons de Looper peuvent être automatisés : vous pouvez donc les assigner à un pédalier.
- **Les presets** que vous enregistrez pour un plug-in sont partagés entre Curve et votre DAW.
- **Chords** retient le son quelques secondes, comme dans Curve, et votre DAW retarde les autres pistes d’autant. Désactivez-le pendant que vous enregistrez ou jouez en direct.
- **Harmony Ideas** se place sur la piste qui joue la boucle. Pour lui donner des accords depuis un clavier MIDI, votre DAW doit pouvoir envoyer du MIDI à un effet audio.
- **Looper** n’enregistre pas sa boucle avec votre projet. Pour en garder une, cliquez sur **Save as File...**.
