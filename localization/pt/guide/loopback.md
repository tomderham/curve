# Loopback e áudio do sistema

O loopback permite enviar o áudio do macOS pelo Curve antes que ele chegue aos seus fones de ouvido ou alto-falantes. É assim que você aplica EQ a tudo o que o seu Mac reproduz.

## Usar o nó Interface Loopback do Curve

Não é preciso nenhum software ou driver adicional.

1. Em [Audio Settings](audio-settings.md), selecione a interface de saída pela qual você quer ouvir o áudio.
2. No seu preset, use o nó Interface Loopback (In) como entrada em vez de Audio Input.
3. Conecte-o, passando pelos seus plug-ins, ao nó Audio Output.

O nó recebe áudio bit-perfect que, de outra forma, iria direto para a interface de saída. Se ele não estiver lá, adicione-o pelo item Audio I/O do menu de clique com o botão direito do editor.

Enquanto o nó está conectado, o que o macOS e outros apps reproduzem não vai mais direto para a interface de saída: você ouve pelo Curve, então conecte o nó até o Audio Output. Se o macOS não estiver permitindo que o Curve grave o áudio do sistema ou use o microfone, ou se o loopback não conseguir iniciar, o nó fica com contorno laranja, e a barra de status do editor e o painel da barra de menus mostram isso, com um botão que abre a página certa dos Ajustes do Sistema.

## Enviar todo o áudio do sistema para o Curve

**Force macOS system output to this interface** em [Audio Settings](audio-settings.md) vem ativado por padrão. Ele mantém a saída de sistema do macOS definida como a interface selecionada no Curve. Desative-o se quiser escolher a saída do sistema você mesmo. Se preferir que o Curve siga a saída que você escolhe no macOS, ative Use output interface selected in macOS em vez disso.

## Deixar apps de fora

Em [Audio Settings](audio-settings.md), selecione **Apps Excluded from Loopback...**, ou clique com o botão direito no nó e selecione-o ali. Depois selecione Add App... para escolher um app. O som dele vai direto para a interface de saída, como se o Curve não estivesse aberto, enquanto o Curve continua processando todo o resto. Use isso, por exemplo, para reproduzir as varreduras de teste de um app de medição sem a correção dos seus alto-falantes, ou para uma DAW com sua própria cadeia de monitoração.

Há uma só lista para todos os seus presets, e o Curve se lembra dela: um app fica de fora sempre que estiver aberto.

O volume do Curve não se aplica a esses apps, nem a proteção contra sons altos repentinos, então confira o nível deles antes de reproduzir algo alto. O som deles é somado ao do Curve, e os dois juntos podem clipar. Se um app precisar mudar a taxa de amostragem da interface, deixe Always enforce sample rate desativado.

## Usar o loopback da própria interface de áudio

Como alternativa, se a sua interface tiver loopback de hardware, essa pode ser uma boa opção, pois pode minimizar a latência. Por exemplo, com o RME TotalMix:

1. Use a função Loopback do TotalMix para enviar um par de canais de saída a um par de canais de entrada livre.
2. No Curve, selecione esses canais de entrada e use o nó Audio Input.
3. Selecione alguns dos canais de reprodução de software como saídas do Curve.
4. No TotalMix, atribua esses canais de reprodução às suas saídas de hardware.

Não use o nó Interface Loopback (In) com essa configuração.

## Importante: pinos de loopback não usados

Se o nó Interface Loopback (In) estiver conectado, o áudio direto desses canais deixa de chegar ao dispositivo de saída. Se ele estiver em um preset em que você não o usa, remova-o ou deixe os pinos dele desconectados, ou o áudio pode ser silenciado inesperadamente.

## Como funciona o redirecionamento

Os canais do Stream 0, o stream principal da interface de saída selecionada, são redirecionados para o nó quando os pinos dele estão conectados. Os canais que o driver da interface atribui a outro stream não são afetados.
