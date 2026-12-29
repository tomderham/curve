# Presets

Um preset armazena um grafo inteiro: seus plug-ins e os ajustes deles, conexões, roteamento de canais de áudio e mapeamentos MIDI. Alternar presets permite mudar os ajustes dos mesmos plug-ins, trocar por outros plug-ins ou alterar o roteamento de canais.

## Salvar um preset

1. Clique em Save... no [painel da barra de menus](menu-bar-panel.md) ou selecione Save As Preset... no menu do Curve. No editor, pressione ⇧⌘S.
2. Digite um nome e clique em Save.

As alterações não são salvas automaticamente no preset. Use Save As Preset... sempre que quiser mantê-las. Enquanto o preset atual tiver alterações não salvas, o título Presets do painel mostra modified. O título do editor então mostra Edited depois do nome do preset, com um ponto no botão de fechar. Qualquer alteração conta, inclusive os ajustes de um plug-in, à mão ou por MIDI, e colocá-lo em bypass ou silenciá-lo. O ponto em que está um Player, Score Viewer ou Loop Player não conta. Alguns plug-ins de terceiros não informam todas as mudanças feitas na janela deles, então elas podem não ser marcadas até o Curve ser aberto de novo, mas são salvas com o preset.

No editor, pressione ⌘S, ou selecione Save no menu do editor, para salvar o preset atual com o próprio nome. Uma [cena](#cenas) abre a janela Save Preset em vez disso, que informa quais outras cenas o salvamento atualiza.

O ⌘S não salva onde estão as janelas dos seus plug-ins, a menos que você confirme. O preset mantém o layout de janelas que já tem, então janelas que você abriu ou moveu por um momento não mudam como ele abrirá da próxima vez. Para salvar as janelas como estão agora, clique no botão de layout de janelas, ao lado do cadeado na barra superior do editor, e selecione Save Window Layout to, seguido do nome do preset. Se elas forem diferentes do layout salvo, o botão tem um ponto, e o ⌘S pergunta se você quer salvar o layout também. Se você escolher Save Preset Only, o Curve não pergunta de novo até você carregar o preset outra vez. Ou use Save As Preset... e marque Save window layout: já vem marcado quando você salva com um nome novo, mas não quando sobrescreve o preset atual. Veja [Layouts de janelas](editor.md#layouts-de-janelas).

Por padrão, se você sair do Curve com alterações não salvas, ele as mantém e as restaura quando abrir de novo, sem alterar o arquivo do preset. Carregar outro preset as descarta. Você também pode fazer o Curve criar um backup delas a cada 5 minutos, para que possam ser restauradas após um encerramento inesperado. Consulte a [Referência de ajustes](settings.md).

## Alterar um preset existente

1. Carregue o preset clicando nele no painel da barra de menus.
2. Faça suas alterações.
3. Selecione Save As Preset..., escolha o nome existente e confirme que deseja substituí-lo. Ou, no editor, pressione ⌘S.

## Alternar presets

Seus presets aparecem no [painel da barra de menus](menu-bar-panel.md), em ordem alfabética, com cada grupo de cenas reunido, e o atual tem uma marca de seleção. Clique em um para passar a ele imediatamente. O Curve não pergunta antes, então salve as alterações que quiser manter antes de alternar. Eles também aparecem no menu do Curve.

Enquanto o Curve é o app ativo, por exemplo com uma janela de plug-in à frente, o nome do preset carregado aparece na barra de menus do macOS, logo depois de Curve. Clique nele e escolha Show Presets para abrir o que o ícone da barra de menus abre, o painel ou o menu dele, onde você pode alternar, ou Show Editor. Um preset ainda não salvo aparece como Untitled. A janela [Transport](tools-and-playback.md#transport) também mostra o nome, o que é útil em um layout de palco. Enquanto o preset tiver um nó Master, ambos também mostram o nome do preset de master, depois de um ponto.

Você também pode alternar presets [pelo teclado](keyboard-shortcuts.md) ou [a partir de um controlador MIDI](midi-control.md). Para carregar diretamente um arquivo de preset, arraste-o para a janela do editor.

## Começar um preset novo

Para recomeçar, clique no ícone de menu no canto superior esquerdo da janela do editor e selecione New Preset, ou pressione ⌘N no editor. Escolha com o que o novo preset começa:

- **Blank**: Audio Input, Interface Loopback (In) e Audio Output, que ficam desconectados, então não há som até você conectá-los.
- **Blank, with Master**: o mesmo, com um nó Master no lugar de Audio Output, para um preset que envia ao [master](master.md). Já vem selecionado se o preset atual faz isso.
- **System Sound with EQ**: Interface Loopback (In) passando por um Parametric EQ até Audio Output, para corrigir o que o seu Mac reproduz para os seus fones ou a sua sala. O som do Mac passa pelo Curve assim que o preset é criado, e a janela do EQ se abre para você ajustá-lo. Veja [EQ e correção para fones de ouvido](eq-and-autoeq.md).

Todos os nós do grafo atual são substituídos. A menos que ele tenha só os nós com que um novo preset começa, o Curve avisa, porque os ajustes alterados na janela de um plug-in não são registrados como alterações. Selecione Save As Preset... para salvar antes a configuração atual, ou Discard and Create.

## Cenas

Se vários presets têm partes em comum, você pode transformá-los em cenas. Por exemplo, um rig de guitarra pode ter cenas para os sons limpo, crunch e solo de uma música, com o mesmo amplificador e os mesmos pedais, mas com pedais diferentes ligados ou ajustados de outra forma. Ou as cenas de um show podem compartilhar uma guitarra, um piano e um sintetizador, com um diferente tocando em cada uma. As cenas compartilham seus plug-ins e conexões, então você só faz uma alteração uma vez para atualizar todas. Cada cena continua no menu do Curve como qualquer outro preset, e você alterna para ela da mesma forma.

Para ter os mesmos plug-ins em presets que não têm mais nada em comum, use [o master](master.md). O que está nele fica no lugar seja qual for o preset escolhido, e ele tem presets próprios, que você escolhe separadamente. Ele serve para a correção de fones de ouvido ou caixas de som, um gravador, ou um piano que você queira à mão ao lado de qualquer preset. Você pode usar os dois: cenas para as partes de um rig que mudam juntas, e o master para o que permanece igual.

Cenas que compartilham entre si são marcadas com a mesma cor no painel da barra de menus, no menu do Curve e na janela Save Preset.

Alternar para outra cena é rápido: o Curve não carrega os plug-ins de novo, mas ajusta cada um como a cena o define, incluindo qualquer ajuste compartilhado que você tenha alterado desde o carregamento, para que você tenha a cena como foi salva. Se você adicionou ou removeu nós ou conexões desde que salvou, ou se falta um plug-in, a cena é carregada por completo.

O que cada cena guarda para si:

- Seu tempo e sua fórmula de compasso. Consulte [Tempo e transporte](editor.md).
- Se cada nó está em bypass ou silenciado. Um nó em bypass passa sua entrada direto adiante. Um nó silenciado não passa nada, então corta o caminho em que está. Consulte [Silenciar um nó](editor.md).
- Os ajustes dos nós definidos como Vary by Scene. Clique com o botão direito em um nó e selecione Vary by Scene, e ele mostra um pequeno selo de cartões empilhados.
- Seu layout de janelas: quais janelas de plug-in abrem com ela, onde ficam, se cada uma fica acima das outras e como cada uma está recortada. Um nó que você adiciona a uma cena não abre com os outros. Consulte [Janelas de plug-ins](editor.md).
- Se as janelas de plug-in dela estão bloqueadas.

Todo o resto é compartilhado: os outros nós e seus ajustes, conexões, roteamento de canais e mapeamentos MIDI. Altere um nó compartilhado em qualquer cena, salve, e todas as cenas recebem a alteração. Um nó definido como Vary by Scene continua compartilhando seus canais e conexões.

Para criar uma cena:

1. Carregue o preset do qual a nova cena deve partir.
2. Para cada plug-in que deve ter ajustes diferentes na nova cena, clique nele com o botão direito e selecione Vary by Scene.
3. Faça as alterações da nova cena. Para deixar um caminho de fora, silencie um nó nele.
4. Selecione Save As Preset..., digite um novo nome, escolha a opção Scene e clique em Save.

![A janela Save Preset, salvando uma nova cena de um rig de guitarra](images/save-preset@2x.png)

Antes de salvar, a janela Save Preset informa quais outras cenas serão atualizadas e cita os nós compartilhados cujos ajustes vão mudar nelas. Se uma alteração for só para esta cena, cancele, clique com o botão direito no nó e selecione Vary by Scene, depois salve de novo. Cada cena passa a guardar seus próprios ajustes para esse nó. Ela continua sendo uma cena, e as cenas continuam compartilhando todo o resto.

Para alterar uma cena, carregue-a, faça as alterações e salve-a com o mesmo nome. Salvar por cima de outra cena com a qual ela compartilha substitui essa cena, e ela continua sendo uma cena. Um nó que você adiciona aparece também nas outras cenas, em bypass, para que soem igual até você ativá-lo nelas. Um nó em bypass continua passando sua entrada adiante, então, para manter um caminho novo em silêncio nas outras cenas, silencie um dos nós dele nelas.

Para que uma cena deixe de compartilhar com as outras, clique nela com o botão direito na janela Save Preset e selecione Convert to Standalone Preset. Ela mantém seus ajustes atuais.

## Teclas e números de programa

Cada preset tem uma tecla que o seleciona enquanto o painel ou o menu do Curve está aberto, e um número de programa MIDI. Por padrão, eles seguem a ordem dos presets, então mudam quando você adiciona ou renomeia presets. Para fixar a tecla de um preset, clique nele com o botão direito no painel da barra de menus ou na janela Save Preset e selecione Key. Para fixar o número de programa, selecione Settings > Preferences..., depois a aba MIDI, e clique em Program Numbers.... Consulte [Atalhos de teclado](keyboard-shortcuts.md) e [Controle MIDI](midi-control.md). Você também pode dar teclas aos presets em Settings > Preferences..., na aba Keyboard: clique em Keys... ao lado de Preset Keys.

## Renomear ou apagar um preset

Na janela Save Preset, clique com o botão direito em um preset para renomeá-lo, movê-lo para o Lixo ou mostrá-lo no Finder. A tecla e o número de programa de um preset vão junto com ele quando você o renomeia.

Os presets são arquivos `.filtergraph` em `~/Library/Application Support/Curve/Presets/`, então você também pode gerenciá-los no Finder.

## Compartilhar um preset

Na janela Save Preset, clique com o botão direito no preset para mostrá-lo no Finder. Esse arquivo é o preset inteiro, então você pode enviá-lo a alguém ou publicá-lo no [Curve Forum](https://tomderham.github.io/curve/forum/). Para usar o de outra pessoa, coloque-o em `~/Library/Application Support/Curve/Presets/`. Abaixe o volume antes de carregá-lo, pois ele foi feito para outro equipamento.

Um preset não inclui plug-ins de outros fabricantes nem os arquivos que usa, como respostas de impulso, modelos NAM, partituras e faixas de acompanhamento. Diga de quais ele precisa. Quem for usá-lo instala os plug-ins e escolhe os arquivos de novo nos plug-ins que os usam.
