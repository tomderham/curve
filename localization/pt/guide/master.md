# O master

O master é um segundo grafo que roda depois do seu preset. Ele tem presets próprios, que você escolhe separadamente dos seus presets. Use-o para tudo o que você quer manter ao trocar de preset, ou trocar sem mudar o preset, em vez de adicioná-lo a cada preset. Por exemplo:

- **Correção para fones de ouvido ou caixas de som, ou um limitador:** tenha um preset de master para os seus fones e outro para os seus monitores de estúdio, e escolha qualquer um deles com seus presets de guitarra, piano ou faixa de acompanhamento.
- **Ferramentas que você quer sempre à mão:** um Audio Recorder que grava tudo o que você toca, ou um Meter.
- **Um instrumento ao lado do seu preset:** um preset de master com um piano permite tocar piano por um momento sem mexer no preset que tem o seu rig de guitarra.
- **O som do seu Mac:** um nó [Interface Loopback (In)](loopback.md) no master traz o que outros apps tocam, seja qual for o preset em uso.

Combine qualquer preset com qualquer preset de master. Alternar entre presets que enviam ao master não recarrega os plug-ins dele, e ele continua tocando durante a troca.

## Como funciona

- Um preset envia para o master por meio de um nó **Master**. Conecte a ele tudo o que você quer que o master processe, como faria com Audio Output.
- No master, o nó **From Preset** entrega o que o preset enviou. Um novo preset de master começa com From Preset conectado a Audio Output.
- O master envia para a sua interface pelo próprio Audio Output, então é ele que decide quais saídas recebem qual correção. Por exemplo, ele pode pegar uma mixagem estéreo do preset e enviá-la aos seus fones de ouvido nas saídas 1–2 com um EQ, e às suas caixas de som nas saídas 3–4 com outro.
- Um preset sem nó Master não usa o master: ele soa exatamente como antes, e o master não consome poder de processamento.
- Um preset também pode enviar diretamente para Audio Output, além do nó Master. Por exemplo, uma faixa de clique pode ir direto para uma saída de retorno, sem a correção do master. O Curve a atrasa pela latência do master, para que as duas fiquem sincronizadas.

## Enviar um preset para o master

1. No editor, clique com o botão direito no grafo e selecione Master. Um preset pode ter um.
2. Conecte o que você quer enviar. Geralmente é o que estava conectado a Audio Output.
3. Salve o preset.

Para mudar um preset que já está conectado a Audio Output, clique com o botão direito em Audio Output e selecione Send to Master Instead. Master fica no lugar dele, com suas conexões. As conexões a saídas que o bus do master não tem permanecem em Audio Output. Send to Audio Output Instead, no menu do nó Master, desfaz a mudança.

O nó Master mostra qual preset de master está carregado, por exemplo Master: Headphones.

![Um rig de guitarra no editor, enviado ao master pelo nó Master](images/editor@2x.png)

## Editar o master

Clique duas vezes no nó Master, ou clique nele com o botão direito e selecione Show Master. O editor mostra o grafo do master em vez do grafo do preset, com Master e o nome do preset de master no topo. Adicione plug-ins e conecte-os como em um preset. Para adicionar correção para fones de ouvido, clique com o botão direito no grafo e selecione Parametric EQ (import from AutoEQ...). Veja [EQ e correção para fones de ouvido](eq-and-autoeq.md).

Para voltar ao preset, clique em Preset no canto superior esquerdo ou pressione Esc.

Se o preset atual não tiver nó Master, você ainda pode editar o master, mas não vai ouvi-lo. O menu do master avisa.

## Presets de master

No editor do master, clique no ícone de menu no canto superior esquerdo para:

- **New Master Preset**: recomeça com From Preset conectado a Audio Output.
- **Save** e **Save Master Preset As...**: os presets de master são salvos em uma pasta Master dentro da sua pasta de presets, separados dos seus presets. Save As abre a janela Save Master Preset, que lista seus presets de master. Clique com o botão direito em um deles ali para renomeá-lo ou movê-lo para o Lixo. No editor do master, ⌘S salva, ⇧⌘S salva como, e ⌘N começa um novo preset de master.
- **Master Presets**: seus presets de master. Selecione um para trocar para ele. O master diminui e volta a aumentar durante a troca. Selecione o atual de novo para voltar a ele como foi salvo, descartando suas alterações.
- **Show Master Presets in Finder**.
- **Bus from Presets**: quantos canais o nó Master e From Preset têm. É o mesmo para todos os presets, estéreo por padrão. Alterá-lo remove as conexões com canais que não existem mais.

O Curve lembra o último preset de master escolhido e o carrega quando ele é necessário. Quando você muda para um preset sem nó Master, os plug-ins do master são descarregados, para que um master pesado, por exemplo um com um instrumento, não ocupe memória enquanto nada toca por ele. As alterações não salvas do master são descartadas, como as de um preset quando você muda para outro. Mudar entre presets que têm ambos um nó Master mantém o master como está.

## Trocar de preset de master

Enquanto o preset atual tiver um nó Master, o [painel da barra de menus](menu-bar-panel.md) mostra uma coluna Master ao lado dos seus presets. Clique em um preset de master para trocar para ele. A coluna não aparece para um preset sem nó Master.

Você também pode percorrer os presets de master com um controlador MIDI. Veja [Controle MIDI](midi-control.md).

## Bom saber

- O master segue o tempo e o transporte do preset. Ele não tem os seus próprios.
- O MIDI dos seus controladores chega à entrada MIDI do master, assim como à do preset.
- O MIDI Learn também funciona com os nós do master, por exemplo para colocar um botão giratório no ganho da correção dos seus alto-falantes. Esses mapeamentos são salvos com o preset de master, então funcionam com todos os presets que enviam ao master, e MIDI Mappings... os mostra sob o título Master. Um controle mapeado tanto no preset quanto no master altera os dois. O tempo, Tap e Start/Stop pertencem ao preset, mesmo quando você clica neles em uma janela Transport do master.
- Show/Hide Plug-in Windows e Restore Window Layout, na barra de menus, agem sobre as janelas do preset, não sobre as do master.
- O master tem um layout de janelas próprio: abra as janelas dos plug-ins dele e escolha Save Window Layout no editor do master. As janelas dele abrem quando você escolhe o preset de master e quando você muda de um preset sem nó Master para um com ele. Elas fecham quando você muda para um preset sem nó Master.
- As janelas de plug-ins do master têm um bloqueio próprio, salvo com o preset de master: clique no cadeado no editor do master. Bloqueadas, elas têm um fundo próprio, e a parte da tela que ocupam fica reservada para elas: as janelas do preset se alinham à borda dela, e as novas e Arrange Plug-in Windows usam o espaço ao lado, se couber. Os layouts de janelas que você já salvou ficam onde estão.
- Um preset de master não tem nó Audio Input: traga esse som pelo preset.
- Um preset de master pode ter um nó [Interface Loopback (In)](loopback.md), em Audio I/O no menu do clique com o botão direito. Por exemplo, ele pode enviar o que o seu Mac toca direto para a correção das caixas de som, e você pode usar presets para instrumentos. Ele só funciona enquanto o preset tiver um nó Master: com outros presets, o áudio do seu Mac vai direto para a interface, sem a correção, a menos que o preset tenha seu próprio nó Interface Loopback (In) conectado. Se o preset também tiver um nó Interface Loopback (In) conectado, os dois são ouvidos, e o som fica dobrado se ambos chegarem às mesmas saídas.
- Presets de master não têm cenas.
- Alterações não salvas no master são mantidas quando o Curve é encerrado, e incluídas no backup, junto com as do preset (consulte a [Referência de ajustes](settings.md)). Carregar outro preset de master as descarta.
