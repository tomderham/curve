# Ferramentas e reprodução

## Ferramentas (Tools)

As ferramentas não têm áudio, só uma janela: o Transport, o Score Viewer e o Music Remote. Elas aparecem primeiro em Curve Plug-ins e, no editor, aparecem como chips em uma faixa no topo, fora do fluxo do sinal, em vez de nós a conectar. Clique duas vezes em um chip, ou clique no botão de janela dele, para abrir sua janela, e clique no botão de novo para fechá-la. Clique nele com o botão direito para ter as mesmas opções de um nó. Um preset tem no máximo uma de cada: escolher uma que ele já tem, que fica marcada no menu, traz a janela dela para a frente. O [painel da barra de menus](menu-bar-panel.md) pode ter um botão para cada uma, na seção Tools, que fica desativada até você ativá-la em Preferences > Menu Bar.

### Transport

O tempo, a fórmula de compasso, Tap e Play/Stop do preset, além de Mono, Dim, Mute, o volume e o nível de saída, em uma janela própria. É a barra superior do editor e as seções Tempo e Output do [painel da barra de menus](menu-bar-panel.md), para um layout de palco em que você não quer o editor aberto. Ele não tem áudio. No topo fica o nome do preset carregado. Em uma janela estreita, ele coloca os controles de saída em uma segunda fileira. Os controles acompanham o tamanho da janela, que mantém o formato deles quando você a aumenta.

O tempo e a fórmula de compasso são os do preset, e os controles de saída são os do Curve, então são os mesmos onde quer que você os altere. A janela dele abre com o preset e fica onde você a colocar, como as janelas dos outros plug-ins.

### Score Viewer

Mostra um PDF ou uma imagem de uma partitura, cifra ou letra. Ele não tem áudio. Clique em Open... ou arraste um arquivo para a janela dele. Funcionam arquivos PDF, PNG, JPEG, TIFF, GIF e HEIC.

Vire as páginas com os botões dele, deslizando no trackpad ou, enquanto o Curve for o app ativo, com as setas, Page Up e Page Down ou a barra de espaço, que é o que a maioria dos pedais viradores de página Bluetooth envia. Você também pode mapear Next Page e Previous Page para um controlador com o [MIDI Learn](midi-control.md). Clique em Two Pages para mostrar duas páginas lado a lado.

O arquivo e a página são salvos com o preset. Defina-o como Vary by Scene para dar a cada [cena](presets.md) sua própria página. Quando as janelas de plug-in do preset estão [bloqueadas](editor.md), ele mostra só a partitura. Open... começa na sua pasta Documentos, ou na pasta escolhida nas Preferences, na aba Files.

### Music Remote

Controla o app Música ou o Spotify, para você tocar junto com uma música sem sair do Curve. Ele não tem áudio próprio. Para ouvir o app pelos seus plug-ins, use [loopback](loopback.md).

A janela dele mostra o que está tocando, com a capa, e permite reproduzir e pausar, ir para a faixa seguinte ou anterior e avançar ou voltar na música.

O controle deslizante depois dos botões ajusta o volume no Música ou no Spotify, que é o volume do próprio app, não o do seu Mac. Mapeie Volume para um knob ou um pedal de expressão com [MIDI Learn](midi-control.md) para mudá-lo enquanto toca. Uma mudança feita no próprio app aparece quando o Music Remote perguntar de novo ao app o que está tocando, o que pode levar até 15 segundos. Uma janela pequena omite o controle deslizante quando não há espaço para ele.

- **Music:** busque na sua biblioteca na aba Library, ou toque uma das suas playlists. Search Apple Music abre a busca no app Música, para músicas que não estão na sua biblioteca.
- **Spotify:** o Curve não consegue buscar no Spotify. No Spotify, selecione Compartilhar > Copiar link em uma música, álbum ou playlist, cole o link no Music Remote e pressione Return.

Em uma janela menor, o que está tocando e os controles dividem uma fileira, com a biblioteca ainda abaixo deles. Menor ainda, até cerca de 200 pontos de altura, as abas e a busca dividem uma fileira, ao lado de uma imagem menor, com uma lista curta de resultados. Uma janela larga e baixa, como uma faixa na parte de baixo de um layout de palco, coloca a biblioteca ao lado do que está tocando. Só uma janela muito baixa e estreita mostra apenas o que está tocando.

Na primeira vez, o macOS pergunta se o Curve pode controlar o Música ou o Spotify. Permita, ou o Music Remote não vai funcionar.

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

Faz loop do que entra, como um pedal de looper. Estéreo. Mapeie os footswitches dele para footswitches de verdade com o [MIDI Learn](midi-control.md) para tocá-lo sem as mãos.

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

### Player

Reproduz arquivos de áudio de uma playlist, como backing tracks. Ele só tem saídas, como um instrumento, então conecte-o ao nó Audio Output junto com o resto do seu áudio. Estéreo, ou mono com os dois lados da faixa mixados.

- Clique em Add..., ou arraste arquivos para a janela dele, para adicionar arquivos WAV, AIFF, FLAC, MP3, M4A, AAC, CAF ou Ogg. Arraste as faixas para reordená-las.
- Use os botões de play/pause, stop, anterior e próxima, e clique na forma de onda para avançar ou voltar na faixa.
- O menu acima da playlist define o que acontece quando uma faixa termina: Stop at End, Play Next Track ou Repeat Track.

A playlist e a faixa atual são salvas com o preset. Defina o Player como Vary by Scene para dar a cada [cena](presets.md) a sua. Add... abre sua pasta Música, ou a pasta escolhida nas Preferences, na aba Files.

### Loop Player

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

### Metronome

Dá um clique em cada tempo enquanto o transporte toca, no tempo e na fórmula de compasso do preset, com o primeiro tempo de cada compasso mais agudo. Como o Player, ele só tem saídas, então conecte-o ao nó Audio Output para ouvi-lo. Conecte-o só a algumas saídas, como as dos seus in-ears ou fones de ouvido, para manter o clique fora da mixagem principal.

A janela dele mostra os tempos do compasso, com o tempo atual aceso, e tem o [tempo e transporte](editor.md), então você pode iniciá-lo e pará-lo ali.

- **Volume:** o volume do clique.
- **Clicks:** em todos os tempos enquanto o transporte toca (Continuous), ou só no primeiro compasso depois que ele começa (Count-in (First Bar Only)). Depois de uma contagem, a janela mostra Count-in complete.
- **Accent First Beat:** o primeiro tempo de cada compasso soa mais agudo. Desativado, todos os tempos soam iguais.

O transporte começa do início do compasso 1, então o primeiro clique é o primeiro tempo de um compasso. Em uma janela pequena, o Metronome mostra só os tempos e o transporte.
