# Solução de problemas

## Não há som, ou alguns canais estão mudos

- Se a barra de status na parte inferior do editor mostrar uma mensagem em laranja, clique nela. Ela abre o que resolve, por exemplo a página dos Ajustes do Sistema onde você permite que o Curve use o microfone ou grave o áudio do sistema. O painel da barra de menus mostra o mesmo aviso abaixo do cabeçalho.
- Verifique se os nós estão conectados por todo o caminho até o Audio Output.
- Se o nó Interface Loopback (In) estiver em um preset mas você não o estiver usando, remova-o ou deixe os pinos dele desconectados. Consulte [Loopback](loopback.md).
- Se você desconectou a interface selecionada, o Curve fica em silêncio até ela voltar, em vez de usar outra saída. Para usar outra, selecione-a em Audio Settings.
- Se o som parar com um preset pesado, espere alguns segundos: quando o macOS deixa de pedir áudio ao Curve, o Curve reinicia a interface e avisa na barra de status. Se acontecer de novo, coloque alguns plug-ins em bypass ou escolha um buffer maior em Audio Settings.
- Verifique se nenhum nó está em bypass ou silenciado, e se os canais certos estão ativados em [Audio Settings](audio-settings.md).

## O Curve Help diz que o conteúdo não está disponível

O Curve Help só abre quando o Curve está na pasta Aplicativos. Mova-o para lá e tente de novo.

## Não encontro o Curve depois de abri-lo

O Curve fica na barra de menus e normalmente não abre nenhuma janela. Clique no ícone dele na barra de menus e depois em Show Editor, na parte inferior do painel. Por padrão, o Curve só fica no Dock enquanto o editor ou uma janela de plug-in estiver aberta. Para mantê-lo lá, selecione Settings > Preferences... e defina Show Dock Icon como Always.

## Clicar no ícone do Curve na barra de menus me leva para outro Space

Com Show Dock Icon definido como Never, o Curve não tem barra de menus própria, então, enquanto ele é o app ativo, a barra de menus continua pertencendo ao app que você usou antes. Clicar na barra de menus torna esse app ativo de novo e, se a opção "Ao mudar para um aplicativo, ir para um Space com janelas desse aplicativo abertas" estiver ativa em Ajustes do Sistema > Mesa e Dock, o macOS vai para o Space desse app. Defina Show Dock Icon como While a Window Is Open ou Always em Settings > Preferences....

## Minhas alterações em um preset sumiram

O Curve não salva as alterações no preset automaticamente. Use Save As Preset... e substitua o preset existente. O Curve mantém as alterações não salvas quando é encerrado, mas carregar outro preset as descarta. Consulte [Presets](presets.md).

## Um plug-in não aparece no menu

Selecione Settings > Plug-in Manager e clique em Scan for New Plug-ins. Consulte [Primeiros passos](getting-started.md).

Se ele aparecer em vermelho no fim da lista do Plug-in Manager, com Scan failed como categoria, o plug-in travou ou levou mais de 30 segundos para carregar, e as buscas agora o ignoram. Clique nele com o botão direito e selecione Retry Scan, ou selecione Remove from List para tirá-lo da lista. Para tentar de novo todos os plug-ins que falharam, clique em More... e selecione Retry Failed Plug-ins.

## Um plug-in tem o número errado de pinos

Clique com o botão direito no nó dele e selecione Configure Audio I/O.

## A taxa de amostragem fica mudando

Outro app pode estar mudando a taxa de amostragem do hardware. Para que o Curve a force de volta, ative Always enforce sample rate em [Audio Settings](audio-settings.md).

## A barra de status mostra Released while idle

Release audio interface when idle está ativado, e o Curve liberou a interface porque nada estava tocando. Ele retoma a interface quando o som começa. Consulte [Ajustes de áudio e dispositivos](audio-settings.md).

## Um plug-in continua atuando quando está em bypass

Alguns plug-ins têm um bypass próprio, que o botão de bypass do nó usa, mas não o respeitam. O botão então mostra o plug-in em bypass enquanto ele continua processando. Clique com o botão direito no nó e selecione Use Curve's Bypass: o Curve passa a colocar o plug-in em bypass por conta própria. Consulte [Menu do nó](editor.md).

## O áudio estala com um preset pesado

Clique com o botão direito no fundo do editor e selecione Show Processing Load para ver quais plug-ins consomem mais. Verifique se o Multi-Core Processing está em Automatic em Preferences. Ele distribui entre núcleos os plug-ins em ramos separados, mas plug-ins um após o outro em uma cadeia continuam se revezando em um núcleo, então uma cadeia longa de plug-ins pesados ainda pode ser demais. Um tamanho de buffer maior em [Audio Settings](audio-settings.md) dá mais tempo a cada plug-in, ao custo de latência. Consulte [Veja quanto cada nó consome](editor.md).

## Um plug-in estala ou trava só com o Multi-Core Processing

Alguns plug-ins mais antigos não funcionam quando duas cópias deles rodam ao mesmo tempo. Clique com o botão direito no nó do plug-in e selecione Exclude from Multi-Core Processing, que mantém todas as cópias dele em um núcleo. Se isso não ajudar, coloque o Multi-Core Processing em Off em Preferences.

## Não sei o que está causando estalos, falhas ou latência

Em Preferences, ative Record audio diagnostics for 24 hours, use o Curve até o problema acontecer e anote a hora. Clique em Show Log in Finder para ver o registro. Ele lista cada bloco que o Curve não terminou a tempo e os plug-ins que mais demoraram, cada vez que o macOS chamou o Curve com atraso, cada vez que o [loopback](loopback.md) ficou sem dados, a latência da interface e de cada plug-in, e como o trabalho foi dividido entre os núcleos. Se nada estiver listado nessa hora, o Curve deu conta: verifique os próprios plug-ins, a interface e seus cabos, e outros apps.

O registro fica no seu Mac, a menos que você o envie a alguém. Ele contém os nomes dos seus dispositivos de áudio, presets e plug-ins, mas nenhum áudio. Se você relatar um problema, anexe o registro e diga quando o problema aconteceu.

## Um plug-in não desliga com Bypass Effects

Bypass Effects só coloca efeitos em bypass. Fontes de áudio, como instrumentos, o Player e o Looper, e os Meters continuam funcionando, pois colocá-los em bypass só os deixaria em silêncio. Para desligar um deles, use o interruptor dele.

## Os AirPods não trocam automaticamente

Verifique se há algo conectado a um nó Audio Input no seu preset. O macOS não troca os AirPods enquanto o Curve tiver uma entrada de áudio aberta, então desconecte-a se não precisar dela. Para ouvir o que o Mac reproduz, use o nó Interface Loopback (In) no lugar dela. Se você precisa de Audio Input com um dispositivo virtual como o BlackHole, selecione Settings > Preferences... e ative Release audio interface when idle. Consulte [Ajustes de áudio e dispositivos](audio-settings.md).

## As teclas de volume não mudam o volume do Curve

- Verifique se Volume Keys, na aba Keyboard de Settings > Preferences..., não está definido como Off.
- Se a aba Keyboard mostrar Allow Accessibility Access..., clique nele e ative o Curve em Acessibilidade. Se o Curve já estiver ativado lá, desative-o e ative-o de novo.
- Com When macOS Can't Control the Interface's Volume, o macOS fica com as teclas se puder ajustar o volume dos canais pelos quais o Curve toca, ou se a saída do macOS não for a interface de saída do Curve. Ative Force macOS system output to this interface em Audio Settings, ou selecione Always. Consulte [Atalhos de teclado](keyboard-shortcuts.md).
- Com Control Interface Loopback Volume, o Curve só usa as teclas enquanto o preset tiver um nó Interface Loopback (In) conectado. Consulte [Loopback](loopback.md).

## O Curve não responde ao meu controlador MIDI

Verifique se o controlador está ativado em MIDI inputs em Audio Settings e se o mapeamento foi salvo com o preset. Veja [Controle MIDI](midi-control.md).

## Nada disso ajuda

Pergunte no [Curve Forum](https://tomderham.github.io/curve/forum/). Ele também está no menu Settings, como Curve Forum. Diga o que aconteceu, quais versões do Curve e do macOS você tem e qual interface de áudio e quais plug-ins usa. Qualquer pessoa pode ler o fórum. Para escrever, é preciso ter uma conta gratuita.
