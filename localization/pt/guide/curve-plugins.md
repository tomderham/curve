# Curve Plugins

O Curve inclui estes plug-ins. Para adicionar um plug-in a um preset, clique com o botão direito no fundo do editor e selecione Curve Plugins. Lá eles estão agrupados sob os mesmos títulos usados abaixo, com as ferramentas primeiro.

Aponte para um controle em uma das janelas deles para ver o que ele faz, com o editor aberto ou não.

Diminua a janela do Meter, Tuner, Audio Recorder, Looper, Player, Metronome ou Music Remote, por exemplo para caber em um layout de palco, e ela mantém os controles que você usa para tocar, deixando de fora opções à medida que fica menor. Aumente-a para que elas voltem.


As janelas de Gain, Compressor, Clipper, Pan, Stereo Utility, Delay, Headphone Crossfeed e dos efeitos (BBD Modulation, Phaser, Reverb, Saturation e Tremolo) podem ter qualquer tamanho, e os controles crescem ou encolhem para caber. As que têm footswitch, pequenas o bastante, mostram só o footswitch, abaixo do nome do plug-in, por exemplo para ligá-lo e desligá-lo em um layout de palco.
## Ferramentas (Tools)

As ferramentas não têm áudio, só uma janela: o Transport, o Score Viewer e o Music Remote. Elas aparecem primeiro em Curve Plugins e, no editor, aparecem como chips em uma faixa no topo, fora do fluxo do sinal, em vez de nós a conectar. Clique duas vezes em um chip, ou clique no botão de janela dele, para abrir sua janela, e clique no botão de novo para fechá-la. Clique nele com o botão direito para ter as mesmas opções de um nó. Um preset tem no máximo uma de cada: escolher uma que ele já tem, que fica marcada no menu, traz a janela dela para a frente. O [painel da barra de menus](menu-bar-panel.md) pode ter um botão para cada uma, na seção Tools, que fica desativada até você ativá-la em Preferences > Menu Bar.

### Transport

O tempo, a fórmula de compasso, Tap e Play/Stop do preset, além de Mono, Dim, Mute, o volume e o nível de saída, em uma janela própria. É a barra superior do editor e as seções Tempo e Output do [painel da barra de menus](menu-bar-panel.md), para um layout de palco em que você não quer o editor aberto. Ele não tem áudio. Em uma janela estreita, ele coloca os controles de saída em uma segunda fileira, e em uma janela estreita e alta usa quatro fileiras. Os controles crescem para preencher uma janela mais alta.

O tempo e a fórmula de compasso são os do preset, e os controles de saída são os do Curve, então são os mesmos onde quer que você os altere. A janela dele abre com o preset e fica onde você a colocar, como as janelas dos outros plug-ins.

### Score Viewer

Mostra um PDF ou uma imagem de uma partitura, cifra ou letra. Ele não tem áudio. Clique em Open... ou arraste um arquivo para a janela dele. Funcionam arquivos PDF, PNG, JPEG, TIFF, GIF e HEIC.

Vire as páginas com os botões dele, deslizando no trackpad ou, enquanto o Curve for o app ativo, com as setas, Page Up e Page Down ou a barra de espaço, que é o que a maioria dos pedais viradores de página Bluetooth envia. Você também pode mapear Next Page e Previous Page para um controlador com o [MIDI Learn](midi-control.md). Clique em Two Pages para mostrar duas páginas lado a lado.

O arquivo e a página são salvos com o preset. Defina-o como Vary by Scene para dar a cada [cena](presets.md) sua própria página. Quando as janelas de plug-in do preset estão [bloqueadas](editor.md) com as barras de título ocultas, ele mostra só a partitura. Open... começa na sua pasta Documentos, ou na pasta escolhida nas Preferences, na aba Files.

### Music Remote

Controla o app Music ou o Spotify, para você tocar junto com uma música sem sair do Curve. Ele não tem áudio próprio. Para ouvir o app pelos seus plug-ins, use [loopback](loopback.md).

A janela dele mostra o que está tocando, com a capa, e permite reproduzir e pausar, ir para a faixa seguinte ou anterior e avançar ou voltar na música.

- **Music:** busque na sua biblioteca na aba Library, ou toque uma das suas playlists. Search Apple Music abre a busca no app Music, para músicas que não estão na sua biblioteca.
- **Spotify:** o Curve não consegue buscar no Spotify. No Spotify, selecione Compartilhar > Copiar link em uma música, álbum ou playlist, cole o link no Music Remote e pressione Return.

Em uma janela menor, o que está tocando e os controles dividem uma fileira, com a biblioteca ainda abaixo deles. Menor ainda, até cerca de 200 pontos de altura, as abas e a busca dividem uma fileira, ao lado de uma imagem menor, com uma lista curta de resultados. Uma janela larga e baixa, como uma faixa na parte de baixo de um layout de palco, coloca a biblioteca ao lado do que está tocando. Só uma janela muito baixa e estreita mostra apenas o que está tocando.

Na primeira vez, o macOS pergunta se o Curve pode controlar o Music ou o Spotify. Permita, ou o Music Remote não vai funcionar.

## EQ

- **Parametric EQ:** um atalho para o AUNBandEQ da Apple, um EQ paramétrico multibanda, muito usado para calibração. Multicanal. O mesmo menu pode [importar um perfil de fone de ouvido ou um arquivo de EQ](eq-and-autoeq.md).

## Fones de ouvido (Headphones)

- **Headphone Crossfeed:** crossfeed para uma imagem estéreo mais natural nos fones de ouvido, com quantidade ajustável. O footswitch na janela o liga e desliga, para comparar, e faz o mesmo que o botão de bypass do próprio nó. Estéreo.
- **Headphone Speaker Emulation:** emula monitores de estúdio de campo médio nos fones de ouvido, incluindo crossfeed. Estéreo.

## Nível (Level)

- **Gain:** ajuste de volume de -96 dB a +24 dB, com um botão de mute. Multicanal. 0 dB fica no meio do botão giratório. Para mais ganho, adicione um segundo nó Gain.
- **Compressor:** dois pedais compressores clássicos, um amplificador nivelador e um limitador (Limiter). Escolha um com os botões no topo; a troca faz um crossfade de um para o outro. O medidor embaixo mostra quanto o ganho está sendo reduzido ou, com **Output** selecionado ao lado, o nível de saída, como o Meter mostra: RMS, pico real e uma linha no pico real retido.
  - **OTA** é modelado em um pedal compressor dos anos 1970 no estilo do Dyna Comp, construído em torno de um chip OTA (amplificador operacional de transcondutância): um sustain esmagado e uniforme, com um clique no ataque de cada nota, porque o ganho cai um instante depois que a nota começa. **Sensitivity** ajusta quanto as notas fracas sobem, de cerca de 13 a 39 dB. **Output** ajusta o nível. Depois de cada nota, o ganho leva um ou dois segundos para voltar a subir.
  - **VCA** é modelado em um pedal compressor dos anos 1980 no estilo do CS-3, construído em torno de um chip VCA (amplificador controlado por tensão): mais suave, com muito sustain. **Sustain** ajusta quanto as notas fracas sobem, de cerca de 7 a 46 dB. **Attack** ajusta a rapidez com que o ganho volta a subir entre as notas, de cerca de um segundo a um décimo de segundo: mais alto deixa passar mais do ataque de cada nota, e no máximo as notas graves ganham um pouco de aspereza, porque o ganho acompanha cada ciclo. **Tone** corta ou realça os agudos em até 10 dB. **Level** ajusta o nível de saída.
  - **Optical** é modelado em um amplificador nivelador de estado sólido no estilo do LA-3A, cujo ganho é definido por uma célula óptica, um painel luminoso que ilumina um fotorresistor: suave e uniforme, para vozes, baixo e mixagens. **Peak Reduction** ajusta quanto ele comprime, e **Gain** o nível depois. Com **Limit** desligado, a razão é de cerca de 2,5:1; ligado, de cerca de 4:1 em compressão profunda. Ele responde em cerca de um milissegundo, recupera metade em cerca de 60 ms e depois devagar, ao longo de alguns segundos, ou até 15 após uma compressão longa e forte, como a célula.
  - **Limiter** é um limitador limpo com antecipação (lookahead): sua saída não passa de **Ceiling**, de -12 a 0 dBTP, medido como pico real (true peak), como o Meter mede. **Input** ajusta o ganho na entrada, de -12 a +24 dB: mais alto limita mais e soa mais alto. **Release** ajusta a rapidez com que o ganho se recupera após picos breves, de 10 ms a 1 segundo. Depois de uma limitação longa, ele se recupera até 5 vezes mais devagar, para que material sustentado não bombeie.
  - OTA e VCA têm **Drive**, de -24 a +12 dB, que ajusta com que força o sinal excita o pedal. O nível de saída fica mais ou menos igual, mas mais Drive comprime mais cedo e acrescenta mais da aspereza do circuito.
  - **Link**, ligado por padrão, dá a todos os canais um único detector, para que sejam reduzidos juntos e a imagem estéreo se mantenha. Desligue-o para comprimir cada canal separadamente. **Reset** volta os controles do modelo aos valores padrão; clique duas vezes em um botão giratório para redefinir só ele. Com **Output**, **Level** ou **Gain** em 50%, a saída fica abaixo de -1 dBFS seja qual for o resto dos ajustes, mesmo nos ataques mais fortes. Os valores padrão tiram cerca de 10 dB de uma execução com picos por volta de -12 dBFS; para tocar mais suave, por volta de -24 dBFS, suba Sensitivity, Sustain ou Peak Reduction para cerca de 75%. No Optical, mais Peak Reduction também baixa o nível, como no original: traga-o de volta com Gain, que arredonda em vez de passar da escala cheia. Os valores padrão do Limiter deixam essa execução intacta e só pegam os picos. O footswitch na janela faz o mesmo que o botão de bypass do próprio nó, e sua luz fica acesa enquanto o efeito está ligado.
  - 2 ms de latência (96 amostras a 48 kHz), a mesma para todos os modelos, porque o Limiter olha à frente. O Curve compensa isso, e o Bypass mantém o mesmo atraso, então trocar de modelo ou usar o bypass não desloca o tempo. Multicanal.
- **Clipper:** faz clipping rígido de cada canal em um teto de -50 a 0 dBFS, como proteção contra reforços de EQ, com indicador de clipping. Só adiciona proteção quando o teto está abaixo de 0 dBFS. O footswitch na janela faz o mesmo que o botão de bypass do próprio nó. Sem latência. Multicanal.
- **Meter:** mostra uma de quatro visualizações do que você conectar a ele. Levels mostra RMS, com média de cerca de 300 ms (uma senoide marca 3 dB abaixo do pico), true peak em dBTP e correlação estéreo, em que +1 é mono e -1 é fora de fase. VU mostra medidores de ponteiro com subida de 300 ms, e você pode escolher o nível que marca 0 VU: -20, -18, -14 ou -10 dBFS. Loudness mostra LUFS momentâneo, de curto prazo e integrado (ITU-R BS.1770 / EBU R128), com o histórico do último minuto. Spectrum mostra a potência combinada dos dois canais, e L/R os sobrepõe separadamente. Clip acende quando uma amostra passa de 0 dBFS e fica aceso até você clicar nele. Ele mede enquanto a janela está aberta, ou enquanto o [painel da barra de menus](menu-bar-panel.md) o mostra, e o loudness integrado recomeça cada vez que a janela abre. Por padrão ele não tem saídas, então conecte-o como uma derivação a partir de qualquer pino. Para colocá-lo em linha, adicione saídas com Configure Audio I/O, e o áudio então passa por ele sem alteração. Sem latência. Mono ou estéreo.

## Estéreo (Stereo)

- **Pan:** posiciona uma entrada mono na saída estéreo, com uma lei de pan de 0, -3, -4,5 ou -6 dB no centro. Com uma entrada estéreo, definida em Configure Audio I/O, funciona como controle de balanço.
- **Stereo Utility:** troca esquerda e direita, soma mono, só esquerda ou só direita, e largura estéreo de 0 a 200%. Estéreo.
- **Mid/Side Encoder:** converte esquerda e direita em Mid no primeiro pino e Side no segundo. Estéreo.
- **Mid/Side Decoder:** converte Mid e Side de volta em esquerda e direita. Coloque um encoder e um decoder em volta de um processamento separado dos dois pinos. A ida e volta é bit a bit exata. Estéreo.

## Tempo e fase (Time and Phase)

- **Delay:** atraso em amostras inteiras de até 2 segundos, mostrado em amostras, milissegundos ou centímetros, para alinhar alto-falantes ou sincronizar áudio com vídeo. Alterá-lo durante a reprodução pode causar um clique breve. Multicanal.
- **Invert Phase:** inverte a polaridade de cada canal. Multicanal.

## Afinação (Tuning)

- **Tuner:** um afinador para guitarra, baixo e outros instrumentos, a partir de um captador ou de um microfone. Ele mostra o nome da nota que ouve, de A0 a C8, e quanto ela está desafinada em cents, centésimos de semitom. A leitura fica verde dentro de 1 cent. Ele lê a fundamental da corda, como outros afinadores, e mantém a última nota por 3 segundos depois que ela para. Ele mede enquanto sua janela está aberta ou enquanto o [painel da barra de menus](menu-bar-panel.md) o mostra, e não usa CPU fora disso.
  - O ponteiro encontra a nota e mostra mais ou menos quanto ela está desafinada. Uma marca fica por um instante onde o ataque começou, já que a corda soa mais aguda ao ser tocada e depois se acomoda. O anel em volta do ponteiro é um estroboscópio, para o último cent: fica parado quando a corda está afinada, e gira para a esquerda quando está baixa e para a direita quando está alta, mais rápido quanto mais desafinada.
  - O menu no canto superior esquerdo escolhe o que afinar. **Chromatic**, o padrão, lê a nota mais próxima. Escolha um instrumento e o Tuner lê a mais próxima das cordas dele, mostrando-as na parte de baixo. Os instrumentos incluem afinações de guitarra, guitarra de 7 cordas, baixo de 4, 5 e 6 cordas, ukulele, violino, viola, violoncelo e bandolim. **Custom Strings...** aceita sua própria afinação, por exemplo `D2 A2 D3 G3 A3 D4`, com um desvio em cents se quiser, como `G3-2`. Clique em uma corda para medir só contra ela, quando estiver tão desafinada que não é reconhecida como a certa. Clique de novo para voltar.
  - Cada corda é marcada em verde ou laranja conforme você afina. Uma marca some depois de 2 minutos sem tocar aquela corda, já que até lá ela pode ter desafinado. **Clear String Marks** no menu **...** apaga todas de uma vez, para recomeçar.
  - O menu ao lado define a referência, a altura de A4, de 415 a 466 Hz. **Learn from a Note** a define a partir de uma nota que você toca, para afinar com um piano ou outro instrumento. Toque qualquer nota e deixe soar.
  - **Check Intonation** no menu **...** verifica a oitavação de uma corda de guitarra. Toque uma corda solta e depois pressione a mesma corda na 12ª casa. Ele mostra quanto a nota pressionada se afasta de uma oitava acima da corda solta, e para que lado mover o rastilho. Depois de movê-lo, pressione a corda de novo para medir outra vez, ou toque outra corda solta para verificar essa. **Start Over** limpa a verificação, e **Done** volta ao afinador.
  - O menu **...** também tem os demais ajustes. **Temperament** oferece Equal, o padrão, e temperamentos históricos como Just, Quarter-Comma Meantone, Werckmeister III, Vallotti e Pythagorean. **Temperament's Key** define o tom em que eles se centram. **Capo or Tune Down** desloca as cordas em até 12 semitons, para um capotraste ou para afinar mais grave. **Listen To** escolhe qual canal de entrada ler, quando o Tuner tem mais de um. **Show Window When Muted** abre a janela quando o footswitch silencia e a fecha de novo quando você tira o silêncio.
  - O footswitch silencia a saída enquanto você afina, como o de um pedal afinador. Mapeie-o para um footswitch MIDI para afinar entre as músicas. Clique em **Tone** para ouvir a nota em que você está afinando, ou a corda escolhida, e afinar de ouvido. Ele toca mais ou menos no nível em que você vinha tocando, nunca acima de -21 dBFS, e para quando a janela é fechada.
  - Diminua a janela e ela mostra só a nota e uma barra, para um layout de palco. O painel mostra a nota e um ponto indicando quanto ela está desafinada. Clique na seta ao lado para ver um ponteiro e as cordas. O interruptor dele é o footswitch.
  - Sem latência: o áudio passa sem alteração, exceto quando silenciado. Mono na entrada e na saída por padrão. Adicione canais com Configure Audio I/O para ler uma entrada estéreo, ou remova a saída para usá-lo como derivação, como o Meter.

## Efeitos (Effects)

- **BBD Modulation:** um flanger, um chorus estéreo, um delay analógico e um vibrato, cada um modelado a partir do circuito de um pedal BBD (bucket-brigade delay) clássico dos anos 1980. Escolha um com os botões no topo.
  - **Flanger** tem os quatro controles do pedal. **Manual** define o atraso, de 6,4 ms até 0,5 ms. **Depth** define o quanto o LFO o varre; em 100%, Manual não tem efeito, como no pedal. **Rate** define a velocidade do LFO, de uma varredura a cada 14 segundos até 12 por segundo, e a varredura se estreita em velocidades altas. **Res** (ressonância) adiciona realimentação para um som metálico e ressonante. Perto do máximo, ela pode oscilar sozinha em atrasos curtos; então abaixe-a se ela assobiar.
  - **Chorus** tem **Rate**, de uma varredura a cada 3 segundos até quase 4 por segundo, e **Depth**, o quanto o LFO varre o atraso em torno de 5 ms. **Mode** define o que as duas saídas do pedal dão, à esquerda e à direita: em **I**, sinal seco mais chorus à esquerda e seco menos chorus à direita, para um chorus estéreo amplo que continua sendo um chorus normal em mono; em **II**, só o chorus à esquerda, para vibrato, e o sinal seco à direita. Os canais ímpares recebem a saída esquerda e os pares, a direita. **Width**, um acréscimo do Curve, define o quanto a esquerda e a direita se afastam: em 100%, o padrão, são as duas saídas do pedal; abaixe-o para aproximar a direita da saída esquerda, e em 0% os dois lados recebem a saída esquerda, como o pedal soa em um único amplificador.
  - **Analog Delay** tem **Repeat Rate**, o atraso de 300 ms até 20 ms, com a maior parte da mudança perto do máximo do botão, como no pedal; **Echo**, o nível dos ecos; e **Intensity**, quantas repetições há. Cada repetição é mais escura que a anterior. A partir de uns 90%, os ecos se acumulam e disparam sozinhos; então abaixe Intensity se isso acontecer. Como no pedal, um compansor mantém baixo o chiado do chip de atraso: você só o ouve por baixo dos ecos. Em atrasos longos, o chip também acrescenta um leve chiado metálico acima dos ecos, que o alto-falante de um amplificador de guitarra normalmente esconderia. **Smooth** o remove. O pedal não tem isso, então vem desligado por padrão.
  - **Vibrato** dá só o sinal processado: a afinação de todo o som oscila. **Rate** define a velocidade, de 2 a 14 oscilações por segundo, e a oscilação fica mais estreita em velocidades altas, como no pedal. **Depth** define o quanto a afinação oscila; perto do máximo fica muito profunda. **Rise Time** define quanto tempo o vibrato leva para chegar ao máximo cada vez que o efeito é ligado, de imediato até uns 3 segundos, como no pedal.
  - Os quatro têm **Drive**, que define com que força o sinal excita o circuito, para mais ou menos saturação, sem mudar o nível de saída. Mais alto comprime e colore mais o som, como uma guitarra com sinal forte no pedal; no chorus isso se ouve mais do que no flanger. **Noise** define o chiado do chip de atraso, de desligado, o padrão, até 0 dB, o nível do próprio pedal. O footswitch na janela faz o mesmo que o botão de bypass do próprio nó, e sua luz fica acesa enquanto o efeito está ligado.
  - Sem latência. Multicanal, com um único LFO ou clock para todos os canais, para que a imagem estéreo não se mova.
- **Phaser:** três phasers, cada um modelado no circuito de um pedal phaser clássico dos anos 1970. Escolha um com os botões no topo. Um phaser mistura o som com uma cópia que passa por uma cadeia de estágios passa-tudo, o que abre entalhes no espectro, e um LFO os move para cima e para baixo.
  - **JFET** tem quatro estágios, varridos por transistores, para uma varredura suave e vocal com dois entalhes. **Speed** ajusta o LFO, de uma varredura a cada 7 segundos até 8 por segundo, e a varredura fica mais estreita em velocidades altas, como no pedal. **Feedback** realimenta o último estágio no segundo, como na versão posterior do pedal, para uma varredura mais forte e marcada.
  - **Optical** tem dez estágios, seis deles varridos por resistores dependentes de luz, para cinco entalhes e um som rico e líquido. A varredura sobe rápido e desce devagar, porque os resistores demoram a se recuperar da luz. **Speed** ajusta o LFO, de uma varredura a cada 10 segundos até 10 por segundo. **Intensity** funciona como a chave do pedal: **1** uma varredura estreita, **2** uma larga, **3** e **4** o mesmo com realimentação.
  - **OTA** tem quatro estágios construídos com amplificadores de transcondutância, que acrescentam um pouco de aspereza a sinais fortes. **Rate** ajusta o LFO, de uma varredura a cada 11 segundos até 16 por segundo. **Color** realimenta a saída na entrada, para uma varredura profunda e ressonante, perto de assobiar. Como no pedal, também alarga a varredura e deixa o LFO cerca de um terço mais lento.
  - Os três têm **Drive**, que ajusta o quanto o sinal excita o circuito, sem mudar o nível de saída. Mais alto realça a aspereza dos transistores e amplificadores, principalmente no JFET. O footswitch na janela faz o mesmo que o botão de bypass do próprio nó, e sua luz fica acesa enquanto o efeito está ligado. Como nos pedais, o efeito soa mais alto que o som seco, até 6 dB nos picos entre os entalhes.
  - Sem latência. Multicanal, com um único LFO para todos os canais, para que a imagem estéreo não se mova.
- **Reverb:** uma reverberação estéreo suave para o dia a dia, de uma sala pequena a um grande salão, ajustada para sintetizadores e outros sons sustentados. A saída é estéreo, com entrada mono ou estéreo, então um sintetizador mono também ganha reverberação estéreo.
  - **Mix** define quanto de reverberação você ouve, do som seco a só reverberação. Quando o Reverb está em um ramo próprio, mixado de volta ao lado do som seco, coloque-o em 100%.
  - **Pre-delay** deixa um intervalo de até 250 ms antes de a reverberação começar, o que mantém claro o ataque de cada nota. **Size** define o tamanho do espaço, e **Decay** quanto tempo a reverberação leva para sumir, de 0,2 a 30 segundos (o tempo para cair 60 dB).
  - **Modulation** adiciona um movimento lento à cauda, que suaviza o som metálico. Abaixe-o se notas sustentadas oscilarem na afinação.
  - **Low Cut** e **High Cut** filtram o que entra na reverberação. **Low Decay** e **High Decay** definem por quanto tempo os graves, abaixo de cerca de 200 Hz, e os agudos, acima de cerca de 4 kHz, soam, como fração de Decay. Um Low Decay mais baixo evita que o baixo e os pads fiquem embolados, e um High Decay mais baixo dá uma cauda mais escura e suave. **Width** estreita a reverberação, do estéreo completo ao mono.
  - **Freeze** congela a reverberação como está, enquanto estiver ligado, e não deixa entrar nada novo, para um drone ou pad sob o que você toca. O footswitch na janela faz o mesmo que o botão de bypass do próprio nó, e sua luz fica acesa enquanto o efeito está ligado. Ao ser ligado de novo, o Reverb começa sem cauda.
  - Sem latência. Usa muito pouca CPU, e quase nenhuma enquanto não há som.
- **Saturation:** saturação de fita (Tape), transformador (Transformer) e válvula (Tube). Escolha uma com os botões no topo. A fita segue o modelo de fita analógica de Jatin Chowdhury, e a válvula o Airwindows Tube2 de Chris Johnson.
  - **Tape** modela a histerese magnética da fita, que arredonda e comprime os picos com harmônicos principalmente ímpares, e depois a cabeça de reprodução. **Saturation** baixa o nível em que a fita satura, para que comprima mais cedo. **Bias** ajusta a polarização da fita: mais alto é mais limpo; mais baixo alarga a histerese para um som mais áspero, e abaixo de cerca de 25% os sons baixos somem, como numa fita subpolarizada. **Speed** ajusta a velocidade da fita, 7,5, 15 ou 30 polegadas por segundo: mais lenta perde mais agudos e baixa o head bump, um leve reforço de graves de cerca de 3 dB (38, 76 ou 152 Hz).
  - **Transformer** modela o núcleo de um transformador, que satura primeiro nos graves, e mais quanto mais graves forem, com harmônicos ímpares que encorpam o grave enquanto médios e agudos continuam limpos. **Core Size** ajusta quão cedo o núcleo satura: um pequeno satura mais cedo e mais acima, e afina um pouco os graves profundos, como os transformadores pequenos; um grande continua limpo até ser bem exigido.
  - **Tube** é um estágio de pré-amplificador valvulado, com harmônicos pares para um som quente e encorpado. **Character** ajusta quão cedo e quão suavemente ele satura: mais alto satura mais cedo e acrescenta mais harmônicos pares. Muito exigido, arredonda suavemente em vez de cortar.
  - Os três têm **Drive**, de −24 a +24 dB, que ajusta com que força o sinal excita o modelo. O nível é igualado: um sinal a −12 dBFS sai no mesmo nível com qualquer Drive, então as partes fortes são comprimidas e as fracas sobem. O footswitch na janela faz o mesmo que o botão de bypass do próprio nó, e sua luz fica acesa enquanto o efeito está ligado.
  - 4 amostras de latência, iguais para todos os modelos: eles rodam a 8 vezes a taxa de amostragem, para que a distorção não se dobre de volta como tons inarmônicos. O Curve compensa isso, e o Bypass mantém o mesmo atraso para que o tempo não se desloque. Multicanal, cada canal saturado separadamente. Tape é o que mais usa CPU dos três.
- **Tremolo:** três tremolos, cada um modelado no circuito de um tremolo clássico: um pedal dos anos 1990 e dois amplificadores dos anos 1960. Escolha um com os botões no topo. Um tremolo sobe e desce o nível, com um LFO.
  - **VCA** é o pedal, de uma pulsação suave a um corte seco. **Rate** ajusta o LFO, de cerca de uma vez por segundo até 13 vezes por segundo. **Wave** ajusta sua forma: no mínimo, um triângulo, para uma pulsação suave e uniforme; ao subir, o triângulo é ceifado em direção a uma onda quadrada, que mantém o nível alto na maior parte de cada ciclo e corta uma breve falha no som, como no pedal. **Depth** ajusta o quanto o nível cai: em 0% não há tremolo, em 100% as quedas chegam quase ao silêncio. Como no pedal, o grave mais profundo, abaixo de cerca de 85 Hz, fica um pouco mais leve com o efeito ligado.
  - **Optical** é o tremolo de um amplificador de meados dos anos 1960: uma lâmpada neon pisca uma vez por ciclo sobre um resistor dependente de luz, que puxa o nível para baixo. O nível cai rápido a cada piscada e volta mais devagar enquanto o resistor se recupera, para uma pulsação profunda. **Speed** ajusta o LFO, de cerca de 4 a 12 vezes por segundo. Em velocidades altas o resistor não se recupera totalmente entre as piscadas, e o tremolo fica mais raso, como no amplificador. **Intensity** ajusta o quanto o nível é puxado para baixo.
  - **Harmonic** é o tremolo harmônico de um amplificador do início dos anos 1960: divide o som em graves e agudos, e sobe um enquanto desce o outro, para um movimento mais suave e envolvente em vez de uma pulsação. **Speed** ajusta o LFO, de cerca de 3 a 9 vezes por segundo; a oscilação fica mais estreita em velocidades altas, como no amplificador. **Intensity** ajusta o quanto as bandas sobem e descem; a maior parte da mudança fica no último quarto do botão. **Drive** ajusta o quanto o sinal excita a válvula, de −24 a +6 dB, sem mudar o nível: mais alto acrescenta calor e compressão, e estreita a oscilação. Como no amplificador, os médios onde as bandas se cruzam, por volta de 400 Hz, ficam mais baixos que os graves e os agudos, mesmo com Intensity em 0.
  - Nos três, o nível nunca passa do som seco, exceto as bandas do Harmonic no alto da oscilação.
  - **Sync**, um acréscimo do Curve, tira a velocidade do andamento do preset: a velocidade vira uma figura musical, de semibreve a fusa, com figuras pontuadas e tercinas. Enquanto o transporte toca, o LFO acompanha o tempo: em cada pulso da figura, o nível do VCA e do Optical está no alto, e os agudos do Harmonic estão mais fortes. Os osciladores dos amplificadores correm livres, como nos amplificadores, então o Sync ajusta a velocidade deles e os traz suavemente para o pulso: iniciados no pulso, ficam no tempo desde o começo; senão, se acertam em poucos segundos. Uma figura mais rápida ou mais lenta do que o circuito alcança fica na sua velocidade máxima ou mínima, e o mostrador abaixo dos botões avisa; o LFO então corre livre.
  - O mostrador abaixo dos botões mostra a velocidade atual do LFO. O footswitch na janela faz o mesmo que o botão de bypass do próprio nó, e sua luz fica acesa enquanto o efeito está ligado. Ao ligar, ou ao trocar de modelo, o LFO recomeça no alto do seu ciclo.
  - Sem latência. Multicanal, com um único LFO para todos os canais, para que a imagem estéreo não se mova. Harmonic é o que mais usa CPU dos três.

## Gravação e reprodução (Record and Play)

### Audio Recorder

Grava o que você conectar a ele. Multicanal. Clique no botão de gravação para iniciar e parar. A janela mostra o tempo e uma forma de onda rolando enquanto ele grava.

- **Name:** o nome das gravações. Com um nome, como Verse, elas são numeradas Verse 1, Verse 2 e assim por diante. Sem nome, elas se chamam Curve Recording seguido da data e da hora.
- **Format:** WAV 16-bit, WAV 24-bit, WAV 32-bit Float, FLAC 16-bit, FLAC 24-bit ou AIFF 24-bit. O FLAC é sem perdas e tem cerca de metade do tamanho do WAV. Os formatos de 16 e 24 bits recebem dither, então os sons mais baixos se dissolvem em um chiado leve e constante em vez de ficarem granulados, e o silêncio continua totalmente silencioso.
- **Normalize:** salva cada gravação com o pico mais alto em −1 dBFS, aumentando ou diminuindo o volume. O Curve grava primeiro em um arquivo oculto e, quando para, salva a gravação no formato escolhido, enquanto a janela mostra Normalizing. Uma gravação em silêncio não é aumentada. Se uma gravação não puder ser normalizada, por exemplo porque o disco está cheio, ela é mantida como foi gravada, como um arquivo WAV 32-bit Float com (not normalized) no nome, e a janela mostra Not normalized. O mesmo acontece, na próxima vez que o Curve abrir, com uma gravação que ele estava gravando ou normalizando quando foi fechado inesperadamente.
- **Pre-roll:** Off, ou os 10, 30 ou 60 segundos antes de Record. O Curve então guarda o último minuto do que ouve, então, se você tocar algo de que gosta antes de pressionar Record, a gravação ainda inclui esse trecho.
- **Start on sound, stop after:** grava sozinho, começando quando o som começa, incluindo o pre-roll, e parando após o tempo de silêncio escolhido, de 2 a 60 segundos.

A última gravação aparece na parte de baixo. Clique duas vezes nela para abri-la, arraste-a para outro app, ou clique nela com o botão direito para abri-la, mostrá-la no Finder, renomeá-la ou movê-la para o Lixo. Clique em Show in Finder para vê-la na pasta de gravações.

As gravações são salvas na Mesa, ou na pasta escolhida nas Preferences, na aba Files. Se uma gravação não puder ser gravada, por exemplo porque o disco está cheio, ela para e mostra Recording failed, com o motivo quando você aponta para a mensagem. Se uma não puder começar, por exemplo porque a pasta dela sumiu, ele avisa, e Start on sound espera até você desativá-lo e ativá-lo de novo.

### Looper

Faz loop do que entra, como um pedal de looper. Estéreo. Mapeie os botões dele para footswitches com o [MIDI Learn](midi-control.md) para tocá-lo sem as mãos.

- **O botão principal** grava, fecha o loop e o reproduz, faz overdub sobre ele e o reproduz de novo, nessa ordem. Ele mostra o que vai fazer em seguida.
- **Stop** para o loop. Mapeado para um controlador, também reproduz de novo um loop parado. **Undo** desfaz o último overdub, e Redo o refaz. **Clear** apaga o loop.
- **Start:** se a primeira gravação começa imediatamente (Immediately), após uma contagem de um compasso no tempo e na fórmula de compasso do preset (After a 1-Bar Count-in), ou quando o som entra (When Sound Starts).
- **Sync to Tempo:** arredonda o primeiro loop para um número inteiro de compassos no [tempo e fórmula de compasso](editor.md) do preset.
- **Loop Volume:** o volume com que o loop toca.
- **Older Layers:** quanto do que já existe cada overdub mantém, de 100% para baixo. Valores menores deixam as camadas mais antigas sumirem aos poucos.
- **Reverse** e **Half Speed:** tocam o loop ao contrário ou na metade da velocidade, uma oitava abaixo.
- **Fade Out on Stop:** Stop faz um fade out do loop ao longo de 3 segundos. Pressione Stop de novo para parar na hora.
- **Save as File...:** salva o loop como um arquivo WAV de 24 bits. Os loops não são salvos com os presets.

Em uma janela menor, o Looper mantém os controles que você usa para tocar e mostra quantas opções couberem, começando por Loop Volume e Start.

Um loop pode ter até 60 segundos.

### Player

Reproduz arquivos de áudio de uma playlist, como backing tracks. Ele só tem saídas, como um instrumento, então conecte-o ao nó Audio Output junto com o resto do seu áudio. Estéreo, ou mono com os dois lados da faixa mixados.

- Clique em Add..., ou arraste arquivos para a janela dele, para adicionar arquivos WAV, AIFF, FLAC, MP3, M4A, AAC, CAF ou Ogg. Arraste as faixas para reordená-las.
- Use os botões de play/pause, stop, anterior e próxima, e clique na forma de onda para avançar ou voltar na faixa.
- O menu acima da playlist define o que acontece quando uma faixa termina: Stop at End, Play Next Track ou Repeat Track.

A playlist e a faixa atual são salvas com o preset. Defina o Player como Vary by Scene para dar a cada [cena](presets.md) a sua. Add... abre sua pasta Música, ou a pasta escolhida nas Preferences, na aba Files.

### Metronome

Dá um clique em cada tempo enquanto o transporte toca, no tempo e na fórmula de compasso do preset, com o primeiro tempo de cada compasso mais agudo. Como o Player, ele só tem saídas, então conecte-o ao nó Audio Output para ouvi-lo. Conecte-o só a algumas saídas, como as dos seus in-ears ou fones de ouvido, para manter o clique fora da mixagem principal.

A janela dele mostra os tempos do compasso, com o tempo atual aceso, e tem o [tempo e transporte](editor.md), então você pode iniciá-lo e pará-lo ali.

- **Volume:** o volume do clique.
- **Clicks:** em todos os tempos enquanto o transporte toca (Continuous), ou só no primeiro compasso depois que ele começa (Count-in (First Bar Only)). Depois de uma contagem, a janela mostra Count-in complete.
- **Accent First Beat:** o primeiro tempo de cada compasso soa mais agudo. Desativado, todos os tempos soam iguais.

O transporte começa do início do compasso 1, então o primeiro clique é o primeiro tempo de um compasso. Em uma janela pequena, o Metronome mostra só os tempos e o transporte.

## Controles com MIDI Learn

Consulte [Controle MIDI](midi-control.md) para ver o que cada plug-in disponibiliza.
