# Referência de ajustes

O menu Settings é a engrenagem no canto superior direito do [painel da barra de menus](menu-bar-panel.md) e o submenu Settings do menu do Curve, no canto superior esquerdo do editor.

| Item | O que faz |
|---|---|
| Audio Settings... | Escolhe os dispositivos de áudio e MIDI. Consulte [Ajustes de áudio e dispositivos](audio-settings.md). |
| Plug-in Manager | Procura e gerencia plug-ins. Consulte [Primeiros passos](getting-started.md). |
| Preferences... | Abre a janela Preferences, abaixo. |
| Restore Window Layout | No menu do painel. Deixa as janelas de plug-in do preset de novo como seu layout as tem. Consulte [Layouts de janelas](editor.md). |
| Lock Plug-in Windows for This Preset | No menu do painel. Trava no lugar as janelas de plug-in do preset. Consulte [Janelas de plug-ins](editor.md). |
| Curve Help | Abre este guia. |
| Curve Forum | Abre o Curve Forum no navegador, para pedir ajuda, compartilhar presets e sugerir ideias. |
| About Curve | Mostra a versão e os detalhes da licença. |
| Quit Curve | Encerra o Curve e para o processamento de áudio. |

## Preferências (Preferences)

A janela Preferences tem cinco abas. Ela pode ficar aberta enquanto você usa o Curve.

### Geral (General)

| Item | O que faz | Padrão |
|---|---|---|
| Open at Login | Inicia o Curve quando você faz login. | |
| Prevent macOS from automatically sleeping | Impede que o Mac entre em repouso por inatividade enquanto o áudio do Curve está funcionando. | Desativado |
| Release audio interface when idle | Libera a interface após 5 segundos de silêncio, para que os AirPods possam trocar automaticamente mesmo que o seu preset use uma entrada de áudio virtual. Consulte [Ajustes de áudio](audio-settings.md). | Desativado |
| Protect against sudden loud output | Logo após uma interrupção do áudio, mantém a saída do Curve mais ou menos no volume anterior e a silencia por um instante se continuar muito mais alta, como numa microfonia. Não é possível conter tudo de imediato, então use um volume sensato, principalmente com fones de ouvido. | Ativado |
| Show plug-in windows on all Spaces | Mostra as janelas de plug-in em todos os Spaces, em vez de só naquele em que estão. | Desativado |
| Show Dock Icon | Never, While a Window Is Open ou Always. While a Window Is Open vale para o editor e as janelas de plug-in, incluindo as ocultas. Com um ícone no Dock, o Curve também aparece no alternador Command-Tab, e clicar no ícone traz para a frente as janelas de plug-in, mostrando-as se estiverem ocultas, e o editor, se estiver aberto. Se nenhuma janela estiver aberta, abre o editor. Clique no ícone com o botão direito para ter os botões do editor e das janelas de plug-in da parte inferior do painel da barra de menus. | While a Window Is Open |
| Multi-Core Processing | Automatic ou Off. Quando um preset é pesado, Automatic processa ao mesmo tempo, em outros núcleos, os plug-ins em ramos separados: instrumentos com efeitos próprios, por exemplo. Plug-ins um após o outro em uma cadeia continuam se revezando em um núcleo. Off processa tudo em um núcleo. Consulte [Veja quanto cada nó consome](editor.md). | Automatic |
| When a preset's plug-in windows are locked: Title bars show | Only the Name: a barra de título de cada janela bloqueada mostra o nome dela, sem os botões, e as janelas ficam como foram organizadas. Nothing: as janelas de plug-in bloqueadas mostram só o plug-in. Consulte [Janelas de plug-ins](editor.md). | Only the Name |
| When a preset's plug-in windows are locked: Show a backdrop behind them | Cobre a mesa atrás das janelas de plug-in bloqueadas. | Ativado |
| Unsaved changes to current preset: Save when Curve quits and restore on re-open | Mantém as alterações não salvas do preset carregado, incluindo os ajustes dos plug-ins, e as restaura na próxima vez que o Curve abrir. O arquivo do preset não é alterado a menos que você o salve, e as alterações são descartadas se outro preset for carregado. O Curve pergunta antes de restaurar se não tiver sido encerrado corretamente, se tiver sido solicitado a abrir outro preset ou se a interface em uso tiver outro preset padrão. | Ativado |
| Unsaved changes to current preset: Save backup every 5 minutes and restore on re-open after unexpected quit | Também as salva enquanto o Curve está em execução, para que possam ser restauradas após uma falha. Alguns plug-ins seguram o áudio por um instante enquanto seus ajustes são salvos. | Desativado |
| Auto-Check for App Updates | Procura novas versões automaticamente. | Ativado |
| Check for Updates... | Procura uma nova versão agora. | |
| Record audio diagnostics for 24 hours | Registra como o áudio está funcionando, para ajudar a encontrar a causa de estalos, falhas ou latência. Desliga sozinho após 24 horas. Show Log in Finder mostra o arquivo. Consulte [Solução de problemas](troubleshooting.md). | Desativado |

### Barra de menus (Menu Bar)

| Item | O que faz | Padrão |
|---|---|---|
| Use legacy menu | Clicar no ícone da barra de menus abre o menu do Curve em vez do painel. | Desativado |
| Menu Bar Panel Shows | Quais seções o painel mostra: Tools, Plug-ins, Output controls, Output volume, Output level meter e Tempo and transport. | Todas, exceto Tools e Tempo and transport |
| Panel Background | Frosted (same as macOS menus), Liquid Glass, que segue o ajuste Liquid Glass em Ajustes do Sistema > Aparência, ou Solid. | Frosted |
| Panel Appearance | Follow System, Light ou Dark. | Follow System |

Consulte [O painel da barra de menus](menu-bar-panel.md).

### Arquivos (Files)

| Item | O que faz | Padrão |
|---|---|---|
| Recordings | Onde o Audio Recorder salva as gravações e onde o Looper primeiro sugere salvar os loops. | Mesa |
| Scores | Onde o Score Viewer procura primeiro quando você abre uma partitura. | Documentos |
| Backing Tracks | Onde o Player procura primeiro quando você adiciona faixas. | Música |
| Impulse Responses | Onde o IR Loader procura primeiro quando você abre uma IR, e as IRs que ele percorre enquanto nenhuma está aberta. | Documentos |
| NAM Models | Onde o NAM Loader procura primeiro quando você abre um modelo, e os modelos que ele percorre enquanto nenhum está aberto. | Documentos |

Clique em Choose... para escolher uma pasta. Se uma pasta escolhida não existir mais, o Curve usa a padrão. Consulte [Curve Plug-ins](curve-plugins.md).

### Teclado (Keyboard)

| Item | O que faz | Padrão |
|---|---|---|
| Volume Keys | Permite que as teclas de volume do teclado ajustem o volume de saída do Curve, ou só o volume do Interface Loopback (In), em interfaces sem controle de volume próprio. Consulte [Atalhos de teclado](keyboard-shortcuts.md). | Desativado |
| Show Volume Overlay | Mostra o volume do Curve sob o ícone de Som na barra de menus quando as teclas de volume o alteram. | Ativado |
| Global Menu Shortcut | Define uma combinação de teclas que abre o painel da barra de menus de qualquer lugar. Consulte [Atalhos de teclado](keyboard-shortcuts.md). | Desativado |
| Plug-in Windows Shortcut | Define uma combinação de teclas que mostra ou oculta as janelas de plug-in do preset de qualquer lugar. | Desativado |
| Window Layout Shortcut | Define uma combinação de teclas que deixa as janelas de plug-in do preset de novo como o layout de janelas as tem, de qualquer lugar. | Desativado |
| Preset Keys | Clique em Keys... para ver a tecla que seleciona cada preset enquanto o painel ou o menu do Curve está aberto, e dar aos presets teclas próprias. Consulte [Atalhos de teclado](keyboard-shortcuts.md). | Automático |

### MIDI

| Item | O que faz | Padrão |
|---|---|---|
| Program Change Selects Preset | Os program changes de um controlador carregam presets. Consulte [Controle MIDI](midi-control.md). | Desativado |
| Program Numbers... | Dá aos presets números de programa próprios. | Automático |
| Next Preset Control, Previous Preset Control | Botões de um controlador que percorrem os presets. | |
| Clear Preset Controls | Remove essas duas atribuições de botão. | |
| Show/Hide Windows, Restore Layout, Mono, Dim, Mute Output | Botões de um controlador que mostram ou ocultam as janelas de plug-in, deixam-nas de novo como o layout de janelas as tem, ou acionam os interruptores de saída do Curve. Consulte [Controles para todo o app](midi-control.md). | |
| Next Master, Previous Master | Botões de um controlador que trocam para o [preset de master](master.md) seguinte ou anterior. | |

Os mapeamentos MIDI do próprio preset carregado ficam em MIDI Mappings..., no menu do editor. Veja [Controle MIDI](midi-control.md).
