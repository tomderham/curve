# Amplificadores e gabinetes

Para um amplificador de guitarra ou de baixo, use o Guitar Amp ou o Bass Amp, ou carregue um modelo de amplificador no NAM Loader, e depois dele um gabinete em um IR Loader. Coloque os pedais, como o [Drive](drive-and-saturation.md), antes deles, e o delay e o reverb depois.

## Guitar Amp

Cinco amplificadores valvulados clássicos. Escolha um com os botões no topo. O Curve resolve todo o circuito de cada um a partir do esquema: as válvulas, os controles de tom, o transformador de saída, a carga dos alto-falantes e a fonte de alimentação, que cede quando você toca mais forte. Os esquemas não trazem tudo, como os transformadores e os alto-falantes, então esses valores vêm de medições de peças semelhantes ou são estimativas.

- **British 100** (Marshall 1959 Super Lead) é um cabeçote lead de 100 W, o projeto do fim dos anos 1960 na reedição do início dos anos 1990: dois canais, quatro válvulas de saída EL34 e nenhum volume master.
- **British 30** (Vox AC30) é um combo de 30 W com top boost, o projeto dos anos 1960 na reedição dos anos 1990: cristalino no som limpo, e distorce cedo. Tem quatro válvulas de saída EL84 e nenhuma realimentação, então os alto-falantes influenciam mais o timbre.
- **American 85** (Fender Twin Reverb, AB763) é um combo de 85 W dos anos 1960, com quatro válvulas de saída 6L6GC: potente e limpo, com médios recuados, reverb de molas e tremolo.
- **American 100** (Mesa/Boogie Tremoverb) é um amplificador de alto ganho de 100 W dos anos 1990, com volume master, reverb de molas, tremolo e quatro válvulas de saída 6L6GC.
- **British 80** (Orange OR80) é um cabeçote dos anos 1970 com duas válvulas de saída EL34: médios densos e uniformes, e um crunch que vem do driver e das válvulas de saída.
- Ele não tem gabinete: coloque um **IR Loader** depois dele, com uma IR de gabinete.
- A fileira abaixo dos modelos define onde a guitarra está ligada. British 100 e British 30 têm **Bright**, **Normal** ou **Bridged**: os dois ao mesmo tempo, com um cabo curto entre eles. **Plug Into** define então em qual canal a guitarra vai; o cabo segue para o outro. O canal no fim do cabo perde um pouco de agudos, então com a guitarra em **Normal** o som é um pouco mais escuro. No British 30, os graves dos dois canais se cancelam em parte, como no amplificador.
- O canal **Vib/Trem** do British 30 varia a afinação com **Vibrato** ou o nível com **Tremolo**, em uma de três velocidades. **Depth** define a intensidade de ambos, como um ajuste interno do amplificador.
- O canal **Vibrato** do American 85 tem o **Reverb** e o **Tremolo**, que o original chama de vibrato, com **Speed** e **Intensity**. **Normal** não tem nenhum dos dois. **Bright** realça os agudos, mais com o **Volume** baixo.
- O American 100 tem quatro modos. **Clean** permanece limpo até o **Gain** estar bem alto, e **Blues** vai de um som quente a uma distorção leve. **Vintage** é de alto ganho, contido pela realimentação do estágio de potência, e **Modern** tem o maior ganho e nenhuma realimentação, então é mais alto e mais solto. Os modos têm níveis diferentes: ajuste cada um com **Master**.
- **Gain** define a distorção do American 100, e a maior parte do seu curso fica acima de 5. **Master** define o quanto o estágio de potência é exigido. **Rectifier** em **Tube** baixa a tensão da fonte e deixa que ela ceda mais quando você toca mais forte. **Speed** e **Intensity** aparecem com o **Tremolo** ligado.
- **Bright** e **Normal** são os volumes dos dois canais. A partir de mais ou menos a metade, mais volume acrescenta distorção em vez de nível.
- **Treble**, **Middle** e **Bass** afetam uns aos outros, como no amplificador. Com muita distorção, pouco **Bass** mantém o som firme. Com os três em 0, o American 85 quase não produz som, como o amplificador.
- **Presence**, no British 100 e no American 100, acrescenta agudos no estágio de potência, depois dos outros controles. No modo **Modern** do American 100, faz isso antes do estágio de potência.
- **Cut**, no British 30, tira agudos no estágio de potência: mais alto é mais escuro.
- **Circuit**, no British 100, escolhe entre duas versões do amplificador. **1967** segue um esquema de por volta desse ano: graves bem mais cheios e cerca de 10 dB a menos de ganho, então ele continua limpo mais acima nos botões de volume. **Reissue** é a reedição dos anos 1990, mais firme e com mais ganho.
- **1972** e **Mid-70s**, no British 80, são duas versões do circuito. **1972** tem mais punch: fica limpo por mais tempo e depois clipa com força. **Mid-70s** é mais suave e começa a distorcer mais cedo.
- **Low Cut**, no British 80, tira mais graves a cada um dos seus cinco passos, para deixar o som mais firme. **Boost** acrescenta agudos e mordida logo antes do estágio de potência. **Bass** e **Treble** atuam separadamente, e não há **Middle**.
- **Master**, no British 80, abaixa o que chega às válvulas de saída, para ter crunch em um nível mais baixo. Em 10 ele não faz nada, como nos primeiros desses amplificadores, que não tinham esse controle.
- **Sensitivity**, no British 100, escolhe a entrada High ou Low do canal. **Low** reduz pela metade o nível da guitarra.
- **Bypass Cap**, no canal Bright do British 30, é um capacitor do top boost que alguns amplificadores posteriores não tinham. **Off** dá ao canal cerca de 8 dB a menos de ganho, então ele continua limpo mais acima no botão **Bright**.
- **Input Level** define com que nível a guitarra chega ao amplificador. Para corresponder a uma guitarra ligada ao amplificador real, ajuste-o para o nível de entrada da sua interface a 0 dBFS, em dBu, menos 9: +3 dB para 12 dBu.
- **Attenuator**, no British 100, fica entre o amplificador e o alto-falante, para você aumentar o amplificador pela distorção e ainda tocar baixo: **Off**, ou até 30 dB a menos em passos de 3 dB. Ele substitui em grande parte o alto-falante como carga do amplificador, então o timbre também muda um pouco. **Output** compensa o nível.
- **Output** define o nível de saída sem mudar o som.
- A imagem mostra o timbre de um som fraco, antes de qualquer distorção.
- **Oversampling** em **Low**, o padrão, usa cerca de um quarto de um núcleo, muito mais que a maioria dos plug-ins. **High** é mais limpo, com menos aliasing em notas agudas tocadas com força, mas usa até metade de um núcleo.
- Ele é mono: uma entrada estéreo é mixada para mono primeiro.
- Os modelos compartilham os controles de mesmo nome, então trocar de modelo mantém os ajustes.

## Bass Amp

Dois amplificadores de baixo clássicos, um valvulado e um transistorizado. Escolha um com os botões no topo. Como no Guitar Amp, o Curve resolve todo o circuito de cada um a partir do esquema, com o amplificador de potência e a fonte de alimentação. Os esquemas não trazem tudo, como o transformador de saída e os alto-falantes do Tube 300, então esses valores vêm das folhas de dados de peças semelhantes ou são estimativas.

- **Tube 300** (Ampeg SVT-CL) é um cabeçote de 300 W, na versão dos anos 1990, com seis válvulas de saída 6550: cheio e quente, e rosna quando você o força.
- **Solid-State 400** (Gallien-Krueger 800RB) é um cabeçote do início dos anos 1990, com dois amplificadores de potência, de 300 W e 100 W: limpo, firme e com pegada.
- Ele não tem gabinete: coloque um **IR Loader** depois dele, com a IR de um gabinete de baixo, como um 8x10.
- **Gain**, no Tube 300, define o nível do pré-amplificador, e distorce conforme você aumenta. **Master** define com que força o amplificador de potência é excitado; alto, ele também distorce.
- **Middle** realça ou corta os médios, na frequência que você escolhe com os botões de **Mid 220** a **Mid 3k**.
- **Ultra Low** tira os médios, em torno de 500 Hz, o que deixa os graves mais profundos. **Ultra High** realça os agudos.
- **Clamp** limita o que chega ao amplificador de potência, como no original desde 1995. Em **Off**, o amplificador de potência pode ser forçado muito mais.
- **Volume**, no Solid-State 400, define o nível do pré-amplificador. **Boost** excita o último estágio do pré-amplificador: passando mais ou menos da metade, ele rosna. Com a chave em **Off**, é como se o botão estivesse em 0.
- **Low Cut** tira o ronco, **Contour** tira os médios, em torno de 500 Hz, e **High Boost** dá mais ataque, mais com o **Volume** baixo.
- **Full Range** toca tudo pelo amplificador de potência de 300 W, com **Master** como nível. **Bi-Amp** divide o som em **X-over**: os graves vão para o amplificador de 300 W e os agudos para o de 100 W, com **Lows** e **Highs** como níveis. Os dois são mixados em uma só saída, então basta uma IR de gabinete para ambos.
- **Pad**, no Solid-State 400, é para um baixo com sinal forte, como um ativo: o amplificador recebe cerca de 15 dB a menos. No Tube 300, **-15 dB** faz o mesmo.
- **Bright**, ao lado de **Normal** no Tube 300, é uma entrada que só os amplificadores mais antigos, de dois canais, tinham. Ela deixa passar menos graves, cerca de 10 dB a menos abaixo de 200 Hz, então o som fica mais baixo e os graves distorcem menos.
- **Input Level** define com que nível o baixo chega ao amplificador. Para corresponder a um baixo ligado ao amplificador real, ajuste-o para o nível de entrada da sua interface a 0 dBFS, em dBu, menos 9: +3 dB para 12 dBu.
- **Output** define o nível de saída sem mudar o som.
- A imagem mostra o timbre de um som fraco, antes de qualquer distorção.
- **Oversampling** em **Low**, o padrão, usa até cerca de um quinto de um núcleo no Tube 300, e muito menos no Solid-State 400. **High** é mais limpo, com menos aliasing em notas agudas tocadas com força, mas usa cerca do dobro.
- Ele é mono: uma entrada estéreo é mixada para mono primeiro.
- Os modelos compartilham **Bass** e **Treble**, então trocar de modelo mantém os ajustes.

## NAM Loader

Toca um modelo do Neural Amp Modeler (um arquivo .nam): um amplificador, um pedal ou um amplificador com seu gabinete, capturado do equipamento real por uma rede neural. Milhares são compartilhados de graça na internet, por exemplo no TONE3000. Ele os toca como o plug-in oficial do Neural Amp Modeler, então um modelo soa igual no Curve. A entrada é mono e a saída, estéreo, e Configure Audio I/O pode mudar as duas; uma entrada estéreo é primeiro mixada em mono, como faz o plug-in oficial.

- **Open...** abre um modelo, ou solte um na janela. ◀ e ▶ passam para o modelo anterior e o próximo na mesma pasta, voltando ao início, e clicar no nome lista os modelos da pasta, uma pasta por vez, com uma busca em todas elas. Enquanto nenhuma estiver aberta, eles procuram na sua pasta Documentos, ou na pasta escolhida nas Preferences, na aba Files.
- A janela mostra que tipo de modelo é, sua taxa de amostragem e se ele informa sua loudness e os níveis em que foi capturado.
- O preset salva onde o arquivo está, não o arquivo em si. Se ele foi movido, a janela mostra File not found, e a entrada passa direto até que ele volte. Trocar de modelo abaixa o som por um instante, para não dar clique. Defina o NAM Loader como Vary by Scene para dar a cada [cena](presets.md) seu próprio modelo.
- Um [preset seu](curve-plugins.md#presets-de-um-só-plug-in), salvo pela barra no topo da janela, guarda qual arquivo está aberto, além dos controles. O preset Default redefine os controles e deixa o arquivo aberto.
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

Toca uma resposta ao impulso (IR) a partir de um arquivo. A saída é estéreo, com entrada mono ou estéreo. Configure Audio I/O pode torná-la mono.

Uma IR registra como um espaço ou um equipamento responde a um único clique, então tudo o que você toca através dela soa como se fosse tocado lá: um gabinete de guitarra e seu microfone, uma sala, um salão, uma mola ou uma placa, ou qualquer outra IR, inclusive as que você mesmo fizer.

- **Open...** abre uma IR, um arquivo WAV, AIFF, FLAC ou CAF, ou você pode soltar um na janela. ◀ e ▶ passam para a IR anterior e a próxima na mesma pasta, voltando ao início, e clicar no nome lista as IRs da pasta, uma pasta por vez, com uma busca em todas elas. Enquanto nenhuma estiver aberta, eles procuram na sua pasta Documentos, ou na pasta escolhida nas Preferences, na aba Files.
- **Canais:** um arquivo mono toca dos dois lados, e um estéreo da esquerda para a esquerda e da direita para a direita. Um arquivo de quatro canais é estéreo verdadeiro: da esquerda para a esquerda, da esquerda para a direita, da direita para a esquerda e da direita para a direita.
- A janela mostra os canais, a duração e a taxa de amostragem da IR, e o seu nível ao longo do tempo ou, se ela for tão curta quanto a de um gabinete, a sua resposta de frequência, que acompanha Length, Low Cut e High Cut. Uma IR em outra taxa de amostragem é convertida ao ser carregada. De um arquivo mais longo, só os primeiros 30 segundos são usados.
- O preset salva onde o arquivo está, não o arquivo em si. Se ele tiver sido movido, a janela mostra File not found, e a entrada passa sem alteração até o arquivo voltar ou você abrir outro. Defina o IR Loader como Vary by Scene para dar a cada [cena](presets.md) sua própria IR, por exemplo outro gabinete para um solo; trocar de IR faz um crossfade de uma para a outra.
- Um [preset seu](curve-plugins.md#presets-de-um-só-plug-in), salvo pela barra no topo da janela, guarda qual arquivo está aberto, além dos controles. O preset Default redefine os controles e deixa o arquivo aberto.
- **Overload** acrescenta o que um alto-falante de guitarra faz quando é muito exigido, algo que uma IR não consegue conter: os graves distorcem e, em ajustes altos, param de ficar mais altos. Quanto mais forte você toca, mais ele age. Combina com sons limpos ou levemente saturados e com baixo; em um som muito distorcido, ele aparece menos. Foi modelado a partir de medições de um alto-falante de guitarra típico de 12 polegadas, não do que está na sua IR, e começa desligado.
- **Length** define quanto da IR toca, a partir do início, para encurtar um reverb ou a ressonância de um gabinete: abaixo de 100% o resto é descartado, e o que fica some aos poucos no seu último quinto. Com uma IR mais longa, como um reverb, a janela sombreia o que é descartado.
- **Pre-delay** atrasa o som da IR em até 250 ms, para dar espaço entre uma nota e o seu reverb.
- **Low Cut** e **High Cut** filtram o som da IR; nas pontas da faixa eles ficam desligados.
- **Width** estreita o som da IR até mono (0%) ou o alarga até o dobro (200%). **Level** define o seu nível.
- **Auto Level**, ligado de início, leva cada IR a mais ou menos o nível da sua entrada, para você comparar e trocar IRs no mesmo nível. Desligado, uma IR soa tão alto quanto o seu arquivo determina.
- **Mix** equilibra a entrada e o som da IR, de só a entrada a só o som da IR; no meio, por exemplo, mistura uma guitarra direta com o seu gabinete.
- Os [Custom Controls](curve-plugins.md#janelas) dele podem incluir Next IR e Previous IR.
- Sem latência, por mais longa que seja a IR. Uma IR longa, como um salão, usa mais CPU que uma curta, como um gabinete, mas mesmo uma IR de 10 segundos em estéreo verdadeiro a 96 kHz usa só alguns por cento de um núcleo.

Os nomes de produtos e empresas nesta página são marcas de seus donos, que não são afiliados ao Curve nem o endossam. Consulte [Nomes de produtos](curve-plugins.md#nomes-de-produtos).
