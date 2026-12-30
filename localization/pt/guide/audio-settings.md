# Ajustes de áudio e dispositivos

Selecione Settings > Audio Settings... para escolher seus dispositivos de áudio e MIDI.

## Escolher interfaces e canais

Selecione uma interface de saída e, se o seu preset usar uma, uma interface de entrada. Depois ative os canais desejados. Eles aparecem como pinos cinza nos nós Audio Input e Audio Output.

Se você estiver usando o [nó Interface Loopback (In)](loopback.md) do Curve, não precisa de uma interface de entrada.

O Curve só abre a interface de entrada enquanto houver algo conectado a um nó Audio Input no seu preset. O som pode parar por um instante quando a entrada é aberta, e de novo quando ela é fechada, alguns segundos depois de você desconectá-la. A entrada não é aberta nem fechada durante uma gravação.

O Curve lembra a taxa de amostragem, o tamanho do buffer e os canais de saída ativados de cada interface de saída, e os restaura quando você volta a ela.

As conexões de um preset com canais que a interface não tem, ou que você desativou, são mantidas e ficam em silêncio até os canais estarem disponíveis de novo. Desativar todas as entradas, por exemplo, silencia o que o nó Audio Input alimentava, e reativá-las restaura o sinal.

## Seguir a saída do macOS

Ative **Use output interface selected in macOS** para deixar o macOS escolher a saída do Curve. Quando você escolhe uma saída nos Ajustes do Sistema, na Central de Controle ou na barra de menus, o Curve passa o processamento para ela em cerca de um segundo. Se o seu preset usa o loopback, os outros apps ficam sem som até a mudança terminar. Se essa interface for desconectada, o Curve passa para a saída que o macOS usar em seguida. O menu Output do Curve fica esmaecido enquanto esta opção está ativa.

As conexões do seu preset com saídas que a nova interface não tem são mantidas, mas ficam em silêncio até você voltar a uma interface que as tenha. Uma correção feita para uma interface, como um EQ para determinados fones de ouvido, é aplicada a qualquer interface para a qual o macOS mudar.

Com a opção ativa, selecione **Default Presets for each output interface...** para escolher um preset para cada interface. Quando o macOS muda para uma interface, o Curve carrega o preset padrão dela. As interfaces definidas como None mantêm o preset carregado. Ative **Also load at launch** para carregar, ao iniciar o Curve, o preset padrão da interface que o macOS está usando, em vez do último preset usado. Se um preset padrão não for encontrado, o Curve mantém o preset atual e avisa na barra de status do editor.

## Manter o macOS na interface do Curve

**Force macOS system output to this interface** vem ativado por padrão. Ele mantém a saída de sistema do macOS definida como a interface de saída do Curve, para que o [nó Interface Loopback (In)](loopback.md) receba todo o áudio do sistema. Desative-o se quiser escolher a saída do sistema você mesmo. Ele fica esmaecido enquanto Use output interface selected in macOS está ativo, porque a saída do macOS passa a ser sempre a do Curve.

Selecione **Apps Excluded from Loopback...** para escolher apps que tocam direto na interface de saída em vez de passar pelo loopback. Veja [Loopback e áudio do sistema](loopback.md).

## Taxa de amostragem e tamanho do buffer

Selecione aqui a taxa de amostragem e o tamanho do buffer. Um buffer menor significa latência mais baixa, mas exige mais do seu Mac e pode causar falhas no áudio.

**Always enforce sample rate** vem desativado por padrão. Quando desativado, o Curve se adapta se a interface de áudio ou outro app mudar a taxa de amostragem do hardware. Quando ativado, o Curve força a taxa de volta à que você escolheu.

## Dispositivos MIDI

Ative as entradas e a saída MIDI que deseja usar. Use um nó MIDI Input ou MIDI Output para conectá-las aos plug-ins. Um controlador usado para [controle MIDI](midi-control.md) precisa estar ativado aqui.

## Quando os dispositivos mudam

O Curve cuida das mudanças de dispositivo mais comuns:

- Ele fica na interface que você selecionou, a menos que Use output interface selected in macOS esteja ativo. Se essa interface for desconectada, o Curve fica em silêncio em vez de passar para outra saída, como os alto-falantes do Mac.
- Ele reconecta e restaura o áudio quando a interface volta.
- Ele reinicia o áudio depois que o Mac sai do repouso.

## AirPods e troca automática

Os AirPods podem trocar automaticamente entre o Mac e seus outros dispositivos enquanto o Curve reproduz som, desde que nada esteja conectado a um nó Audio Input no seu preset. O macOS não os troca enquanto um app tiver uma entrada e uma saída de áudio abertas ao mesmo tempo. O nó Interface Loopback (In) não impede a troca.

Se o seu preset usa Audio Input com um dispositivo virtual como o BlackHole, os AirPods só podem trocar enquanto o Curve tiver liberado a interface. Para permitir isso, selecione Settings > Preferences... e ative Release audio interface when idle.

O Curve então libera a interface após 5 segundos de silêncio e a reabre quando outro app começa a usá-la. Enquanto ela está liberada, o painel da barra de menus e a barra de status do editor mostram Released while idle. Isso só acontece se o Curve puder ser reativado de forma confiável, então a interface não é liberada nestes casos:

- Um microfone físico ou uma entrada de linha está conectado pelo nó Audio Input no seu preset. Dispositivos virtuais como o BlackHole não têm problema.
- Outro app está usando o dispositivo.
- O Curve está ocupado, por exemplo gravando.
