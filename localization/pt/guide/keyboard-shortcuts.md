# Atalhos de teclado

## Abrir o painel da barra de menus de qualquer lugar

O atalho global abre o [painel da barra de menus](menu-bar-panel.md), ou o menu do Curve se você usa o menu antigo, mesmo quando outro app está em primeiro plano. Ele fica desativado até você configurá-lo.

1. Selecione Settings > Preferences..., depois a aba Keyboard, e clique em Change... ao lado de Global Menu Shortcut.
2. Clique em Record Shortcut e pressione uma combinação de teclas que inclua Command, Option ou Control. Pressione Esc para cancelar.
3. Clique em Save.

Clique em Reset to Default para usar ⌥⇧C, ou em Disable para desativar o atalho.

## Mostrar ou ocultar as janelas de plug-in de qualquer lugar

O Plug-in Windows Shortcut mostra ou oculta juntas as janelas de plug-in do preset atual, mesmo quando outro app está em primeiro plano. Ele fica desativado até você configurá-lo: clique em Change... ao lado de Plug-in Windows Shortcut na aba Keyboard e grave um atalho como acima. Ele não tem valor padrão. Consulte [Janelas de plug-ins](editor.md).

## Restaurar o layout de janelas de qualquer lugar

O Window Layout Shortcut deixa as janelas de plug-in do preset atual de novo como o layout de janelas as tem, mesmo quando outro app está em primeiro plano. Ele fica desativado até você configurá-lo: clique em Change... ao lado de Window Layout Shortcut na aba Keyboard e grave um atalho como acima. Ele não tem valor padrão. Consulte [Janelas de plug-ins](editor.md).

## Ajustar o volume do Curve com as teclas de volume

Algumas interfaces de áudio não têm um controle de volume que o macOS possa usar, então as teclas de volume do teclado não fazem nada. Em vez disso, o Curve pode usar as teclas para ajustar o próprio volume de saída.

1. Selecione Settings > Preferences..., depois a aba Keyboard. Defina Volume Keys como When macOS Can't Control the Interface's Volume.
2. Quando o macOS pedir, dê ao Curve acesso de Acessibilidade em Ajustes do Sistema > Privacidade e Segurança > Acessibilidade. O Curve precisa disso para capturar as teclas.

O Curve então mostra seu próprio indicador de volume sob o ícone de Som na barra de menus, como o macOS faz.

- As teclas de volume avançam em 16 níveis, como no macOS. Mantenha Shift e Option pressionadas com uma tecla de volume para passos mais finos.
- A tecla de silenciar desliga e liga a saída do Curve.

O Curve só usa as teclas enquanto a saída do macOS for a interface de saída do Curve e o macOS não puder ajustar o volume dos canais pelos quais o Curve toca. Isso inclui interfaces sem nenhum controle de volume e interfaces cujo controle de volume do macOS cobre só alguns dos canais, não aqueles pelos quais o Curve toca. Caso contrário, as teclas funcionam normalmente no macOS. Para que as teclas sempre ajustem o volume do Curve, selecione Always.

Por padrão, o volume do Curve se aplica a tudo o que o Curve envia para a saída, depois dos seus plug-ins. Para ajustar só o volume do áudio do macOS e de outros apps, selecione Control Interface Loopback Volume no menu abaixo de Volume Keys. As teclas então abaixam apenas o nó [Interface Loopback (In)](loopback.md), de modo que o áudio do Audio Input e dos plug-ins de instrumento no Curve mantém seu nível. Se o preset não tiver um nó Interface Loopback (In) conectado, as teclas funcionam normalmente no macOS. Selecione Control Curve's Output Volume para voltar.

O volume do Curve vale quando as teclas o ajustam e quando a interface não tem um volume que o macOS possa ajustar, pois nesse caso é ele que o controle deslizante do [painel da barra de menus](menu-bar-panel.md) ajusta. Nos demais casos, o Curve toca em nível máximo. O Curve o lembra quando você sai. No volume máximo, o áudio fica intacto.

Para ocultar o indicador, desative Show Volume Overlay na aba Keyboard.

## Alternar presets pelo teclado

Enquanto o painel da barra de menus ou o menu do Curve estiver aberto, pressione uma tecla para selecionar um preset. A tecla aparece ao lado de cada preset.

| Presets | Teclas |
|---|---|
| 1 a 10 | 1 a 0 |
| 11 a 20 | Option com 1 a 0 |
| 21 a 30 | Shift com 1 a 0 |

Por exemplo, pressione o atalho global e depois 2 para passar para o seu segundo preset a partir de qualquer app.

Por padrão, as teclas seguem a lista na ordem em que o painel mostra os presets, então a tecla de um preset muda quando presets são adicionados ou renomeados. Para dar a um preset uma tecla própria, clique nele com o botão direito no painel da barra de menus ou na janela Save Preset, selecione Key e escolha uma tecla. Os outros presets ficam com as teclas que sobrarem. Selecione Automatic, from Its Place in the List para voltar. Para ver e definir as teclas de todos os presets em uma só lista, selecione Settings > Preferences..., depois a aba Keyboard, e clique em Keys... ao lado de Preset Keys.

## No editor

| Tecla | Ação |
|---|---|
| ⌘N | Novo preset, ou um novo preset de master enquanto você edita o master |
| ⌘S | Salvar o preset, ou o preset de master, com o próprio nome |
| ⇧⌘S | Save As Preset..., ou Save Master Preset As... |
| Esc | Voltar do master para o preset |

## No editor, durante o MIDI Learn ou o recorte

| Tecla | Ação |
|---|---|
| Esc | Termina o MIDI Learn ou o recorte de uma janela de plug-in |
| Delete | Remove o mapeamento do controle selecionado, durante o MIDI Learn |

Esc ou Return também terminam o recorte na própria janela do plug-in, a menos que o plug-in use a tecla. Consulte [Janelas de plug-ins](editor.md).
