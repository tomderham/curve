# Loops

Construa uma parte ao vivo com o Looper, ou toque loops das suas próprias pastas com o Loop Player.

## Looper

Faz loop do que entra, como um pedal de looper. Estéreo. Mapeie os footswitches dele para footswitches de verdade com o [MIDI Learn](midi-control.md) para tocá-lo sem as mãos.

![O Looper, com um loop pronto para tocar](images/looper@2x.png)

A janela dele é organizada como um pedal: uma tela que mostra o que o Looper está fazendo e o loop, com o ponto onde está tocando; knobs; e uma fileira de footswitches, que agem quando você pressiona, não quando solta.

- **O footswitch principal** grava, fecha o loop e o reproduz, faz overdub sobre ele e o reproduz de novo, nessa ordem. O nome dele diz o que vai fazer em seguida, e a luz mostra o que o loop está fazendo: vermelha gravando, amarela no overdub, verde tocando, piscando enquanto espera para gravar.
- Enquanto grava ou faz overdub, a tela mostra REC. No overdub, ela também sombreia a parte do loop já gravada por cima.
- **Play Once** reproduz o loop uma vez desde o início e depois para. Pressione de novo enquanto ele toca para recomeçá-lo, para gaguejos e frases repetidas. Durante a gravação, fecha o loop e o reproduz uma vez. Um overdub enquanto ele toca faz o loop voltar a se repetir.
- **Stop** para o loop. Durante a gravação, fecha o loop e o reproduz, como o footswitch principal. Mapeado para um controlador, também reproduz de novo um loop parado.
- **Undo** tira o último overdub do loop, e **Redo** o coloca de volta. A tela diz qual dos dois aconteceu, já que o loop pode parecer igual.
- **Clear** apaga o loop.
- **On** liga e desliga o Looper, como o bypass do Curve. Em bypass, ele fecha uma gravação ou overdub em andamento, para o loop e o mantém, e deixa passar o que entra. Os outros footswitches não fazem nada até ele ser ligado de novo.
- **Loop Volume:** o volume com que o loop toca.
- **Older Layers:** quanto do que já existe cada overdub mantém, de 100% para baixo. Valores menores deixam as camadas mais antigas sumirem aos poucos.
- **Reverse** e **Half Speed:** tocam o loop ao contrário ou na metade da velocidade, uma oitava abaixo. Com Half Speed ligado enquanto você grava o primeiro loop, ele grava à meia velocidade: o loop pode ser duas vezes mais longo, toca como você tocou, e com Half Speed desligado toca duas vezes mais rápido, uma oitava acima. Como uma fita mais lenta, e como nos pedais de looper, o Half Speed não mantém a afinação.

Abaixo do painel:

- **Start:** se a primeira gravação começa imediatamente (Immediately), após uma contagem de um compasso no tempo e na fórmula de compasso do preset (After a 1-Bar Count-in), ou quando o som entra (When Sound Starts).
- **Sync to Tempo:** arredonda o primeiro loop para um número inteiro de compassos no [tempo e fórmula de compasso](editor.md) do preset.
- **Fade Out on Stop:** Stop faz um fade out do loop ao longo de 3 segundos. Pressione Stop de novo para parar na hora.
- **Save as File...:** salva o loop como um arquivo WAV de 24 bits. Os loops não são salvos com os presets.
- **Load File...:** carrega um arquivo de áudio, por exemplo um loop que você salvou, como o loop, no lugar do que está lá. Você também pode soltar o arquivo na janela. Se já houver um loop, ele pergunta antes. O loop carregado fica parado, pronto para tocar. De um arquivo mais longo, só os primeiros 60 segundos são carregados.

Em uma janela menor, o Looper mantém a tela e os footswitches, depois os knobs, e deixa de fora o que fica abaixo do painel.

Um loop pode ter até 60 segundos, ou 120 segundos gravado à meia velocidade.

## Loop Player

Toca loops das suas próprias pastas, como loops de bateria e riffs, no ritmo do [tempo e do transporte](editor.md) do preset. Ele muda o tempo de um loop sem mudar a altura: os loops de bateria são fatiados e os loops tonais são esticados. Como o Player, ele só tem saídas, então conecte-o ao nó Audio Output junto com o resto do seu áudio. Estéreo.

Para adicionar loops, clique em **Folders** e depois em **Add Folder...**. Ele encontra os arquivos WAV e AIFF na pasta e nas pastas dentro dela, e nunca os altera. **Rescan All** procura arquivos novos, alterados ou removidos.

O tempo, o tom e o tipo de um loop vêm dos nomes do arquivo e das pastas, e depois das informações salvas no arquivo. O que ainda faltar é deduzido do som. Duas opções em **Folders** acrescentam outras fontes:

- **Use Logic Pro's loop analysis where it has one:** pega tempos, tons e etiquetas do Logic Pro, para pastas que também estejam na biblioteca de loops dele. O Curve apenas os lê.
- **Use the system's music analysis for tempos and keys names don't give:** confere os tempos e tons deduzidos do som. É mais lento e exige o macOS 27 ou posterior.

Para escolher e tocar loops:

- Busque pelo nome, ou use os botões e menus para mostrar só um tipo, tempo, tom ou pack (uma pasta dentro da que você adicionou). Clique no título de uma coluna para ordenar por ela. **Loops** deixa de fora os arquivos que o Curve não consegue identificar como loops, a menos que os nomes ou os próprios arquivos indiquem um tempo; **One-shots** mostra só esses, e **Loops and one-shots** mostra os dois.
- A segunda fileira de botões mostra só um gênero, que vem dos nomes do pack e das pastas do loop. **No Genre** mostra os loops cujos nomes não indicam nenhum. Para definir o gênero de um pack inteiro, clique com o botão direito em um dos loops dele. **New Genre...**, no mesmo menu, adiciona um seu, que você pode renomear ou apagar clicando nele com o botão direito na fileira. Em uma janela estreita, deslize qualquer uma das fileiras para o lado para ver o resto.
- Clique na estrela ao lado de um loop para adicioná-lo aos seus favoritos. **★ Favorites** mostra só esses.
- Clique em um loop para tocá-lo. As setas para cima e para baixo escolhem então os que estão acima e abaixo, e os tocam se houver um loop tocando. O botão redondo **Play**, ou a barra de espaço, toca ou pausa o loop mostrado ao lado, e o retoma do mesmo ponto. Se o transporte estiver tocando, o loop volta no tempo dele. O botão quadrado para o loop e volta ao início.
- Com o transporte parado, um loop começa na hora, no tempo do preset. Quando o transporte começa, o loop recomeça do compasso 1, e quando o transporte para, o loop também para.
- **Launch** define quando o próximo loop começa: no próximo compasso (Bar), na próxima batida (Beat) ou na hora (Immediately).
- **Slots** mostra oito espaços para deixar loops prontos. Clique em um espaço vazio para guardar nele o loop escolhido, com a altura, a velocidade e o trecho que você ajustou, ou arraste um da lista. Clique em um espaço ocupado para tocá-lo ou parar. Cada espaço tem seu próprio volume e seus próprios ajustes. Clique com o botão direito em um espaço para abrir o menu dele. As setas ao lado dos espaços tocam o anterior ou o próximo. Para tocar os espaços com pads ou footswitches MIDI, clique em cada um durante o [MIDI Learn](midi-control.md). **Empty** esvazia todos os espaços.

Os controles no topo agem no loop mostrado ali, que é o que está tocando ou o último que você escolheu:

- Arraste sobre a forma de onda para tocar só um trecho do loop, de batida a batida. Arraste o trecho para movê-lo, ou as bordas para mudar o tamanho. Clique duas vezes para voltar ao loop inteiro. Para posicioná-lo fora das batidas, segure a tecla Option enquanto arrasta, ou aponte para a forma de onda e escolha em **Snap** um passo mais fino, ou Off. Se o Curve não souber o tempo do loop, não há batidas em que se encaixar: clique com o botão direito na forma de onda e escolha **Set Length to Snap**.
- **Pitch** desloca a altura em até 12 semitons para cima ou para baixo: clique em **−** ou **+**, arraste a barra ou clique no número para digitar outro. A barra menor a afina em cents. Clique duas vezes em qualquer uma delas para voltar a 0.
- **Match Key** ajusta a altura à música. Escolha o tom da música, e os loops tonais passam para esse tom, deslocando-se em até seis semitons. Um loop menor em uma música maior passa para a relativa menor. Em um loop de bateria, é **Tune Kick**, que define a nota em que os bumbos são afinados. **Original** deixa este loop na própria altura, não importa o que os outros façam.
- **Sync** o toca no tempo do preset. **½×** o toca na metade do tempo, **2×** no dobro e **1×** normalmente. Se o Curve não souber o tempo do loop, ele pergunta a duração.
- **Free** o toca em qualquer velocidade, de 50% a 200%, sem mudar a altura. Arraste a barra, ou clique no número para digitar um tempo. Clique duas vezes nela, ou clique em **1×**, para voltar ao tempo do próprio loop.
- Se o Curve leu errado o tempo de um loop, clique com o botão direito nele na lista e escolha a duração em **Length**, ou então **Halve the Tempo** ou **Double the Tempo**. O Curve se lembra da mudança, e o arquivo continua como estava.

Os espaços, seus ajustes e Launch são salvos com o preset.
