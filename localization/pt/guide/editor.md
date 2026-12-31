# O editor

O editor mostra seu preset como um grafo de nós. O áudio flui das saídas de cada nó, na parte de baixo do nó, para as entradas do nó seguinte, na parte de cima do nó. Para abri-lo, clique em Show Editor no [painel da barra de menus](menu-bar-panel.md). Para fechá-lo, clique no botão de fechar dele ou em Hide Editor. O áudio continua funcionando em ambos os casos.

A barra de status na parte inferior do editor dá dicas e descreve o que estiver sob o ponteiro. Para um plug-in, isso inclui o fabricante e o formato, como AudioUnit ou VST3. À esquerda, ela mostra a interface de saída, a taxa de amostragem, o tamanho do buffer e a latência dos plug-ins, e indica quando Mono, Dim, Mute ou Bypass Effects está ativo, ou quando o Curve liberou a interface enquanto nada está tocando. Se algo impede o Curve de ouvir o que deveria, ela mostra isso ali em laranja: por exemplo, nenhuma interface de áudio, ou o macOS não permitindo que o Curve use o microfone ou grave o áudio do sistema. Clique para abrir o que resolve: Audio Settings, ou a página dos Ajustes do Sistema onde você permite o Curve. O nó Audio Input ou Interface Loopback (In) afetado fica com contorno laranja, e apontar para ele mostra o motivo.

## Adicionar um nó

Clique no + no canto superior esquerdo do editor, ou clique com o botão direito no fundo do editor e selecione Search Plug-ins..., para procurar um plug-in pelo nome. Digite parte do nome, do fabricante ou do grupo dele, como reverb ou Effects. Clique em um plug-in na lista, ou pressione Return para adicionar o selecionado. As setas para cima e para baixo percorrem a lista, e Esc a fecha. Pelo +, o nó é colocado em um espaço livre do grafo; pelo menu de contexto, onde você clicou.

Clique com o botão direito no fundo do editor e selecione entre:

- **Audio I/O:** nós de entrada de áudio, saída de áudio e Interface Loopback (In).
- **MIDI I/O:** nós de entrada e saída MIDI.
- **Curve Plug-ins:** [os plug-ins integrados do Curve](curve-plugins.md).
- **Os plug-ins que você escaneou:** listados abaixo desses menus, organizados por fabricante.

Você também pode arrastar um arquivo de plug-in, ou um [EQ e correção para fones de ouvido](eq-and-autoeq.md), para a janela do editor.

## Ferramentas (Tools)

As ferramentas do Curve, o Transport, o Score Viewer e o Music Remote, não têm áudio, então não são nós a conectar. As ferramentas do preset aparecem como chips em uma faixa abaixo da barra superior. Clique duas vezes em uma, ou clique no botão de janela dela, para abrir sua janela, e clique no botão de novo para fechá-la. Clique nela com o botão direito para abrir o menu dela. Consulte [Curve Plug-ins](curve-plugins.md).

## Conectar nós

Arraste de um pino de um nó até um pino de outro. Os pinos de áudio são cinza e os pinos MIDI são âmbar. Você pode montar a cadeia que quiser.

Para dividir um som, conecte uma saída a várias entradas: cada uma recebe o mesmo som. Para mixar sons, conecte várias saídas à mesma entrada: eles são somados. O grafo alinha no tempo as entradas de um nó, atrasando os caminhos que chegam antes para compensar a latência de qualquer plug-in, de modo que caminhos paralelos continuam em tempo quando se encontram. O que você toca ao vivo, pelo Audio Input ou em um instrumento MIDI, não espera a latência de outros sons, como uma faixa de acompanhamento passando pelo Pitch, e por isso não é atrasado por ela. O Curve mostra então duas latências de plug-ins: a do seu som ao vivo e a mais longa dos outros sons. Aponte para um plug-in para ver a latência que ele adiciona e quanto o som está atrasado até aquele ponto da cadeia (total). Aponte para um Audio Output para ver com quanto atraso o som chega ali. Sons enviados a nós Audio Output separados não são alinhados entre si. Para que ele espere, clique com o botão direito no plug-in que tem a latência e selecione Delay Live Sound to Match. Para controlar uma mixagem com um só fader e um mudo, ou para ligar muitas fontes a muitos destinos por um único ponto, conecte todas a um nó [Gain](curve-plugins.md) e conecte a saída dele adiante. Em 0 dB ele passa a mixagem sem alteração.

Se só um dos pinos de uma entrada estéreo estiver conectado, NAM Loader, IR Loader, Reverb, Digital Delay, Granular, Rotary, Resonator e Widener tocam esse som nos dois lados, então uma conexão basta para uma guitarra. Conecte também o outro pino para ter estéreo. Os outros plug-ins o tocam só no próprio lado.

Canais consecutivos que vão entre os mesmos dois nós, como um par estéreo, são desenhados como uma única linha mais grossa que se divide até cada pino. Os canais continuam separados, nada é mixado. Arraste a linha para reconectar um canal de cada vez.

## Organizar os nós

Arraste um nó para movê-lo. Os nós se encaixam em uma grade, então nós alinhados ficam com fios retos. Mantenha Option pressionada enquanto arrasta para posicionar um nó livremente. Arrastá-lo de novo sem Option o devolve à grade.

Para abrir espaço em uma cadeia, por exemplo para um nó novo, mantenha Shift pressionada enquanto arrasta um nó: os nós que ele alimenta se movem com ele, então o resto da cadeia mantém o espaçamento. Seja qual for o sentido da cadeia, só se movem os nós alimentados por suas entradas principais. Um nó que a cadeia alimenta por uma entrada de sidechain, e o que vem depois dele, fica no lugar.

Para organizar o grafo inteiro pelo fluxo do sinal, clique com o botão direito no fundo e selecione Tidy Up Layout. Se o grafo precisar de mais espaço, a janela cresce para caber, até o tamanho da sua tela. Undo Tidy Up restaura então seu layout e o tamanho da janela, até você mover um nó de novo.

## Veja quanto cada nó consome

Clique com o botão direito no fundo e selecione Show Processing Load. Cada nó passa a mostrar quanto do tempo de buffer da interface de áudio seu processamento consome, como número e como barra ao longo da borda inferior. Verde é menos de um quarto, laranja menos da metade e vermelho mais. A barra de status mostra a carga do preset, a carga da sua cadeia mais longa, que é o mínimo que o preset pode consumir, e em quantos núcleos ele está. Enquanto você edita o master, ela mostra os do master. Selecione Show Processing Load de novo para ocultar.

Se o áudio estala com um preset pesado, isso mostra quais plug-ins examinar. Com o Multi-Core Processing ativado, plug-ins em ramos separados dividem o trabalho entre núcleos, então um preset pode consumir mais de um núcleo, desde que nenhuma cadeia sozinha consuma mais de um. Consulte [Referência de ajustes](settings.md).

Se os plug-ins causarem várias falhas no áudio em poucos segundos, a barra de status mostra qual deles consome mais tempo. No caso de Guitar Amp, Bass Amp, Drive e Saturation, você pode clicar ali em **Set Oversampling to Low**. Nos demais, escolha um buffer maior em Audio Settings ou coloque o plug-in em bypass.

## Bypass de um nó

Clique no botão liga/desliga do nó. Clique de novo para reativar o nó. Você também pode clicar com o botão direito no nó e selecionar Bypass.

Um nó em bypass passa sua entrada direto adiante, com um fade de 15 ms para não gerar cliques. Um plug-in que tem bypass próprio é colocado em bypass por meio dele. Se um plug-in desses continuar atuando quando em bypass, clique com o botão direito no nó dele e selecione Use Curve's Bypass.

## Silenciar um nó

Clique com o botão direito no nó e selecione Mute. Um nó silenciado não passa nada adiante e não é processado, então corta o caminho em que está, enquanto um nó em bypass passa sua entrada direto adiante. Ele fica esmaecido, com contorno tracejado e cruzes vermelhas nas saídas. Para tirar o silêncio, clique no botão liga/desliga dele ou selecione Mute de novo. Em [cenas](presets.md), cada cena tem o seu.

## Barra superior

Na parte superior do editor ficam:

- **O menu do Curve**, à esquerda.
- **O cadeado**, que bloqueia as janelas de plug-in do preset. Consulte Janelas de plug-ins, abaixo.
- **O tempo e o transporte**, abaixo.
- **Mono, Dim, Mute e o volume**, à direita, como na seção de saída do painel. Consulte [O painel da barra de menus](menu-bar-panel.md).

## Tempo e transporte

Os controles de tempo e transporte na barra superior do editor definem o tempo que os plug-ins sincronizados seguem, como delays, e iniciam e param o transporte para plug-ins que tocam junto com o host, como baterias eletrônicas.

- Para definir o tempo, clique nele e digite um valor, ou clique em Tap no ritmo pelo menos duas vezes.
- Para definir a fórmula de compasso, clique nela, ao lado do tempo, e escolha uma, de 2/2 a 15/8. Ela é 4/4, a menos que você escolha outra.
- Clique no botão de play para iniciar o transporte do começo do compasso 1, e clique de novo para pará-lo.

O tempo e a fórmula de compasso são salvos com o preset, e em [cenas](presets.md) cada cena tem os seus. Os plug-ins que seguem os compassos do host usam a fórmula de compasso, e o Looper e o Metronome contam seus tempos nela. O transporte não é salvo e fica parado quando o Curve inicia.

## Abrir a janela de um plug-in

Clique duas vezes no nó ou clique no botão de janela dele. O botão fica azul enquanto a janela está aberta: clique nele de novo para fechar a janela.

Quais janelas abrem quando o preset carrega, mesmo com o editor fechado, e onde, é o layout de janelas do preset. Consulte Layouts de janelas, abaixo.

## Janelas de plug-ins

As janelas de plug-in de um preset vêm juntas para a frente quando ele carrega ou troca de cena.

- **Ocultar e mostrar todas juntas:** clique em Hide Plug-in Windows no [painel da barra de menus](menu-bar-panel.md), ou use o Plug-in Windows Shortcut ([Atalhos de teclado](keyboard-shortcuts.md)) ou um [controle MIDI](midi-control.md).
- **Organizá-las:** clique no botão de layout de janelas, ao lado do cadeado na barra superior do editor, e selecione Arrange Plug-in Windows para organizá-las em fileiras na tela delas.
- **Alinhá-las:** solte uma janela a poucos pontos de alinhar e ela se encaixa: rente à janela ao lado, acima ou abaixo, alinhada às bordas dela, ou às bordas da tela ou logo abaixo da barra de menus. Redimensione uma janela e as bordas que você arrastou se encaixam da mesma forma, se o plug-in puder ter esse tamanho. As janelas se alinham com as barras de título, que as janelas bloqueadas mantêm para mostrar o nome, então um layout fica igual depois de bloqueado. Se as barras de título das janelas bloqueadas estiverem configuradas para não mostrar nada (Nothing), as janelas se alinham pelo conteúdo, então um layout fica rente quando está bloqueado, e você pode esconder a barra de título de uma janela sob a janela acima dela.
- **Manter uma por cima:** clique com o botão direito no nó dela e selecione Keep Plug-in Window on Top. Ela fica acima das janelas de outros apps. Isso faz parte do layout de janelas.
- **Recortar uma:** para mostrar só parte de um plug-in, por exemplo para deixar de fora o navegador de presets no palco, clique com o botão direito no nó dele e selecione Crop Plug-in Window. Arraste as bordas da janela para dentro para recortar o plug-in, que fica onde está, ou para fora para mostrar mais dele. Enquanto você recorta, o editor tem uma borda colorida e o nó fica destacado, como no MIDI Learn. Para terminar, pressione Esc no editor ou selecione Done Cropping Plug-in Window. O plug-in em si não muda. Para alterar o recorte depois, selecione Change Plug-in Window Crop. Para desfazê-lo, selecione Remove Plug-in Window Crop. O recorte faz parte do layout de janelas, assim como a posição da janela. Um plug-in que pode ser redimensionado continua podendo, com a mesma parte recortada. Janelas bloqueadas não podem ser recortadas: desbloqueie-as primeiro.
- **Mostrar só os controles que você escolher:** as janelas de alguns plug-ins, como simuladores de amplificador, são grandes demais para tocar ao vivo ao lado de outras. Clique com o botão direito no nó e selecione Plug-in Window Shows e depois Custom Controls. A janela então mostra só alguns controles, como knobs, chaves e listas do próprio Curve, ao lado de um footswitch que põe o plug-in em bypass.
  - **Escolher os controles:** o Curve escolhe alguns para começar, como níveis, controles de timbre ou as macros de um instrumento. Para mudá-los, clique no + depois dos controles, ou clique com o botão direito na janela e selecione Choose Controls..., e marque até oito. Você pode buscar na lista pelo nome.
  - **Reordenar ou renomear:** clique com o botão direito em um controle e selecione Move Left ou Move Right. Para mostrá-lo com outro nome, digite-o na coluna Name Shown da lista; deixe-a vazia para usar o nome do próprio controle.
  - **Percorrer presets:** os controles de um plug-in para o próximo preset e o anterior, se ele os tiver, aparecem como botões. Se ele tiver programas, como os sons de um instrumento, um seletor de programas pode mostrá-los. Ele aparece por padrão em instrumentos e em plug-ins cujos programas têm nomes próprios. Para mostrá-lo ou ocultá-lo, marque Program selector na lista de controles, ou selecione Show Program Selector no menu de contexto da janela.
  - **Usar um controlador MIDI:** ative o [MIDI Learn](midi-control.md), mova um knob na janela e depois mova o controle no seu controlador. O footswitch escolhe o bypass do nó.
  - **Ver a janela do próprio plug-in:** clique no botão verde da barra de título da janela, ou selecione Show Native UI no menu de contexto dela. Clique no botão verde de novo para voltar ao gráfico. Para voltar de vez à janela do próprio plug-in, selecione Native UI em Plug-in Window Shows.
  - Os controles que você escolhe fazem parte do layout de janelas, e a janela sempre abre com eles. Uma janela que mostra Custom Controls não pode ser recortada.
- **Bloqueá-las:** clique no cadeado na barra superior do editor ou selecione Lock Plug-in Windows for This Preset no menu de engrenagem do painel. Janelas bloqueadas não podem ser movidas nem redimensionadas pelas bordas, embora um plug-in ainda possa se redimensionar sozinho, e as barras de título mostram só o nome de cada janela, sem os botões. O nome é o do nó, se você o renomeou, senão o do plug-in, ou, nos efeitos do próprio Curve, o modelo, como Rodent ou Optical Filter. Configure as barras de título como Nothing e só os plug-ins aparecem. O bloqueio é salvo com o preset, e em [cenas](presets.md) cada cena tem o seu. Clique no cadeado de novo para desbloqueá-las. As janelas que você moveu para outro Space ficam lá quando você as bloqueia, e o fundo delas aparece quando você vai para esse Space. Se as janelas estiverem diferentes do layout do preset quando você as bloquear, o Curve oferece salvar o layout. Save Layout Only salva as janelas e o bloqueio, e nenhuma das suas outras alterações. Se você escolher Don't Save, o Curve não pergunta de novo até você carregar o preset outra vez.
- **Adicionar uma enquanto estão bloqueadas:** a janela de um plug-in que você acabou de adicionar, ou que nunca abriu, abre desbloqueada, então você pode movê-la, redimensioná-la ou recortá-la enquanto as outras continuam bloqueadas. O cadeado mostra um ponto até você clicar nele para bloquear também a janela nova, onde ela está. No menu de engrenagem do painel, selecione Lock New Plug-in Windows Too. Se você substituir um plug-in, a janela do novo fica bloqueada onde estava a do antigo.

Na aba General das Preferences, você pode escolher o que as barras de título das janelas bloqueadas mostram, se elas mostram um fundo atrás delas que cobre a mesa, e se as janelas de plug-in aparecem em todos os Spaces. Consulte a [Referência de ajustes](settings.md).

## Layouts de janelas

O layout de janelas de um preset define quais janelas de plug-in abrem quando ele carrega e, para cada uma, sua posição, tamanho e tela, se fica acima das outras, seu recorte e o que mostra. Em [cenas](presets.md), cada cena tem o seu.

Abrir, fechar, mover ou recortar janelas não altera o preset. Para manter as janelas como estão agora:

- **Salvar só o layout:** clique no botão de layout de janelas, ao lado do cadeado na barra superior do editor, e selecione Save Window Layout to, seguido do nome do preset. Isso salva as janelas diretamente no preset e nada mais, então as outras alterações continuam sem salvar. Um preset que você ainda não salvou não tem layout, então salve-o primeiro. O Curve pede sua confirmação antes.
- **Salvá-lo com o preset:** a janela Save Preset tem a opção Save window layout. Ela fica ativada quando você salva um preset ou uma cena novos, ou salva com outro nome, e desativada quando você salva por cima do preset atual, que mantém então o seu layout. Com ⌘S, o Curve pergunta se você quer salvar o layout também quando as janelas estão diferentes dele.

Enquanto as janelas estiverem diferentes do layout do preset, o botão de layout de janelas mostra um ponto azul.

Para deixar as janelas de novo como o layout as tem, selecione Restore Window Layout no botão de layout de janelas, no menu do Curve ou no menu da engrenagem do painel da barra de menus, ou use o Window Layout Shortcut ([Atalhos de teclado](keyboard-shortcuts.md)) ou um [controle MIDI](midi-control.md). Isso abre as janelas do layout, coloca-as de volta no lugar e fecha as outras. Nada mais muda, nem mesmo as alterações que você não salvou.

Carregar um preset fecha as janelas do preset anterior e abre o layout dele. Trocar de cena move as janelas para onde a nova cena as coloca.

Presets salvos com versões anteriores do Curve abrem as mesmas janelas de antes: as que estavam configuradas para abrir com o preset.

## Menu do nó

Clique com o botão direito em um nó para estas opções:

| Item | O que faz |
|---|---|
| Bypass | Ativa ou desativa o bypass. Não aparece para nós de E/S e medidores. |
| Mute | Silencia o nó ou tira o silêncio. Um nó silenciado não passa nada adiante. Veja acima. Para um nó que não passa nada adiante, como um Meter, o item é Turn Off. |
| Replace With | Coloca outro plug-in no lugar do nó, mantendo suas conexões. Não aparece em nós de entrada, de saída e master, nem em ferramentas. |
| Send to Master Instead, Send to Audio Output Instead | Aparece nos nós Audio Output e Master de um preset. Coloca o outro no lugar do nó, com suas conexões. Veja [O master](master.md). |
| Delete This Node | Remove o nó. |
| Disconnect All Pins | Remove todas as conexões do nó. |
| Rename This Node | Muda o nome mostrado no nó. |
| Clear MIDI Mappings | Remove os mapeamentos MIDI do nó. Só aparece se ele tiver algum. |
| Vary by Scene | Dá a cada [cena](presets.md) seus próprios ajustes para o nó. |
| Keep Plug-in Window on Top | Mantém a janela do plug-in acima das janelas de outros apps. Faz parte do layout de janelas. |
| Crop Plug-in Window | Mostra só parte da janela do plug-in. Arraste as bordas para dentro e selecione Done Cropping Plug-in Window. Depois de recortada, o item passa a ser Change Plug-in Window Crop. Veja acima. |
| Remove Plug-in Window Crop | Remove o recorte. Só aparece se a janela estiver recortada. |
| Plug-in Window Shows | Define o que a janela do plug-in mostra. Nos plug-ins do próprio Curve que têm footswitch: Native UI, Live Controls, Custom Controls (os que você escolher) ou Footswitch Only; veja [Plug-ins do próprio Curve](curve-plugins.md). Nos outros plug-ins: Native UI, a janela do próprio plug-in, ou Custom Controls, só os controles que você toca ao vivo, com um footswitch; veja acima. No Parametric EQ, EQ Graph fica no lugar de Custom Controls; veja [EQ e correção para fones de ouvido](eq-and-autoeq.md). |
| Show in Menu Bar Panel | Lista o plug-in no [painel da barra de menus](menu-bar-panel.md). Ativado por padrão, e desativado para plug-ins no master. |
| Import EQ from AutoEQ... | Aparece em nós Parametric EQ. Consulte [EQ e correção para fones de ouvido](eq-and-autoeq.md). |
| Import EQ from file... | Aparece em nós Parametric EQ. Consulte [EQ e correção para fones de ouvido](eq-and-autoeq.md). |
| Configure Audio I/O | Altera os layouts de canais de um plug-in e desativa ou oculta os pinos dele. Veja abaixo. |
| Exclude from Multi-Core Processing | Aparece para plug-ins. Mantém o plug-in fora dos outros núcleos que o Multi-Core Processing usa, para um plug-in que estala ou trava só quando ele está ativado. Vale para todas as instâncias do plug-in e não deixa nada mais rápido. Consulte [Referência de ajustes](settings.md). |
| Use Curve's Bypass | Aparece para plug-ins que têm bypass próprio, que o botão de bypass usa. Alguns plug-ins não respeitam o seu: ative esta opção, e o Curve coloca o plug-in em bypass por conta própria, passando a entrada direto adiante. Enquanto o Curve o mantém em bypass, um plug-in com latência não atrasa o som, e os outros caminhos não esperam por ele, então o tempo deles se desloca quando você o alterna. Ative também esta opção se o som de um plug-in em bypass não chega mais atrasado, mas o Curve ainda conta a latência dele. |
| Delay Live Sound to Match | Aparece para plug-ins com latência pelos quais o que você toca ao vivo não passa. Atrasa seu som ao vivo para alinhá-lo com o deste plug-in onde os dois se encontram. Desativado por padrão. |
| Apps Excluded from Loopback... | Aparece em nós Interface Loopback (In). Escolhe apps que tocam direto na interface de saída. Veja [Loopback e áudio do sistema](loopback.md). |
| Audio Settings... | Aparece em nós de entrada e saída de áudio. Abre Audio Settings. |
| Save Plug-in State | Salva os ajustes do plug-in em um arquivo. |
| Load Plug-in State | Carrega os ajustes do plug-in de um arquivo. |

## Configurar as entradas e saídas de um plug-in

Clique com o botão direito no nó de um plug-in e selecione Configure Audio I/O. Os pinos de um plug-in vêm em barramentos, como uma entrada estéreo principal e uma entrada de sidechain. Selecione um barramento pelo número e use:

- **Channel Layout:** define quantos canais o barramento tem. Layouts com mais de dois canais são agrupados pelo número de canais. Um plug-in surround ou ambisônico pode tratar de forma diferente dois layouts com o mesmo número de canais, então escolha o que corresponde ao seu áudio.
- **Enabled:** desativa o barramento, o que remove os pinos dele. Fica esmaecido se o plug-in não puder funcionar sem o barramento.
- **Shown:** oculta os pinos do barramento no grafo, mas o barramento continua funcionando. Use para arrumar um barramento que você não usa e que não pode ser desativado. Ocultar um barramento remove as conexões dele, e uma entrada oculta recebe silêncio. Shown fica esmaecido enquanto o barramento está desativado.

Um plug-in com várias saídas, como um instrumento multissaída, começa só com a saída principal ativa, como na maioria das DAWs. Ative as outras aqui. Se um plug-in não puder desativá-las, elas ficam ocultas. As entradas, como um sidechain, começam todas ativas.

Se o plug-in tiver um pino MIDI, MIDI Port tem seu próprio ajuste Shown. Um lado só com MIDI, como a entrada de um instrumento, tem apenas esse ajuste.

Alterar um layout ou ativar ou desativar um barramento desconecta todos os pinos do nó. Os ajustes são salvos com o preset. Quando você aponta para um nó com pinos ocultos, a barra de status indica isso.
