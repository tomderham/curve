# Modulation e filtros

## BBD Modulation

Um flanger, um chorus estéreo, um delay analógico, um vibrato e um chorus de baixo, cada um modelado a partir do circuito de um pedal BBD (bucket-brigade delay) clássico dos anos 1980. Escolha um modelo com os botões no topo.

![BBD Modulation, com o modelo Chorus](images/bbd-modulation@2x.png)

- **Flanger** (Boss BF-2) tem os quatro controles do pedal.
  - **Manual** define o atraso, de 6,4 ms até 0,5 ms.
  - **Depth** define o quanto o LFO o varre; em 100%, Manual não tem efeito, como no pedal.
  - **Rate** define a velocidade do LFO, de uma varredura a cada 14 segundos até 12 por segundo, e a varredura se estreita em velocidades altas.
  - **Res** (ressonância) adiciona realimentação para um som metálico e ressonante. Perto do máximo, ela pode oscilar sozinha em atrasos curtos; então abaixe-a se ela assobiar.
- **Chorus** (Boss CE-3) é um chorus estéreo.
  - **Rate** define a velocidade do LFO, de uma varredura a cada 3 segundos a quase 4 por segundo, e **Depth**, quanto ele varre o delay em torno de 5 ms.
  - **Mode** define o que as duas saídas do pedal dão, à esquerda e à direita: em **I**, sinal seco mais chorus à esquerda e seco menos chorus à direita, para um chorus estéreo amplo que continua sendo um chorus normal em mono; em **II**, só o chorus à esquerda, para vibrato, e o sinal seco à direita. Os canais ímpares recebem a saída esquerda e os pares, a direita.
  - **Width**, um acréscimo do Curve, define o quanto a esquerda e a direita se afastam: em 100%, o padrão, são as duas saídas do pedal; abaixe-o para aproximar a direita da saída esquerda, e em 0% os dois lados recebem a saída esquerda, como o pedal soa em um único amplificador.
- **Analog Delay** (Boss DM-2) dá ecos quentes, cada um mais escuro que o anterior.
  - **Repeat Rate** define o delay, de 300 ms até 20 ms, com a maior parte da mudança perto do topo do knob, como no pedal.
  - **Echo** define o nível dos ecos, e **Intensity**, quantas repetições há. A partir de uns 90%, os ecos se acumulam e disparam sozinhos; então abaixe Intensity se isso acontecer.
  - Como no pedal, um compansor mantém baixo o chiado do chip de atraso: você só o ouve por baixo dos ecos. Em atrasos longos, o chip também acrescenta um leve chiado metálico acima dos ecos, que o alto-falante de um amplificador de guitarra normalmente esconderia. **Smooth** o remove. O pedal não tem isso, então vem desligado por padrão.
- **Vibrato** (Boss VB-2) dá só o sinal processado: a afinação de todo o som oscila. **Rate** define a velocidade, de 2 a 14 oscilações por segundo, e a oscilação fica mais estreita em velocidades altas, como no pedal. **Depth** define o quanto a afinação oscila; perto do máximo fica muito profunda. **Rise Time** define quanto tempo o vibrato leva para chegar ao máximo cada vez que o efeito é ligado, de imediato até uns 3 segundos, como no pedal.
- **Bass Chorus** (Boss CE-2B) é modelado a partir do circuito de um pedal de chorus para baixo BBD clássico dos anos 1980. É mono: cada canal recebe o mesmo chorus, separadamente. **Rate** define a velocidade, de uma varredura a cada 3 segundos até cerca de 3,5 por segundo, e **Depth**, o quanto o LFO varre o atraso em torno de 5 ms. **E.Level** define o chorus em relação ao sinal seco, de 16 dB abaixo até igual. Como no pedal, quanto mais alto o E.Level, mais graves ele deixa de fora do chorus, para que a fundamental do baixo fique estável: o chorus afina abaixo de uns 60 Hz no mínimo e abaixo de uns 300 Hz no máximo.
  - **Low Filter**, um acréscimo do Curve vindo de um pedal de chorus para baixo posterior (Boss CEB-3), deixa ainda mais graves de fora. No máximo, o padrão, é o som do próprio pedal; abaixe-o para subir a frequência de corte, para uns 130 Hz no meio e 1 kHz no mínimo.
- Os cinco têm **Drive**, que define com que força o sinal excita o circuito, para mais ou menos saturação, sem mudar o nível de saída. Mais alto comprime e colore mais o som, como uma guitarra com sinal forte no pedal; no chorus isso se ouve mais do que no flanger.
- **Noise** define o chiado do chip de atraso, de desligado, o padrão, até 0 dB, o nível do próprio pedal.
- Sem latência. Multicanal, com um único LFO ou clock para todos os canais, para que a imagem estéreo não se mova.

## Phaser

Três phasers, cada um modelado no circuito de um pedal phaser clássico dos anos 1970. Escolha um modelo com os botões no topo. Um phaser mistura o som com uma cópia que passa por uma cadeia de estágios passa-tudo, o que abre entalhes no espectro, e um LFO os move para cima e para baixo.

- **JFET** (MXR Phase 90) tem quatro estágios, varridos por transistores, para uma varredura suave e vocal com dois entalhes. **Speed** ajusta o LFO, de uma varredura a cada 7 segundos até 8 por segundo, e a varredura fica mais estreita em velocidades altas, como no pedal. **Feedback** realimenta o último estágio no segundo, como na versão posterior do pedal, para uma varredura mais forte e marcada.
- **Optical** (MXR Phase 100) tem dez estágios, seis deles varridos por resistores dependentes de luz, para cinco entalhes e um som rico e líquido. A varredura sobe rápido e desce devagar, porque os resistores demoram a se recuperar da luz. **Speed** ajusta o LFO, de uma varredura a cada 10 segundos até 10 por segundo. **Intensity** funciona como a chave do pedal: **1** uma varredura estreita, **2** uma larga, **3** e **4** o mesmo com realimentação.
- **OTA** (Electro-Harmonix Small Stone) tem quatro estágios construídos com amplificadores de transcondutância, que acrescentam um pouco de aspereza a sinais fortes. **Rate** ajusta o LFO, de uma varredura a cada 11 segundos até 16 por segundo. **Color** realimenta a saída na entrada, para uma varredura profunda e ressonante, perto de assobiar. Como no pedal, também alarga a varredura e deixa o LFO cerca de um terço mais lento.
- Os três têm **Drive**, que ajusta o quanto o sinal excita o circuito, sem mudar o nível de saída. Mais alto realça a aspereza dos transistores e amplificadores, principalmente no JFET. O efeito soa mais ou menos no nível do som seco.
- Sem latência. Multicanal, com um único LFO para todos os canais, para que a imagem estéreo não se mova.

## Tremolo

Três tremolos, cada um modelado no circuito de um tremolo clássico: um pedal dos anos 1990 e dois amplificadores dos anos 1960. Escolha um modelo com os botões no topo. Um tremolo sobe e desce o nível, com um LFO.

- **VCA** (Boss TR-2) é o pedal, de uma pulsação suave a um corte seco.
  - **Rate** ajusta o LFO, de cerca de uma vez por segundo até 13 vezes por segundo.
  - **Wave** ajusta sua forma: no mínimo, um triângulo, para uma pulsação suave e uniforme; ao subir, o triângulo é ceifado em direção a uma onda quadrada, que mantém o nível alto na maior parte de cada ciclo e corta uma breve falha no som, como no pedal.
  - **Depth** ajusta o quanto o nível cai: em 0% não há tremolo, em 100% as quedas chegam quase ao silêncio. Como no pedal, o grave mais profundo, abaixo de cerca de 85 Hz, fica um pouco mais leve com o efeito ligado.
- **Optical** (Fender Deluxe Reverb, AB763) é o tremolo de um amplificador de meados dos anos 1960: uma lâmpada neon pisca uma vez por ciclo sobre um resistor dependente de luz, que puxa o nível para baixo. O nível cai rápido a cada piscada e volta mais devagar enquanto o resistor se recupera, para uma pulsação profunda. **Speed** ajusta o LFO, de cerca de 4 a 12 vezes por segundo. Em velocidades altas o resistor não se recupera totalmente entre as piscadas, e o tremolo fica mais raso, como no amplificador. **Intensity** ajusta o quanto o nível é puxado para baixo.
- **Harmonic** (Fender Concert, 6G12-A) é o tremolo harmônico de um amplificador do início dos anos 1960: divide o som em graves e agudos, e sobe um enquanto desce o outro, para um movimento mais suave e envolvente em vez de uma pulsação. **Speed** ajusta o LFO, de cerca de 3 a 9 vezes por segundo; a oscilação fica mais estreita em velocidades altas, como no amplificador. **Intensity** ajusta o quanto as bandas sobem e descem; a maior parte da mudança fica no último quarto do botão. **Drive** ajusta o quanto o sinal excita a válvula, de −24 a +18 dB, sem mudar o nível: mais alto acrescenta calor e compressão, e estreita a oscilação. Como no amplificador, os médios onde as bandas se cruzam, por volta de 400 Hz, ficam mais baixos que os graves e os agudos, mesmo com Intensity em 0.
- No VCA e no Optical, o nível nunca passa do som seco. As bandas do Harmonic passam no alto da oscilação, o que compensa seus médios mais baixos.
- **Sync**, um acréscimo do Curve, tira a velocidade do tempo do preset: a velocidade vira uma figura musical, de semibreve a fusa, com figuras pontuadas e tercinas. Enquanto o transporte toca, o LFO acompanha o tempo: em cada pulso da figura, o nível do VCA e do Optical está no alto, e os agudos do Harmonic estão mais fortes. Os osciladores dos amplificadores correm livres, como nos amplificadores, então o Sync ajusta a velocidade deles e os traz suavemente para o pulso: iniciados no pulso, ficam no tempo desde o começo; senão, se acertam em poucos segundos. Uma figura mais rápida ou mais lenta do que o circuito alcança fica na sua velocidade máxima ou mínima, e o mostrador no canto superior direito da imagem avisa; o LFO então corre livre.
- O mostrador no canto superior direito da imagem mostra a velocidade atual do LFO. Ao ligar, ou ao trocar de modelo, o LFO recomeça no alto do seu ciclo.
- Sem latência. Multicanal, com um único LFO para todos os canais, para que a imagem estéreo não se mova. Harmonic é o que mais usa CPU dos três.

## Rotary

Um alto-falante giratório e seu amplificador valvulado, captados por dois microfones. Quando ele gira, o som cresce e diminui, oscila na afinação e se move de um lado para o outro. Escolha uma das duas caixas com os botões no topo.

- **Horn & Drum** é a caixa de um órgão, no estilo de uma Leslie 122: os agudos, acima de cerca de 800 Hz, saem de uma corneta giratória, e os graves de um tambor giratório. Os dois giram a velocidades um pouco diferentes, e o tambor, mais pesado, demora muito mais que a corneta para mudar de velocidade.
- **Drum** é uma caixa para guitarra, no estilo de uma Fender Vibratone: um só alto-falante tocando dentro de um tambor giratório, para um som mais escuro e simples.
- **Speaker**, em Drum, é o amplificador e o alto-falante da própria caixa. Desligue-o para usar uma IR de gabinete no lugar: restam só o tambor giratório e as posições dos microfones, e Drive desaparece.
- O primeiro footswitch alterna entre **Slow** e **Fast**, e os rotores levam seu tempo para chegar lá. **Brake** os deixa desacelerar até parar. Mapeie qualquer um deles para um pedal com [MIDI Learn](midi-control.md).
- Os botões **Slow** e **Fast** ajustam as duas velocidades; 100% é a da própria caixa, cerca de 40 e 400 voltas por minuto. **Acceleration** ajusta a rapidez com que os rotores mudam de velocidade: em 200%, duas vezes mais rápido.
- **Drive** ajusta quanto o amplificador é forçado, de limpo a um rosnado.
- **Balance**, em Horn & Drum, favorece o tambor para a esquerda e a corneta para a direita.
- **Distance** ajusta a distância entre os microfones e a caixa: perto o som é mais picotado, longe é mais suave. **Width** ajusta quanto eles se afastam um do outro ao redor dela, para um estéreo mais largo; em 0%, os dois ficam no mesmo lugar e o som é mono.
- A imagem mostra a caixa vista de cima com os microfones, e a velocidade dos rotores agora.
- Sem latência. Entrada mono ou estéreo, saída estéreo. A caixa tem um só amplificador, então um som estéreo é mixado para mono na entrada.
- **Onde colocar**: o Rotary é uma caixa completa, então não precisa de uma IR de gabinete.
  - Para um órgão, sintetizador ou voz, coloque-o depois do instrumento, com o delay e o reverb depois dele.
  - Para uma guitarra, coloque Drum depois do [Guitar Amp](amps-and-cabinets.md) ou de um modelo de amplificador. Para o som de um alto-falante específico, ou se um amplificador distorcido soar áspero, desligue Speaker e adicione um **IR Loader** com uma IR de gabinete, antes ou depois do Rotary. Depois dele, uma IR estéreo continua estéreo.

## Envelope Filter

Três auto-wahs e um pedal wah. Escolha um modelo com os botões no topo. Um auto-wah varre um filtro ressonante com o que você toca: cada nota o abre, e ele se fecha conforme a nota some.

- **Optical** (DOD 440) é modelado no circuito de um pedal de filtro de envelope clássico dos anos 1970 a 1990. O que você toca, amplificado, acende um LED, e um resistor sensível à luz afina um pico ressonante sobre o som seco, para uma varredura suave e vocal.
  - **Input** define o quão quente seu sinal entra no circuito: por uma interface, uma guitarra costuma ser bem mais baixa que um captador em um pedal, então aumente-o se Level precisar ficar perto do máximo; o nível de saída não muda.
  - **Level** define com que força você precisa tocar para mover o filtro: a varredura começa quando você passa de um limiar e abre totalmente cerca de 7 dB acima dele, então ajuste-o para que notas suaves mal o movam e notas fortes o abram totalmente.
  - **Range** define onde a varredura começa, de cerca de 40 Hz a 450 Hz; o topo fica em cerca de 4 kHz. O pico sobe rápido e desce devagar, conforme o resistor se recupera da luz.
- **Synth** (Mutronics Mutator) se inspira em um filtro de envelope de estúdio clássico dos anos 1990: um passa-baixas de 24 dB/oit, como em um sintetizador.
  - **Sensitivity** define com que força o que você toca move o envelope.
  - **Attack** e **Release** limitam a velocidade com que o envelope pode subir, até 2 segundos, e descer, até 5 segundos; em 0 ele segue o que você toca.
  - **Env Sweep** define quanto o envelope move o corte, até 10 oitavas para cima ou para baixo, e **Cut Off** onde ele começa.
  - **Resonance** deixa o filtro mais encorpado em ajustes baixos e dá a ele um twang vocal mais acima; perto do máximo ele oscila sozinho, na frequência de corte.
  - **Gate** transforma o envelope em um gate: totalmente aberto enquanto você toca mais alto que o limiar de Sensitivity, fechado abaixo dele, com a forma dada por Attack e Release.
  - **VCA** faz o envelope definir também o nível, de modo que notas suaves ficam mais suaves e o silêncio entre as notas continua em silêncio, como um noise gate.
  - Synth também tem um LFO: **Rate** de 0,1 a 100 vezes por segundo, forma triangular, quadrada ou em rampa, e **LFO Depth**, que começa em 0, então o LFO fica desligado até você aumentá-lo. **LFO to** o envia ao nível (**VCA**), ao filtro (**VCF**) ou a ambos.
  - **Stereo Inverted** inverte o LFO no canal direito, para varreduras estéreo e auto-pan.
  - Cada canal tem seu próprio envelope; **Linked** dá a eles um só, a partir da mistura.
  - **Sidechain** faz o envelope seguir, em vez disso, o segundo par de pinos de entrada do nó, por exemplo um loop de bateria varrendo um pad de sintetizador.
- **Trigger** (Lovetone Meatball) se inspira em um pedal de filtro disparado clássico dos anos 1990. Cada nota mais alta que **Sensitivity** dispara uma varredura: ela sobe na velocidade que **Attack** define enquanto a nota segura o disparo, e volta na velocidade que **Decay** define, de modo que a varredura tem a mesma forma em todas as notas, seja como for que a nota some. Um Attack lento com um Decay curto mal a move, como no pedal.
  - **Intensity** define até onde vai a varredura, e **Sweep** em que sentido, **Up** ou **Down**.
  - **Filter** escolhe um passa-altas (**HP**, 12 dB por oitava), passa-banda (**BP**, 6 dB por oitava de cada lado) ou passa-baixas (**LP**, 12 dB por oitava), iluminado por um LED como no Optical, e **Range** o posiciona, em quatro passos separados por uma oitava.
  - **Color** acrescenta ressonância, até um pouco antes de oscilar.
  - **Blend** o mistura ao som seco: o passa-baixas e o passa-altas saem invertidos em relação a ele, então nas posições intermediárias cancelam partes do som, para efeitos parecidos com phaser e um ponto ideal.
  - **Trigger** em **Off** dá um filtro fixo definido por Intensity; **½** ignora os graves abaixo de 150 Hz, para que notas agudas o disparem com mais facilidade.
  - **Supply**, **9 V** ou **12 V**, define a folga: em 9 V, ajustes altos de Color saturam antes.
- **Wah** (Dunlop Cry Baby) é modelado no circuito de um pedal wah clássico, com seu indutor, para a varredura vocal conhecida, de cerca de 450 Hz com o calcanhar abaixado a 1,6 kHz com a ponta abaixada.
- **Source**, abaixo do painel, define o que move o filtro.
  - **Envelope** é o que você toca; no Wah, **Sensitivity**, **Attack** e **Release** definem como ele abre o wah.
  - **Pedal** dá a você **Position**, do calcanhar abaixado em 0% à ponta abaixada em 100%: atribua um pedal de expressão a ele com [MIDI Learn](midi-control.md), e os modelos Optical, Synth e Trigger viram filtros manuais, com Position no lugar do envelope.
  - **LFO** varre o filtro com o LFO, de 0 até sua Depth.
- O mostrador no canto superior direito da imagem mostra a frequência atual do filtro, e a luz ao lado fica acesa enquanto o disparo do Trigger, ou o gate do Synth, está aberto. Ao ligar, ou ao trocar de modelo, o efeito recomeça do zero.
- Sem latência. Multicanal, com cada canal filtrado separadamente. Optical e Wah são os que mais usam CPU dos quatro.

Os nomes de produtos e empresas nesta página são marcas de seus donos, que não são afiliados ao Curve nem o endossam. Consulte [Nomes de produtos](curve-plugins.md#nomes-de-produtos).
