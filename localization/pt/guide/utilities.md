# Utilitários

## Gain

Ajuste de volume de -96 dB a +24 dB, com um botão de mute. Multicanal. 0 dB fica no meio do botão giratório. Para mais ganho, adicione um segundo nó Gain.

## Meter

Mostra uma de cinco visualizações do que você conectar a ele. Mono ou estéreo, sem latência.

- **Levels** mostra RMS, com média de cerca de 300 ms (uma senoide marca 3 dB abaixo do pico), true peak em dBTP, fator de crista e correlação estéreo, em que +1 é mono e -1 é fora de fase. O fator de crista é quanto o pico fica acima do RMS nos últimos 3 segundos, então a compressão o reduz.
- **VU** mostra medidores de ponteiro com subida de 300 ms, e você pode escolher o nível que marca 0 VU: -20, -18, -14 ou -10 dBFS.
- **Loudness** mostra LUFS momentâneo, de curto prazo e integrado (ITU-R BS.1770 / EBU R128), com o histórico do último minuto. Também mostra, desde a última reinicialização, a faixa de loudness em LU (EBU Tech 3342; dê a ela cerca de um minuto), quanto o pico fica acima do loudness integrado e o true peak mais alto.
- **Spectrum** mostra a potência combinada dos dois canais. O menu ao lado de Clip pode mostrar, em vez disso, os canais esquerdo e direito separadamente, ou um espectrograma: os últimos 20 segundos, com o nível como cor.
- **Stereo** mostra um vetorscópio, a correlação em cada frequência e o balanço entre esquerda e direita. No vetorscópio, mono é uma linha vertical, e um som amplo se espalha para os lados. As frequências abaixo da linha do meio estão fora de fase, então ficam mais baixas em mono.

Para comparar dois sons, como uma fonte com e sem os seus plug-ins, clique em **Compare**. Isso adiciona uma segunda entrada, **B** (pinos 3-4), e cada visualização mostra as duas. O Curve compensa qualquer diferença de latência.

- A linha inferior diz quanto B está mais alto que A, medido só enquanto os dois têm som.
- **Match Levels** desenha as curvas de B em Loudness e Spectrum como se B fosse tão alto quanto A. Os números continuam como medidos.
- Spectrum também mostra a diferença entre os dois, com a média do tempo que você escolher ao lado de Match Levels. Para comparar duas gravações diferentes, escolha 5 minutos. Reset recomeça as médias.
- Clique em **Compare** de novo para remover B e as conexões dele.

Clip acende por 5 segundos quando uma amostra passa de 0 dBFS e depois fica com o contorno vermelho até você clicar nele. O Meter só mede quando a janela dele está aberta, ou quando o [painel da barra de menus](menu-bar-panel.md) o mostra. O loudness integrado recomeça cada vez que a janela abre.

Por padrão ele não tem saídas, então conecte-o como uma derivação a partir de qualquer pino. Para colocá-lo em linha, adicione saídas com Configure Audio I/O, e o áudio então passa por ele sem alteração. Na comparação, só A passa.

## A/B Switch

Alterna entre plug-ins ou cadeias, para compará-los ou para mudar de som dentro de um mesmo preset. Cada troca faz um crossfade de 5 ms, então não estala, e o Curve compensa qualquer diferença de latência, então as entradas ficam em sincronia. Mono ou estéreo.

Para mostrar só um botão grande, que passa para a próxima opção, clique com o botão direito no fundo da janela e escolha **Live Controls**. Ela continua assim em qualquer tamanho.

Há dois no menu.

**A/B Switch (Inputs)** toca uma de suas entradas. Ligue a mesma fonte a cada uma, passando pelos próprios plug-ins.

- Clique no botão de uma entrada, ou pressione a letra dela (ou 1 a 4) com a janela à frente. Espaço volta à anterior, para alternar entre duas.
- As entradas são **A** (pinos 1-2) e **B** (pinos 3-4). Clique em **3** ou **4** na janela para adicionar **C** (5-6) e **D** (7-8). Remover uma entrada remove só as conexões dela.
- O que está mais alto costuma parecer melhor, então clique em **Match Levels** e toque por alguns segundos para comparar de forma justa. Ele abaixa as entradas mais altas até a mais baixa, em até 24 dB, e as mantém assim. Clique de novo para desfazer. Se depois você mudar um nível dentro de uma cadeia, iguale outra vez.
- Em bypass, A toca.

**A/B Switch (Outputs)** envia sua única entrada para uma de suas saídas, de **A** a **D**, e as outras recebem silêncio.

- Para manter um delay ou reverb soando ao trocar de cadeia, passe cada saída pela própria cadeia e depois ligue as duas cadeias à mesma entrada adiante.
- Ou alterne entre destinos, como seus alto-falantes e seus fones de ouvido, com Headphone Crossfeed só no caminho dos fones.
- Em bypass, todas as saídas recebem a entrada.

Para os dois:

- Para alternar por um controlador MIDI, mapeie **Select** com [MIDI Learn](midi-control.md).
- Clique duas vezes ou com o botão direito em um botão para dar um nome a ele, como Clean ou Lead, que também aparece nos pinos. Apague o nome para voltar à letra. As teclas continuam as mesmas.
- Reduzida, a janela vira um único botão que mostra a escolha atual. Clique nele para ir para a próxima.
- Para inverter um deles depois, clique com o botão direito no nó e selecione Configure Audio I/O. Remova barramentos com **-** até que o lado que alterna tenha um, e depois adicione-os do outro lado com **+**. Isso desconecta todos os pinos dele, então conecte-os de novo.

## Matrix Convolver

Toca um conjunto de respostas ao impulso (IRs), cada uma de uma entrada para uma saída, por exemplo para corrigir uma sala com vários alto-falantes e subwoofers. De 1 a 16 entradas e saídas, definidas separadamente, sem latência. Para uma caixa ou um reverb, use o [IR Loader](amps-and-cabinets.md).

Um arquivo de texto lista as IRs, no formato `.conf` do jconvolver, que outros programas podem escrever. Clique em **Open...** ou solte o arquivo na janela. Solto no editor, ele cria um novo Matrix Convolver. Este envia dois alto-falantes também para um subwoofer compartilhado:

```
/convolver/new 2 3 256 65536
/impulse/read 1 1 1 0 0 0 1 left.wav
/impulse/read 1 3 0.5 0 0 0 1 left-to-sub.wav
/impulse/read 2 2 1 0 0 0 1 right.wav
/impulse/read 2 3 0.5 0 0 0 1 right-to-sub.wav
```

- **/convolver/new** dá o número de entradas e de saídas. O Curve ignora os dois números seguintes.
- **/impulse/read** adiciona uma IR: sua entrada, saída, ganho, atraso, deslocamento, comprimento, canal no arquivo e arquivo. Tudo é contado a partir de 1. O ganho é um multiplicador, não em dB. O atraso, o deslocamento (quanto pular do início do arquivo) e o comprimento são em amostras do arquivo, e um comprimento de 0 é o arquivo inteiro. IRs para a mesma saída são somadas.
- **/impulse/dirac** passa uma entrada para uma saída sem IR: entrada, saída, ganho e atraso. **/impulse/copy** usa uma IR de novo: entrada, saída, e a entrada e a saída a copiar.
- **/cd** dá a pasta das IRs, a partir da pasta do próprio arquivo `.conf`, onde elas são procuradas caso contrário. Linhas que começam com # são comentários.

Cada IR toca no nível do seu arquivo, sem nada cortado. Uma com outra taxa de amostragem é convertida, e a janela avisa.

- O primeiro arquivo que você abre dá ao nó os canais necessários. Se outro depois precisar de mais, a janela tem um botão **Add Channels**. Você também pode defini-los com Configure Audio I/O.
- Sem arquivo aberto, ou com um erro no arquivo, uma IR faltando ou canais de menos, ele fica em silêncio em vez de passar som sem correção aos seus alto-falantes. A janela diz o que está errado, e em qual linha.
- O botão de energia desliga a correção: cada entrada passa então sem alteração para a saída de mesmo número. Tenha cuidado se um alto-falante ou subwoofer depende das IRs como crossover.
- O preset salva onde o arquivo está, não as IRs. Clique em **Reload** depois de alterá-las. Defina-o como Vary by Scene para dar a cada [cena](presets.md) seu próprio arquivo; mudar de cena faz um crossfade de um conjunto inteiro para o outro.

## IR Capture

Cria uma resposta ao impulso (IR) de outros plug-ins, para o [IR Loader](amps-and-cabinets.md) tocar no lugar deles, por exemplo para usar o som de um plug-in de caixa com menos CPU, ou sem o plug-in.

1. Conecte as saídas do IR Capture ao primeiro plug-in, e as saídas do último plug-in de volta às entradas do IR Capture. Os plug-ins podem continuar conectados como estão, e seguem tocando.
2. Escolha os canais e clique em **Capture**. Um som de teste passa por cópias dos plug-ins, com os ajustes atuais, então você não o ouve.
3. Clique em **Save...** e depois em **Open in IR Loader** para adicionar um IR Loader com a IR.

- **Mono** captura a saída esquerda. **Mono to Stereo** captura as duas saídas, com o mesmo som nas duas entradas, por exemplo para uma guitarra em um reverb estéreo. **Stereo** captura também o que passa de um lado para o outro, como em um reverb ou crossfeed.
- Uma IR contém só o que é igual em qualquer nível e a qualquer momento: EQ, caixas, reverb e ecos. Ela não pode conter distorção, compressão nem movimento, como o de um chorus. O IR Capture mede no nível em que os plug-ins menos distorcem, e a janela avisa se uma IR não consegue reproduzi-los com precisão.
- A latência que os plug-ins informam é deixada de fora. Um EQ de fase linear tem som antes do seu pico, que é mantido, e a janela diz quanta latência isso acrescenta.
- O arquivo é um WAV de 32 bits em ponto flutuante na taxa de amostragem da sessão, de até 30 segundos, tão alto quanto os plug-ins. Open in IR Loader desliga o [Auto Level](amps-and-cabinets.md) para que continue assim.
- Plug-ins silenciados são deixados de fora, e nada conectado de fora do loop é ouvido. Ele não captura Looper, Loop Player, Player, Metronome ou Audio Recorder, nem hardware.

## NAM Capture

Cria um modelo NAM de outros plug-ins, para o [NAM Loader](amps-and-cabinets.md#nam-loader) tocar no lugar deles, principalmente para usar menos CPU: um modelo usa cerca de um décimo do que o Guitar Amp usa. O modelo é criado no seu Mac, que precisa ter um chip da Apple.

1. Conecte a saída do NAM Capture ao primeiro plug-in, e a saída do último plug-in de volta à entrada do NAM Capture. Os plug-ins podem continuar conectados como estão, e seguem tocando.
2. Clique em **Capture...** e escolha onde salvar o modelo. Um som de teste passa por cópias dos plug-ins, então você não o ouve, e depois o modelo é treinado com o resultado. Isso leva vários minutos, por exemplo cerca de 8 em um M4 Pro. Enquanto isso, você pode fechar a janela ou carregar outro preset: qualquer NAM Capture mostra em que ponto está.
3. A janela diz o quanto o modelo se aproxima dos plug-ins. Clique em **Open in NAM Loader** para adicionar um NAM Loader com o modelo, tão alto quanto eles.

- Um modelo serve para amplificadores, pedais e outras distorções. Deixe a caixa de fora e use um [IR Loader](amps-and-cabinets.md#ir-loader) para ela: uma IR a reproduz com exatidão.
- Ele não pode conter reverb, delay nem movimento, como o de um tremolo ou chorus. Se encontrar algo assim, pergunta antes de treinar.
- É mono, então basta um cabo em cada sentido. O som de teste vai para os dois lados de uma entrada estéreo, e se as duas saídas de um plug-in estiverem conectadas de volta, só a esquerda é capturada.
- Ele contém os plug-ins com os controles como estão agora. Para outros ajustes, capture de novo.
- Os plug-ins do próprio Curve são capturados com Oversampling em High, qualquer que seja o ajuste.
- O treino usa o processador gráfico. Se o áudio já tem falhas, elas podem piorar enquanto isso.
- Plug-ins silenciados são deixados de fora. Ele não captura Looper, Loop Player, Player, Metronome ou Audio Recorder, nem hardware.

### Usar menos CPU para um amplificador

1. Desligue o reverb e o tremolo do amplificador. Se você os usa, adicione um [Reverb](delay-and-reverb.md) ou [Tremolo](modulation-and-filters.md) depois dele.
2. Salve o preset com um novo nome, para que o que tem o amplificador fique como está.
3. Capture só o amplificador, sem a caixa.
4. Clique com o botão direito no amplificador e escolha NAM Loader em **Replace With**, que mantém as conexões. Abra nele o modelo e ajuste **Output Mode** para **Raw**.

Para mudar os ajustes do amplificador depois, volte ao primeiro preset e capture-o de novo. Para baixo e para tocar suave, experimente antes o Oversampling em Low no amplificador: ali ele fica mais perto de High do que um modelo.

## Sample Delay

Atraso em amostras inteiras de até 2 segundos, mostrado em amostras, milissegundos ou centímetros, para alinhar alto-falantes ou sincronizar áudio com vídeo. Alterá-lo durante a reprodução pode causar um clique breve. Multicanal.

## Invert Phase

Inverte a polaridade de cada canal. Multicanal.

## Mid/Side Encoder

Converte esquerda e direita em Mid no primeiro pino e Side no segundo. Estéreo.

## Mid/Side Decoder

Converte Mid e Side de volta em esquerda e direita. Coloque um encoder e um decoder em volta de um processamento separado dos dois pinos. A ida e volta é bit a bit exata. Estéreo.
