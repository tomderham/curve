# Amplificadores e gabinetes

Para montar um amplificador a partir de arquivos, carregue um modelo de amplificador no NAM Loader e, depois dele, um gabinete em um IR Loader. Coloque os pedais, como o [Drive](drive-and-saturation.md), antes deles, e o delay e o reverb depois.

## NAM Loader

Toca um modelo do Neural Amp Modeler (um arquivo .nam): um amplificador, um pedal ou um amplificador com seu gabinete, capturado do equipamento real por uma rede neural. Milhares são compartilhados de graça na internet, por exemplo no TONE3000. Ele os toca como o plug-in oficial do Neural Amp Modeler, então um modelo soa igual no Curve. A saída é estéreo, com entrada mono ou estéreo; uma entrada estéreo é primeiro mixada em mono, como faz o plug-in oficial.

- **Open...** abre um modelo, ou solte um na janela. ◀ e ▶ passam para o modelo anterior e o próximo na mesma pasta, voltando ao início, e clicar no nome lista os modelos da pasta, uma pasta por vez, com uma busca em todas elas. Enquanto nenhuma estiver aberta, eles procuram na sua pasta Documentos, ou na pasta escolhida nas Preferences, na aba Files.
- A janela mostra que tipo de modelo é, sua taxa de amostragem e se ele informa sua loudness e os níveis em que foi capturado.
- O preset salva onde o arquivo está, não o arquivo em si. Se ele foi movido, a janela mostra File not found, e a entrada passa direto até que ele volte. Trocar de modelo abaixa o som por um instante, para não dar clique. Defina o NAM Loader como Vary by Scene para dar a cada [cena](presets.md) seu próprio modelo.
- Um modelo só de amplificador, ou de um pedal, não tem gabinete: coloque um **IR Loader** depois dele, com uma IR de gabinete. Um modelo de um equipamento completo, com gabinete, não precisa.
- O NAM Loader não tem gate próprio: coloque um **Noise Gate** depois dele, com **Sidechain** ativado e a entrada da interface ligada aos seus pinos de sidechain, para que ele decida pela guitarra limpa e corte também o ruído que o modelo acrescenta.
- **Input** define o nível que entra no modelo: mais o leva com mais força, como faria uma guitarra mais alta ou um booster.
- **Bass**, **Middle** e **Treble** moldam o som depois do modelo, planos em 5.
- **Output** define o nível de saída.
- **Output Mode** define o volume com que um modelo toca. Os modos que um modelo não suporta ficam esmaecidos e não têm efeito com ele.
  - **Raw** toca o modelo tão alto quanto ele sai.
  - **Normalized**, o padrão, leva cada modelo à mesma loudness, a partir do que o modelo informa, para você trocar de modelo sem saltos de nível.
  - **Calibrated** toca o modelo tão alto quanto o equipamento capturado era, a partir do nível em que o modelo foi capturado e do nível da sua interface.
- **Calibrate Input** e o nível ao lado descrevem a sua interface, então são um único ajuste para todos os NAM Loader, em todos os presets. Ajuste o nível para o nível de entrada da sua interface a 0 dBFS, em dBu, segundo as especificações dela (12 dBu no início). Com Calibrate Input ligado, um modelo que informa o nível em que foi capturado é levado como o equipamento real era pela mesma guitarra: Input se soma a isso.
- **Slim** aparece para um modelo redutível, que contém vários tamanhos de rede: do menor, que usa menos CPU (0%), ao completo (100%, o padrão). Mudá-lo carrega o modelo de novo.
- Os modelos são feitos em uma taxa de amostragem, quase sempre 48 kHz. Em 48 kHz não há latência. Em outra taxa, o modelo roda na sua própria entre dois reamostradores, o que acrescenta um pouco de latência, por exemplo 27 amostras em 44,1 kHz, que o Curve compensa; a janela mostra então as duas taxas e a latência.
- Um modelo usa mais CPU que a maioria dos plug-ins: um padrão, uma pequena porcentagem de um núcleo; um grande, mais.
- Os [Custom Controls](curve-plugins.md#janelas) dele podem incluir Next Model e Previous Model.
- Neural Amp Modeler é um projeto de código aberto de Steven Atkinson; o NAM Loader usa o código dele (licença MIT). TONE3000 é uma marca de seu proprietário, que não é afiliado ao Curve.

## IR Loader

Toca uma resposta ao impulso (IR) a partir de um arquivo. A saída é estéreo, com entrada mono ou estéreo.

Uma IR registra como um espaço ou um equipamento responde a um único clique, então tudo o que você toca através dela soa como se fosse tocado lá: um gabinete de guitarra e seu microfone, uma sala, um salão, uma mola ou uma placa, ou qualquer outra IR, inclusive as que você mesmo fizer.

- **Open...** abre uma IR, um arquivo WAV, AIFF, FLAC ou CAF, ou você pode soltar um na janela. ◀ e ▶ passam para a IR anterior e a próxima na mesma pasta, voltando ao início, e clicar no nome lista as IRs da pasta, uma pasta por vez, com uma busca em todas elas. Enquanto nenhuma estiver aberta, eles procuram na sua pasta Documentos, ou na pasta escolhida nas Preferences, na aba Files.
- **Canais:** um arquivo mono toca dos dois lados, e um estéreo da esquerda para a esquerda e da direita para a direita. Um arquivo de quatro canais é estéreo verdadeiro: da esquerda para a esquerda, da esquerda para a direita, da direita para a esquerda e da direita para a direita.
- A janela mostra os canais, a duração e a taxa de amostragem da IR, e o seu nível ao longo do tempo ou, se ela for tão curta quanto a de um gabinete, a sua resposta de frequência, que acompanha Length, Low Cut e High Cut. Uma IR em outra taxa de amostragem é convertida ao ser carregada. De um arquivo mais longo, só os primeiros 30 segundos são usados.
- O preset salva onde o arquivo está, não o arquivo em si. Se ele tiver sido movido, a janela mostra File not found, e a entrada passa sem alteração até o arquivo voltar ou você abrir outro. Defina o IR Loader como Vary by Scene para dar a cada [cena](presets.md) sua própria IR, por exemplo outro gabinete para um solo; trocar de IR faz um crossfade de uma para a outra.
- **Length** define quanto da IR toca, a partir do início, para encurtar um reverb ou a ressonância de um gabinete: abaixo de 100% o resto é descartado, e o que fica some aos poucos no seu último quinto. Com uma IR mais longa, como um reverb, a janela sombreia o que é descartado.
- **Pre-delay** atrasa o som da IR em até 250 ms, para dar espaço entre uma nota e o seu reverb.
- **Low Cut** e **High Cut** filtram o som da IR; nas pontas da faixa eles ficam desligados.
- **Width** estreita o som da IR até mono (0%) ou o alarga até o dobro (200%). **Level** define o seu nível.
- **Auto Level**, ligado de início, leva cada IR a mais ou menos o nível da sua entrada, para você comparar e trocar IRs no mesmo nível. Desligado, uma IR soa tão alto quanto o seu arquivo determina.
- **Mix** equilibra a entrada e o som da IR, de só a entrada a só o som da IR; no meio, por exemplo, mistura uma guitarra direta com o seu gabinete.
- Os [Custom Controls](curve-plugins.md#janelas) dele podem incluir Next IR e Previous IR.
- Sem latência, por mais longa que seja a IR. Uma IR longa, como um salão, usa mais CPU que uma curta, como um gabinete, mas mesmo uma IR de 10 segundos em estéreo verdadeiro a 96 kHz usa só alguns por cento de um núcleo.
