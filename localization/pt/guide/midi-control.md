# Controle MIDI

Um controlador ou teclado MIDI pode tocar plug-ins de instrumento, alterar parâmetros de plug-ins, colocar nós em bypass ou silenciá-los e alternar presets. Ative-o em MIDI inputs nos [Audio Settings](audio-settings.md).

## Escolher como controlar um plug-in

Há duas formas de controlar um plug-in a partir do seu controlador:

- **Conectar MIDI ao plug-in.** Um nó MIDI Input envia MIDI direto para o pino de entrada âmbar do plug-in, e o plug-in decide o que fazer com ele. Use isso para tocar um instrumento e para usar qualquer mapeamento MIDI embutido no plug-in.
- **Usar o MIDI Learn do Curve.** O próprio Curve lê o controlador e altera os parâmetros, o bypass ou o mute do plug-in para você. Isso não exige nó MIDI Input nem conexões. Use isso para plug-ins sem pino de entrada âmbar, e para bypass e mute.

O MIDI Learn só alcança os parâmetros que um plug-in disponibiliza para o host. Alguns plug-ins, principalmente instrumentos grandes, disponibilizam só parte dos controles. Se mover um controle na janela do plug-in durante o MIDI Learn não tiver efeito, o Curve não consegue mapear esse controle.

Se um plug-in tiver um pino de entrada âmbar e uma função própria de MIDI learn, essa costuma ser a opção mais fácil, porque normalmente alcança todos os controles. Conecte um nó MIDI Input ao plug-in e configure o mapeamento na janela do plug-in. O manual dele explica como.

Use um método para cada botão giratório ou botão. Um controle mapeado com o MIDI Learn do Curve não chega aos plug-ins pelo nó MIDI Input, então o plug-in não vai responder a ele.

## Tocar um plug-in de instrumento

1. Clique com o botão direito no fundo do editor e adicione seu plug-in de instrumento.
2. Clique com o botão direito no fundo do editor e selecione MIDI I/O > MIDI Input.
3. Arraste do pino âmbar do nó MIDI Input até o pino âmbar no topo do instrumento. Pinos e conexões MIDI são âmbar, e pinos e conexões de áudio são cinza.
4. Arraste dos pinos de saída cinza do instrumento até o nó Audio Output.
5. Selecione Save As Preset... para manter a configuração.

Plug-ins de efeito que respondem a MIDI se conectam da mesma forma. Para enviar MIDI de um plug-in a um dispositivo externo, ative o dispositivo como saída MIDI em Audio Settings e conecte o pino de saída âmbar do plug-in a um nó MIDI Output.

## Mapear um controle com o MIDI Learn

1. Clique no ícone de menu no canto superior esquerdo do editor e selecione MIDI Learn. O editor ganha uma borda destacada, e a barra de status guia você.
2. Escolha o que controlar:
   - Para um parâmetro de plug-in, abra a janela do plug-in e mova o controle. Nos plug-ins do próprio Curve, como o Looper, clique no botão.
   - Para o bypass de um nó, clique no botão liga/desliga dele.
   - Para silenciar um nó, clique nele com o botão direito e selecione Mute.
   - Para o tempo, Tap ou Start/Stop, clique nele na barra superior do editor ou na janela da ferramenta Transport.
3. Mova um botão giratório, fader ou botão no seu controlador. O mapeamento é feito na hora, e você pode continuar mapeando outros controles.
4. Pressione Esc, ou selecione MIDI Learn de novo, para terminar.

Os mapeamentos são salvos com o preset, então use Save As Preset... para mantê-los.

Os nós do master podem ser mapeados da mesma forma, e esses mapeamentos são salvos com o preset de master. Veja [O master](master.md).

## Remover um mapeamento

- Para remover o mapeamento do parâmetro, bypass ou mute selecionado, pressione Delete durante o MIDI Learn.
- Para remover todos os mapeamentos de um nó, clique nele com o botão direito e selecione Clear MIDI Mappings.
- Para mover um controle para outro destino, remova o mapeamento antigo, pois mapeá-lo de novo adiciona um destino.

## Como os controles mapeados se comportam

- Botões giratórios e faders (CC) cobrem toda a faixa de um parâmetro. Você pode estreitá-la em MIDI Mappings..., abaixo.
- Notas e program changes alternam o destino.
- Para bypass e mute, e para parâmetros liga/desliga como Record, o Curve identifica se um botão CC é momentâneo, em que cada toque alterna o estado, ou com trava, em que ele segue o estado do botão.
- Um controle pode controlar vários destinos: mapeie-o de novo com o MIDI Learn para adicionar outro. Um controle com vários destinos não mexe nos parâmetros de nós silenciados, então em [cenas](presets.md) um único botão giratório pode controlar o instrumento que a cena estiver usando.
- Um botão giratório ou fader no tempo varre de 40 a 240 BPM, faixa que você pode estreitar em MIDI Mappings.... Um botão em Tap marca o tempo, e um em Start/Stop inicia e para o transporte.

Os nós com mapeamentos mostram um pequeno ícone de conector MIDI. Passe o ponteiro sobre o nó para ver os mapeamentos dele na barra de status.

As mensagens MIDI mapeadas não são repassadas aos plug-ins pelo nó MIDI Input. Todo o resto do MIDI é.

## Ajustar um mapeamento

Clique no ícone de menu no canto superior esquerdo da janela do editor e selecione MIDI Mappings... para ver os mapeamentos do preset carregado e os do master. A janela pode ficar aberta enquanto você usa o MIDI Learn ou alterna presets. Para cada mapeamento, você pode definir:

- **Mode:** Range, em que um botão giratório ou fader define o valor; Toggle, em que cada toque alterna entre dois valores; ou Follow, em que o destino segue um botão, ativo enquanto ele estiver pressionado ou travado.
- **Input:** os valores que um botão giratório, fader ou pedal envia de uma ponta à outra do seu curso, 0–127 se você não mudar. Se um pedal de expressão não chega a 0 ou 127, de modo que o parâmetro nunca alcança totalmente From ou To, clique em Learn, mova o pedal de uma ponta à outra e clique em Done. Ou digite os dois valores, por exemplo 5–120. Input vale apenas para o modo Range.
- **From e To:** os valores entre os quais um botão giratório ou fader se move. Uma faixa mais estreita dá passos mais finos, por exemplo de -20 dB a +6 dB em um nó Gain. Para Toggle e Follow, são os valores de desligado e ligado. Digite um valor na unidade do parâmetro ou uma porcentagem como 25%.
- **Invert:** inverte o controle.

Os mapeamentos de bypass e mute não têm From e To. Clique em × para remover um mapeamento. Os mapeamentos são salvos com o preset, então use Save As Preset... para manter suas alterações.

## Alternar presets a partir de um controlador

Selecione Settings > Preferences..., depois a aba MIDI. Estes ajustes se aplicam a todos os presets:

- **Program Change Selects Preset:** desativado por padrão. Os program changes selecionam presets em ordem alfabética: o programa 1 carrega o primeiro preset, o 2 o segundo, e assim por diante. Os números são os que a maioria dos controladores mostra, a partir de 1. O próprio MIDI envia um a menos, então um controlador que mostra de 0 a 127 seleciona o primeiro preset com 0.
- **Program Numbers...:** dá a um preset um número próprio, para que ele não mude quando presets forem adicionados ou renomeados. Os outros presets ficam com os números que sobrarem.
- **Next Preset Control** e **Previous Preset Control:** clique em MIDI Learn... ao lado de um deles e pressione o botão do controlador que deseja usar. Eles percorrem os presets na ordem em que aparecem no [painel da barra de menus](menu-bar-panel.md), com cada grupo de cenas reunido.
- **Clear Preset Controls:** remove essas duas atribuições de botão.

Se o preset carregado ou o master mapear o mesmo controle, esse mapeamento é usado. Os presets não mudam por MIDI enquanto uma janela como Save As Preset... ou Audio Settings estiver aberta.

## Controles para todo o app

Em Plug-in Windows, Output e Master, na mesma aba, você pode mapear botões que funcionam em todos os presets:

- **Show/Hide Windows:** mostra ou oculta juntas as janelas de plug-in do preset. Consulte [Janelas de plug-ins](editor.md).
- **Restore Layout:** deixa as janelas de plug-in do preset de novo como o layout de janelas as tem.
- **Mono**, **Dim** e **Mute Output:** os interruptores de saída do [painel da barra de menus](menu-bar-panel.md).
- **Next Master** e **Previous Master:** trocam para o [preset de master](master.md) seguinte ou anterior.

Clique em MIDI Learn... ao lado de um deles e pressione o botão no controlador. Cada toque o liga ou desliga ou, em Next Master e Previous Master, troca o preset de master. Clique em Clear para removê-lo.

## Controles nos plug-ins do próprio Curve

| Plug-in | Controles |
|---|---|
| Gain | Gain e mute |
| Volume | Mode, Curve, Restart, Position, Min Volume, Rise e Sensitivity |
| Pan | Pan |
| Clipper | Ceiling |
| Tuner | Mute, Reference e Tone |
| Chords | Delay, Capo e Spelling |
| Harmony Ideas | Genre, Ideas, Section, Level, After My Loop, Mute Input, Chords, Bass e Drums |
| Stereo Utility | Mode e width |
| Widener | Modelo, seus botões e seus controles |
| Headphone Crossfeed | Modelo, Amount e Angle |
| Headphone Speaker Emulation | Modelo, Finish, Monitors, Console, Hold Level e seus controles |
| A/B Switch | Select |
| Audio Recorder | Início e parada da gravação, e Auto (iniciar com som) |
| Looper | Loop, Stop/Play, Undo/Redo, Clear, Play Once, Loop Volume, Older Layers, Reverse e Half Speed |
| Player | Play/Pause, Stop, Next Track, Previous e Level |
| Loop Player | Play/Pause, Stop/Play, Play Slot 1–8, Next Slot, Previous Slot, Launch, Pitch, Speed, Sync, Time e Level |
| Metronome | Volume, Accent e Clicks |
| Music Remote | Play/Pause, Next Track, Previous Track e Volume |
| Score Viewer | Next Page e Previous Page |
| IR Loader | Next IR e Previous IR, e seus controles |
| NAM Loader | Next Model e Previous Model, Output Mode e seus controles |
| Os demais efeitos, como Compressor, Drive, Phaser e Reverb | O modelo, quando há mais de um, seus botões e seus controles |

Invert Phase e o Mid/Side Encoder e Decoder não têm ajustes, então mapeie o bypass deles. O Sample Delay não pode ser mapeado.
