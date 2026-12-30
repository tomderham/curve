# Ferramentas e reprodução

Transport, Score Viewer e Music Remote são ferramentas: não têm áudio, só uma janela. No editor, aparecem como chips em uma faixa no topo, em vez de nós para ligar.

- Clique duas vezes em um chip, ou clique no botão de janela dele, para abrir a janela. Clique no botão de novo para fechá-la.
- Clique nele com o botão direito para ter as mesmas opções de um nó.
- Um preset tem no máximo uma de cada. Escolher uma que ele já tem, marcada no menu, traz a janela dela para a frente.
- O [painel da barra de menus](menu-bar-panel.md) pode ter um botão para cada uma, na seção Tools. Ative isso em Preferences > Menu Bar.

## Transport

O tempo, a fórmula de compasso, Tap e Play/Stop do preset, além de Mono, Dim, Mute, o volume e o nível de saída, em uma janela própria. É a barra superior do editor e as seções Tempo e Output do [painel da barra de menus](menu-bar-panel.md), para um layout de palco em que você não quer o editor aberto. Ele não tem áudio. No topo fica o nome do preset carregado. Ao lado ficam os tempos do compasso, com o que você ouve aceso enquanto o transporte toca, para você manter o ritmo sem um clique. Em uma janela estreita, ele coloca os controles de saída em uma segunda fileira. Arraste um canto da janela para aumentar ou diminuir tudo, ou um lado para deixá-la só mais larga ou mais alta.

O tempo e a fórmula de compasso são os do preset, e os controles de saída são os do Curve, então são os mesmos onde quer que você os altere. A janela dele abre com o preset e fica onde você a colocar, como as janelas dos outros plug-ins.

## Score Viewer

Mostra um PDF ou uma imagem de uma partitura, cifra ou letra. Ele não tem áudio. Clique em Open... ou arraste um arquivo para a janela dele. Funcionam arquivos PDF, PNG, JPEG, TIFF, GIF e HEIC.

Vire as páginas com os botões dele, deslizando no trackpad ou, enquanto o Curve for o app ativo, com as setas, Page Up e Page Down ou a barra de espaço, que é o que a maioria dos pedais viradores de página Bluetooth envia. Você também pode mapear Next Page e Previous Page para um controlador com o [MIDI Learn](midi-control.md). Clique em Two Pages para mostrar duas páginas lado a lado.

O arquivo e a página são salvos com o preset. Defina-o como Vary by Scene para dar a cada [cena](presets.md) sua própria página. Quando as janelas de plug-in do preset estão [bloqueadas](editor.md), ele mostra só a partitura. Open... começa na sua pasta Documentos, ou na pasta escolhida nas Preferences, na aba Files.

## Music Remote

Controla o app Música ou o Spotify, para você tocar junto com uma música sem sair do Curve. Ele não tem áudio próprio. Para ouvir o app pelos seus plug-ins, use [loopback](loopback.md).

A janela dele mostra o que está tocando, com a capa, e permite reproduzir e pausar, ir para a faixa seguinte ou anterior e avançar ou voltar na música.

O controle deslizante depois dos botões ajusta o volume no Música ou no Spotify, que é o volume do próprio app, não o do seu Mac. Mapeie Volume para um knob ou um pedal de expressão com [MIDI Learn](midi-control.md) para mudá-lo enquanto toca. Uma mudança feita no próprio app aparece quando o Music Remote perguntar de novo ao app o que está tocando, o que pode levar até 15 segundos. Uma janela pequena omite o controle deslizante quando não há espaço para ele.

- **Music:** busque na sua biblioteca na aba Library, ou toque uma das suas playlists. Search Apple Music abre a busca no app Música, para músicas que não estão na sua biblioteca.
- **Spotify:** o Curve não consegue buscar no Spotify. No Spotify, selecione Compartilhar > Copiar link em uma música, álbum ou playlist, cole o link no Music Remote e pressione Return.

Em uma janela menor, o que está tocando e os controles dividem uma fileira, com a biblioteca ainda abaixo deles. Menor ainda, até cerca de 200 pontos de altura, as abas e a busca dividem uma fileira, ao lado de uma imagem menor, com uma lista curta de resultados. Uma janela larga e baixa, como uma faixa na parte de baixo de um layout de palco, coloca a biblioteca ao lado do que está tocando. Só uma janela muito baixa e estreita mostra apenas o que está tocando.

Na primeira vez, o macOS pergunta se o Curve pode controlar o Música ou o Spotify. Permita, ou o Music Remote não vai funcionar.

## Audio Recorder

Grava o que você conectar a ele. Multicanal. Clique no botão de gravação para iniciar e parar. A janela mostra o tempo e uma forma de onda rolando enquanto ele grava.

- **Name:** o nome das gravações. Com um nome, como Verse, elas são numeradas Verse 1, Verse 2 e assim por diante. Sem nome, elas se chamam Curve Recording seguido da data e da hora.
- **Format:** WAV 16-bit, WAV 24-bit, WAV 32-bit Float, FLAC 16-bit, FLAC 24-bit ou AIFF 24-bit. O FLAC é sem perdas e tem cerca de metade do tamanho do WAV. Os formatos de 16 e 24 bits recebem dither, então os sons mais baixos se dissolvem em um chiado leve e constante em vez de ficarem granulados, e o silêncio continua totalmente silencioso.
- **Normalize:** salva cada gravação com o pico mais alto em −1 dBFS, aumentando ou diminuindo o volume. O Curve grava primeiro em um arquivo oculto e, quando para, salva a gravação no formato escolhido, enquanto a janela mostra Normalizing. Uma gravação em silêncio não é aumentada. Se uma gravação não puder ser normalizada, por exemplo porque o disco está cheio, ela é mantida como foi gravada, como um arquivo WAV 32-bit Float com (not normalized) no nome, e a janela mostra Not normalized. O mesmo acontece, na próxima vez que o Curve abrir, com uma gravação que ele estava gravando ou normalizando quando foi fechado inesperadamente.
- **Pre-roll:** Off, ou os 10, 30 ou 60 segundos antes de Record. O Curve então guarda o último minuto do que ouve, então, se você tocar algo de que gosta antes de pressionar Record, a gravação ainda inclui esse trecho.
- **Start on sound, stop after:** grava sozinho, começando quando o som começa, incluindo o pre-roll, e parando após o tempo de silêncio escolhido, de 2 a 60 segundos.

A última gravação aparece na parte de baixo. Clique duas vezes nela para abri-la, arraste-a para outro app, ou clique nela com o botão direito para abri-la, mostrá-la no Finder, renomeá-la ou movê-la para o Lixo. Clique em Show in Finder para vê-la na pasta de gravações.

As gravações são salvas na Mesa, ou na pasta escolhida nas Preferences, na aba Files. Se uma gravação não puder ser gravada, por exemplo porque o disco está cheio, ela para e mostra Recording failed, com o motivo quando você aponta para a mensagem. Se uma não puder começar, por exemplo porque a pasta dela sumiu, ele avisa, e Start on sound espera até você desativá-lo e ativá-lo de novo.

## Player

Reproduz arquivos de áudio de uma playlist, como backing tracks. Ele só tem saídas, como um instrumento, então conecte-o ao nó Audio Output junto com o resto do seu áudio. Estéreo, ou mono com os dois lados da faixa mixados.

- Clique em Add..., ou arraste arquivos para a janela dele, para adicionar arquivos WAV, AIFF, FLAC, MP3, M4A, AAC, CAF ou Ogg. Arraste as faixas para reordená-las.
- Use os botões de play/pause, stop, anterior e próxima, e clique na forma de onda para avançar ou voltar na faixa.
- O menu acima da playlist define o que acontece quando uma faixa termina: Stop at End, Play Next Track ou Repeat Track.

A playlist e a faixa atual são salvas com o preset. Defina o Player como Vary by Scene para dar a cada [cena](presets.md) a sua. Add... abre sua pasta Música, ou a pasta escolhida nas Preferences, na aba Files.

## Metronome

Dá um clique em cada tempo enquanto o transporte toca, no tempo e na fórmula de compasso do preset, com o primeiro tempo de cada compasso mais agudo. Como o Player, ele só tem saídas, então conecte-o ao nó Audio Output para ouvi-lo. Conecte-o só a algumas saídas, como as dos seus in-ears ou fones de ouvido, para manter o clique fora da mixagem principal.

A janela dele mostra os tempos do compasso, com o tempo atual aceso, e tem o [tempo e transporte](editor.md), então você pode iniciá-lo e pará-lo ali.

- **Volume:** o volume do clique.
- **Clicks:** em todos os tempos enquanto o transporte toca (Continuous), ou só no primeiro compasso depois que ele começa (Count-in (First Bar Only)). Depois de uma contagem, a janela mostra Count-in complete.
- **Accent First Beat:** o primeiro tempo de cada compasso soa mais agudo. Desativado, todos os tempos soam iguais.

O transporte começa do início do compasso 1, então o primeiro clique é o primeiro tempo de um compasso. Em uma janela pequena, o Metronome mostra só os tempos e o transporte. Os tempos continuam acendendo no ritmo quando ele está silenciado ou em bypass, então você pode silenciar o clique e ainda vê-los.
