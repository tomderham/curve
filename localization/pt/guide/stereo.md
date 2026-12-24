# Estéreo (Stereo)

## Widener

Transforma um som mono em estéreo, ou alarga um estéreo, e faz com que continue soando bem quando o estéreo é somado em mono, como em um celular, no PA mono de um clube ou com **Mono** no [painel da barra de menus](menu-bar-panel.md).

Escolha um modelo com os botões no topo; ao trocar, há um crossfade de um para o outro.

- **Double** adiciona outro take da parte, como se você a tivesse tocado ou cantado de novo: o tempo dele varia e muda a cada nota, e a afinação e o nível se desviam um pouco, como em uma parte dobrada de verdade, em vez de uma cópia atrasada que causa filtragem em pente e flams.
  - **Guitar** acompanha cada palhetada, e **Vocal** cada sílaba, se desvia mais e abaixa os sons de S do double.
  - **Side** coloca o som seco à esquerda e o double à direita, como dois takes panoramizados; **Center** mantém o som seco no centro com um double de cada lado.
  - **Tightness** vai de um take solto a um justo e ensaiado, e **Level** ajusta o double em relação ao som seco: doubles de voz costumam ficar de 6 a 10 dB abaixo.
  - **Mono Fold** define o que a soma mono recebe: em 0% os dois takes se somam como takes reais, e em 100% o double fica só na diferença entre os lados, então em mono você ouve exatamente o som seco.
  - **Bass Mono** mantém no centro tudo abaixo dele; no mínimo, fica desligado.
  - **Quality** define como o Double lida com o tempo. **Live**, o padrão, não tem latência, então o double sempre vem um pouco depois de você. **Studio** atrasa o som seco em 30 ms (1.440 amostras a 48 kHz), o que o Curve compensa, para que o double possa vir antes ou depois dele, como um segundo take real: para backing tracks e gravação, não para tocar ao vivo. Ao trocar para Studio ou sair dele, ou ao colocá-lo em bypass, há um instante de silêncio enquanto a latência muda.
- **Micro-Pitch** é o dobrador clássico de estúdio: duas cópias do som, uma alguns cents acima à esquerda e outra alguns cents abaixo à direita, cada uma um pouco atrasada. **Detune** define quanto, até 50 cents, **Delay L** e **Delay R** quanto cada cópia fica atrás, de 6 a 50 ms, **Mix** o som seco em relação às cópias, e **Bass Mono** mantém no centro tudo abaixo dele.
- **Spread** transforma em estéreo um som mono, como um synth, um teclado ou uma guitarra, sem atraso audível: adiciona uma cópia descorrelacionada à diferença entre os lados, que se cancela em mono, então a soma mono é sempre exatamente o som seco. **Amount** define a largura, e nada abaixo de **Bass Mono** é alargado. O ataque de cada nota fica um pouco mais estreito, para continuar nítido e centrado.
- **Width** estreita uma entrada estéreo até mono (0%), a deixa inalterada (100%) ou a alarga até o dobro (200%). Só a diferença entre os lados muda, então a soma mono continua a mesma. Width precisa de uma entrada estéreo, configurada com Configure Audio I/O. Em um som mono ele não faz nada, mesmo em uma entrada estéreo, e a janela avisa.
  - **Guard**, ligado por padrão, segura a largura acima de 100% onde os lados começariam a sair de fase um com o outro, nos graves, médios e agudos separadamente, para que o som não fique oco.
  - **Bass Mono** deixa mono tudo abaixo dele; no mínimo, fica desligado.
- Com uma entrada estéreo, Double e Micro-Pitch dobram o que é comum aos dois lados, o centro. Micro-Pitch e o Center do Double também mantêm o estéreo próprio da entrada; o Side do Double coloca esse centro à esquerda, como um take mono. A saída é estéreo, com entrada mono ou estéreo. Sem latência, exceto no Studio do Double.

## Stereo Utility

Troca esquerda e direita, soma mono, só esquerda ou só direita, e largura estéreo de 0 a 200%. Estéreo.

## Pan

Posiciona uma entrada mono na saída estéreo, com uma lei de pan de 0, -3, -4,5 ou -6 dB no centro. Com uma entrada estéreo, definida em Configure Audio I/O, funciona como controle de balanço.
