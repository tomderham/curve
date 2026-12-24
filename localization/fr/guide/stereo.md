# Stéréo (Stereo)

## Widener

Rend stéréo un son mono, ou élargit un son stéréo, et fait en sorte qu’il sonne toujours juste quand la stéréo est sommée en mono, comme sur un téléphone, la sono mono d’un club ou avec **Mono** dans le [panneau de la barre des menus](menu-bar-panel.md).

Choisissez un modèle avec les boutons du haut ; changer de modèle fait un fondu de l’un à l’autre.

- **Double** ajoute une autre prise de la partie, comme si vous l’aviez jouée ou chantée à nouveau : son placement dérive et change à chaque note, et sa justesse et son niveau s’écartent un peu, comme pour une vraie partie doublée, plutôt qu’une copie retardée qui produit un filtrage en peigne et des flams.
  - **Guitar** suit chaque attaque de médiator, et **Vocal** chaque syllabe, s’écarte davantage et atténue les S du double.
  - **Side** place le son sec à gauche et le double à droite, comme deux prises panoramiquées ; **Center** garde le son sec au centre avec un double de chaque côté.
  - **Tightness** va d’une prise lâche à une prise serrée, répétée, et **Level** règle le double par rapport au son sec : les doubles de voix sont souvent 6 à 10 dB en dessous.
  - **Mono Fold** règle ce que reçoit la somme mono : à 0 % les deux prises s’additionnent comme de vraies prises, et à 100 % le double n’est que dans la différence entre les côtés, si bien qu’en mono vous entendez exactement le son sec.
  - **Bass Mono** garde au centre tout ce qui est en dessous ; tout en bas, il est désactivé.
  - **Quality** règle la façon dont Double gère le temps. **Live**, par défaut, n’a aucune latence, donc le double arrive toujours un peu après vous. **Studio** retarde le son sec de 30 ms (1 440 échantillons à 48 kHz), ce que Curve compense, pour que le double puisse arriver avant comme après, comme une vraie seconde prise : pour les pistes d’accompagnement et l’enregistrement plutôt que pour jouer en direct. Passer à Studio ou en sortir, ou le mettre en bypass, fait un bref silence pendant que la latence change.
- **Micro-Pitch** est le doubleur de studio classique : deux copies du son, l’une quelques cents plus haut à gauche, l’autre quelques cents plus bas à droite, chacune un peu en retard. **Detune** règle l’écart, jusqu’à 50 cents, **Delay L** et **Delay R** le retard de chaque copie, de 6 à 50 ms, **Mix** le son sec par rapport aux copies, et **Bass Mono** garde au centre tout ce qui est en dessous.
- **Spread** rend stéréo un son mono, comme un synthé, un clavier ou une guitare, sans retard audible : il ajoute une copie décorrélée à la différence entre les côtés, qui s’annule en mono, si bien que la somme mono est toujours exactement le son sec. **Amount** règle la largeur, et rien n’est élargi sous **Bass Mono**. L’attaque de chaque note reste un peu plus étroite, pour rester nette et centrée.
- **Width** rétrécit une entrée stéréo jusqu’au mono (0 %), la laisse inchangée (100 %) ou l’élargit jusqu’au double (200 %). Seule la différence entre les côtés change, donc la somme mono reste la même. Width a besoin d’une entrée stéréo, à régler avec Configure Audio I/O. Il n’a aucun effet sur un son mono, même sur une entrée stéréo, et la fenêtre l’indique.
  - **Guard**, activé par défaut, retient la largeur au-delà de 100 % là où les côtés commenceraient à se déphaser l’un par rapport à l’autre, dans les graves, les médiums et les aigus séparément, pour que le son ne devienne pas creux.
  - **Bass Mono** passe en mono tout ce qui est en dessous ; tout en bas, il est désactivé.
- Avec une entrée stéréo, Double et Micro-Pitch doublent ce qui est commun aux deux côtés, son centre. Micro-Pitch et le Center de Double gardent aussi la stéréo propre de l’entrée ; le Side de Double place ce centre à gauche, comme une prise mono. La sortie est stéréo, avec une entrée mono ou stéréo. Aucune latence, sauf avec le Studio de Double.

## Stereo Utility

Inversion gauche/droite, somme mono, gauche ou droite seule, et largeur stéréo de 0 à 200 %. Stéréo.

## Pan

Place une entrée mono dans la sortie stéréo, avec une loi de panoramique de 0, -3, -4,5 ou -6 dB au centre. Avec une entrée stéréo, définie à l’aide de Configure Audio I/O, il agit comme une commande de balance.
