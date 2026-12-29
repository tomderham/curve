# O painel da barra de menus

Clique no ícone do Curve na barra de menus para abrir o painel. É nele que você alterna presets, liga e desliga plug-ins e define a saída do Curve, sem abrir o editor. Clique em qualquer lugar fora dele, ou pressione Esc, para fechá-lo.

![O painel da barra de menus, com presets, presets de master, plug-ins e saída](images/menu-bar-panel@2x.png)

Se você prefere o menu simples que versões anteriores do Curve abriam pelo ícone, selecione Settings > Preferences..., depois a aba Menu Bar, e ative Use legacy menu.

## Cabeçalho

O cabeçalho mostra a interface de saída e sua taxa de amostragem. Aponte para ele para ver o tamanho do buffer e a latência dos plug-ins. Se o Curve tiver liberado a interface enquanto nada está tocando, ele mostra Released while idle. Consulte [AirPods e troca automática](audio-settings.md). Se algo impede o Curve de ouvir sua entrada ou o loopback, como o macOS não permitir que ele use o microfone, um aviso abaixo do cabeçalho mostra isso, com um botão que abre o que resolve.

Clique na engrenagem para abrir o menu Settings: Audio Settings..., Plug-in Manager, Preferences..., Restore Window Layout, Lock Plug-in Windows for This Preset, Curve Help, Curve Forum, About Curve e Quit Curve.

## Presets

Seus presets aparecem em ordem alfabética, com cada grupo de [cenas](presets.md) reunido em um cartão, marcado com a sua cor na borda. O preset atual tem uma marca de seleção. Clique em um preset para alternar para ele.

A tecla ao lado de cada preset o seleciona enquanto o painel está aberto. Clique com o botão direito em um preset e selecione Key para dar a ele uma tecla própria. Consulte [Alternar presets pelo teclado](keyboard-shortcuts.md).

Quando o preset atual tem alterações não salvas, o título mostra Presets • modified. Clique em Save... para salvá-lo. Consulte [Presets](presets.md).

## Master

Enquanto o preset atual tiver um nó Master, uma coluna Master ao lado dos seus presets lista os seus presets de master. O atual tem uma marca de seleção. Clique em um para trocar o master para ele. Um ponto laranja ao lado do título indica que o preset de master tem alterações não salvas. Veja [O master](master.md).

## Ferramentas (Tools)

Desativado por padrão. Ative-o na aba Menu Bar das Preferences. Se o preset tiver ferramentas, como o Transport ou o Score Viewer, há um botão para cada uma. Ele fica aceso enquanto a janela da ferramenta está aberta. Clique nele para abrir ou fechar a janela. Para deixar uma de fora, clique com o botão direito no chip dela no editor e desative Show in Menu Bar Panel. Consulte [Curve Plug-ins](curve-plugins.md).

## Plug-ins

Os plug-ins do preset atual aparecem com um interruptor para ligar ou desligar cada um e um botão para abrir ou fechar a janela dele. Plug-ins em bypass e silenciados ficam esmaecidos, e os silenciados indicam isso. Um plug-in Meter mostra seu nível. Clique na seta ao lado dele para mostrar suas leituras, como a janela dele as mostra. Um Tuner mostra a nota que ouve e um ponto indicando quanto ela está desafinada. Clique na seta ao lado dele para ver um ponteiro e as cordas, e use o interruptor dele para silenciar a saída enquanto afina.

Enquanto o preset tiver um nó Master, os plug-ins do [master](master.md) também podem ser listados, sob um título Master depois dos do preset. Eles ficam de fora a menos que você peça: no editor do master, clique com o botão direito no nó de um plug-in e selecione Show in Menu Bar Panel. Bypass Effects não os coloca em bypass.

Clique com o botão direito em um plug-in para mais opções: abrir ou fechar a janela dele, Keep Window on Top (veja [Janelas de plug-ins](editor.md)), Bypass, Mute ou Hide from Menu Bar Panel. Para mostrar de novo um plug-in oculto, clique com o botão direito no nó dele no editor e selecione Show in Menu Bar Panel.

Clique em Bypass Effects para colocar todos os efeitos do preset em bypass de uma vez, para comparar o som com e sem eles. Fontes de áudio, como instrumentos, o Player e o Looper, continuam funcionando, assim como os Meters, os Tuners e o Chords. Clique em Turn Effects On para ligá-los de novo. Isso não altera o preset.

## Tempo

Desativado por padrão. Ative-o na aba Menu Bar das Preferences. Mostra o tempo do preset, no qual você pode clicar para digitar um valor, a fórmula de compasso, Tap e Play/Stop para o transporte. Consulte [Tempo e transporte](editor.md).

## Saída (Output)

Estes controles se aplicam a tudo o que o Curve reproduz, em todos os presets:

- **Mono:** mistura cada par de saídas em mono.
- **Dim:** abaixa a saída do Curve em 20 dB.
- **Mute:** silencia a saída do Curve.

Eles ficam ativos até você desativá-los, e a barra de status do editor indica quando um deles está ativo. Você também pode mapeá-los para um controlador MIDI. Veja [Controle MIDI](midi-control.md).

O controle deslizante define o volume da própria interface de saída, como o menu de volume do macOS. Se a interface não tiver um volume que o macOS possa ajustar, o controle deslizante ajusta o volume do próprio Curve. Para que as teclas de volume do seu teclado também ajustem o volume do Curve, ative-as em Volume Keys, na aba Keyboard de Settings > Preferences.... Consulte [Ajustar o volume do Curve com as teclas de volume](keyboard-shortcuts.md). Se não houver nenhum volume que ele possa ajustar, ele não aparece. O medidor à direita mostra o nível de saída do Curve.

## Rodapé

- **Show Editor:** abre o editor. Quando ele está aberto, o botão o oculta, ou o traz para a frente se estiver atrás de outras janelas ou em outro Space.
- **Hide Plug-in Windows:** oculta juntas as janelas de plug-in abertas do preset, e Show Plug-in Windows as traz de volta. Consulte [Janelas de plug-ins](editor.md).

Quando o Curve está no Dock, você também pode clicar com o botão direito no ícone dele ali para ter os mesmos dois comandos.

## Personalizar o painel

Selecione Settings > Preferences..., depois a aba Menu Bar:

| Item | O que faz | Padrão |
|---|---|---|
| Use legacy menu | Clicar no ícone da barra de menus abre o menu do Curve em vez do painel. | Desativado |
| Menu Bar Panel Shows | Escolha quais seções mostrar: Tools, Plug-ins, Output controls, Output volume, Output level meter e Tempo and transport. | Todas, exceto Tools e Tempo and transport |
| Panel Background | Frosted (same as macOS menus), Liquid Glass, que segue o ajuste Liquid Glass em Ajustes do Sistema > Aparência, ou Solid. | Frosted |
| Panel Appearance | Follow System, Light ou Dark. | Follow System |
