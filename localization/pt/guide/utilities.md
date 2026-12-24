# Utilitários

## Gain

Ajuste de volume de -96 dB a +24 dB, com um botão de mute. Multicanal. 0 dB fica no meio do botão giratório. Para mais ganho, adicione um segundo nó Gain.

## Meter

Mostra uma de quatro visualizações do que você conectar a ele. Mono ou estéreo, sem latência.

- **Levels** mostra RMS, com média de cerca de 300 ms (uma senoide marca 3 dB abaixo do pico), true peak em dBTP e correlação estéreo, em que +1 é mono e -1 é fora de fase.
- **VU** mostra medidores de ponteiro com subida de 300 ms, e você pode escolher o nível que marca 0 VU: -20, -18, -14 ou -10 dBFS.
- **Loudness** mostra LUFS momentâneo, de curto prazo e integrado (ITU-R BS.1770 / EBU R128), com o histórico do último minuto.
- **Spectrum** mostra a potência combinada dos dois canais, e L/R os sobrepõe separadamente.

Clip acende por 5 segundos quando uma amostra passa de 0 dBFS e depois fica com o contorno vermelho até você clicar nele. O Meter só mede quando a janela dele está aberta, ou quando o [painel da barra de menus](menu-bar-panel.md) o mostra. O loudness integrado recomeça cada vez que a janela abre.

Por padrão ele não tem saídas, então conecte-o como uma derivação a partir de qualquer pino. Para colocá-lo em linha, adicione saídas com Configure Audio I/O, e o áudio então passa por ele sem alteração.

## A/B Switch

Alterna entre plug-ins ou cadeias, para compará-los ou para mudar de som dentro de um mesmo preset. Cada troca faz um crossfade de 5 ms, então não estala, e o Curve compensa qualquer diferença de latência, então as entradas ficam em sincronia. Mono ou estéreo.

Há dois no menu.

**A/B Switch (Inputs)** toca uma de suas entradas. Ligue a mesma fonte a cada uma, passando pelos próprios plug-ins.

- Clique no botão de uma entrada, ou pressione a letra dela (ou 1 a 4) com a janela à frente. Espaço volta à anterior, para alternar entre duas.
- As entradas são **A** (pinos 1-2) e **B** (pinos 3-4). Clique em **3** ou **4** na janela para adicionar **C** (5-6) e **D** (7-8). Remover uma entrada remove só as conexões dela.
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

## Sample Delay

Atraso em amostras inteiras de até 2 segundos, mostrado em amostras, milissegundos ou centímetros, para alinhar alto-falantes ou sincronizar áudio com vídeo. Alterá-lo durante a reprodução pode causar um clique breve. Multicanal.

## Invert Phase

Inverte a polaridade de cada canal. Multicanal.

## Mid/Side Encoder

Converte esquerda e direita em Mid no primeiro pino e Side no segundo. Estéreo.

## Mid/Side Decoder

Converte Mid e Side de volta em esquerda e direita. Coloque um encoder e um decoder em volta de um processamento separado dos dois pinos. A ida e volta é bit a bit exata. Estéreo.
