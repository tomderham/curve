# Primeiros passos com o Curve

O Curve requer macOS Sonoma 14.2 ou posterior, em Apple silicon ou Intel.

## Instalar o Curve

1. Baixe o Curve na [versão mais recente](https://github.com/tomderham/curve/releases/latest/download/Curve_Installer.dmg).
2. Abra a imagem de disco e arraste `Curve.app` para a pasta Aplicativos ao lado.
3. Abra o Curve pela pasta Aplicativos. Se você abri-lo pela imagem de disco, o Curve se oferece para se mover para lá: clique em Move to Applications.

O Curve fica na barra de menus. A janela do editor abre no primeiro uso. Depois disso, o Curve inicia sem nenhuma janela aberta, e só aparece no Dock enquanto o editor ou uma janela de plug-in estiver aberta.

Clique no ícone do Curve na barra de menus para abrir o [painel da barra de menus](menu-bar-panel.md), onde você alterna presets e abre o editor. O menu do Curve é o ícone de menu no canto superior esquerdo da janela do editor. Os itens de ajustes, como Audio Settings... e Preferences..., ficam no submenu Settings dele e no menu de engrenagem no canto superior direito do painel.

## Procurar plug-ins

Pule esta etapa se você quiser usar apenas os plug-ins integrados do macOS, como o AUNBandEQ, ou [os plug-ins do próprio Curve](curve-plugins.md).

Na primeira vez que é aberto, o Curve oferece escanear os plug-ins que já estão no seu Mac: clique em Scan Now. Para escanear depois, ou de novo:

1. Selecione Settings > Plug-in Manager.
2. Clique em Scan for New Plug-ins. Ele procura plug-ins AU, VST3 e LV2, pulando um formato que não tenha nenhum instalado. Isso pode demorar um pouco, e o macOS pode pedir que você permita que o Curve acesse pastas usadas por plug-ins.
3. Feche a janela.

O botão More..., ao lado, tem as outras opções, como limpar a lista. Em Plug-in Formats, desmarque um formato que você não usa, por exemplo VST3 se você só usa plug-ins AU: os plug-ins dele são retirados da lista e as buscas o deixam de fora. Presets que usam algum deles continuam a carregá-lo, e os AU integrados do macOS sempre permanecem. Marque-o de novo para procurá-lo.

Quando plug-ins são instalados, atualizados ou removidos, mesmo com o Curve aberto, o Curve pergunta se você quer atualizar a lista, para que ela não fique desatualizada. Clique em Update List para procurar apenas os que mudaram. Se algum deles for um plug-in que você usou desde que o Curve foi aberto, o Curve oferece em seguida reiniciar, porque o macOS continua executando a versão carregada primeiro até o Curve ser encerrado. Para não ser mais perguntado, desmarque Ask When Plug-ins Change em More....

## Escolher seus dispositivos de áudio

1. Selecione Settings > Audio Settings...
2. Selecione a interface de saída e, a menos que esteja usando [loopback](loopback.md), a interface de entrada. Enquanto não houver interface de saída, a barra de status na parte inferior do editor mostra No audio interface: clique para abrir o Audio Settings.
3. Selecione os canais desejados, além da taxa de amostragem e do tamanho do buffer.
4. Se você usa MIDI, selecione suas interfaces MIDI.
5. Feche a janela.

## Criar seu primeiro preset

Um preset é uma cadeia de nós conectados no editor. Se o editor não estiver aberto, clique em Show Editor na parte inferior do painel da barra de menus.

1. Você verá os nós Audio Input, Interface Loopback (In) e Audio Output, com pinos cinza para os canais ativados.
2. Clique com o botão direito no fundo do editor e selecione um plug-in. O nó dele aparece com as entradas em cima e as saídas embaixo. Ou clique no + no canto superior esquerdo do editor e procure um.
3. Arraste de um pino cinza do nó de entrada até um pino de entrada do plug-in.
4. Arraste dos pinos de saída do plug-in até o nó Audio Output.
5. Clique duas vezes no nó do plug-in para abrir a janela dele e ajustá-lo.
6. Selecione Save As Preset... no menu do Curve e dê um nome ao preset.

Isso é tudo de que um preset precisa. Se você quiser a mesma correção para fones de ouvido ou caixas de som, ou outros plug-ins, depois de cada preset, mais tarde pode ligar seus presets a um nó Master em vez de diretamente ao Audio Output. Veja [O master](master.md).

Se um preset não usar o nó Interface Loopback (In), remova-o ou, pelo menos, deixe os pinos dele desconectados. Caso contrário, ele pode silenciar seu áudio.

Tenha cuidado com roteamentos incomuns. O Curve tem alguma proteção contra loops de realimentação, mas uma configuração ruim ainda pode danificar equipamentos ou sua audição.

## Concluir a configuração

- Na primeira vez que é aberto, o Curve pergunta se deve abrir ao fazer login. Para mudar isso depois, selecione Settings > Preferences... e ative ou desative Open at Login.
- As verificações automáticas de atualização vêm ativadas por padrão. Para desativá-las, selecione Settings > Preferences... e desative Auto-Check for App Updates.

## Próximos passos

- [O painel da barra de menus](menu-bar-panel.md)
- [Presets](presets.md)
- [O master](master.md)
- [EQ e correção para fones de ouvido](eq-and-autoeq.md)
- [Loopback e áudio do sistema](loopback.md)
