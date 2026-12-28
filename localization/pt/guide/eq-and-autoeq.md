# EQ e correção para fones de ouvido

Fones de ouvido raramente soam equilibrados, e colocam o som dentro da sua cabeça. O Curve pode corrigir as duas coisas:

- O **Parametric EQ** nivela a resposta de frequência dos seus fones, a partir de um perfil medido.
- O **Headphone Crossfeed** deixa cada ouvido ouvir um pouco do outro lado, como com caixas de som.
- O **Headphone Speaker Emulation** vai além e coloca duas caixas de som em uma sala ao seu redor.

Para usá-los com mais de um preset, coloque-os [no master](master.md). Para corrigir também o som do seu Mac, veja [Loopback e áudio do sistema](loopback.md).

## Usar um perfil de fone de ouvido do AutoEQ

Isso requer conexão com a internet.

1. Clique com o botão direito no fundo do editor e selecione Curve Plug-ins > Parametric EQ (import from AutoEQ...).
2. Na caixa de busca, digite o modelo do seu fone, como HD 650 ou AirPods.
3. Selecione um resultado para ver a curva de resposta e os filtros dele.
4. Clique em Use this EQ. O Curve cria um nó Parametric EQ com esses ajustes.
5. [Conecte o nó](editor.md) à sua cadeia.
6. Selecione Save As Preset... para mantê-lo.

Para atualizar um nó Parametric EQ existente, clique nele com o botão direito e selecione Import EQ from AutoEQ...

Se faltar algum modelo de fone, clique em Sync Index para buscar adições recentes ao banco de dados do AutoEQ.

## Ajustar ou encontrar outros perfis

- Para ajustar curvas-alvo e assinatura sonora, use o [autoeq.app](https://autoeq.app) e exporte a curva de EQ.
- Se os seus fones não estiverem na lista, você também pode tentar o [squig.link](https://squig.link), que tem medições de fones de ouvido e IEMs feitas pela comunidade.

## Importar um arquivo de EQ

O Curve importa curvas de EQ do AutoEQ, Squig.link e REW, em arquivos `.txt`, `.csv`, `.tsv` ou `.eq`.

- Para criar um nó novo, clique com o botão direito no fundo do editor e selecione Curve Plug-ins > Parametric EQ (import from file...), ou arraste o arquivo para a janela do editor.
- Para atualizar um nó Parametric EQ existente, clique nele com o botão direito e selecione Import EQ from file... Você também pode arrastar o arquivo para a janela dele.

## Ajustar o EQ manualmente

Clique duas vezes no nó Parametric EQ para abrir a janela dele. Ela mostra o EQ como um gráfico. Para ter a janela da própria Apple, clique com o botão direito no nó e selecione Plug-in Window Shows e depois Native UI.

- O gráfico mostra a resposta do EQ, como o EQ da Apple a calcula, com um ponto numerado para cada banda ligada.
- Arraste um ponto para mudar a frequência e o ganho da banda dele. Segure Shift para ajustes mais finos.
- Role ou deslize para cima sobre um ponto para estreitar a banda dele, ou para baixo para alargá-la. Você também pode fazer o gesto de pinça.
- Clique duas vezes num lugar vazio para ligar uma banda ali. Clique duas vezes num ponto para desligar a banda dele.
- Clique com o botão direito num ponto para mudar o tipo de filtro da banda dele.
- Atrás da resposta aparece em tempo real o espectro do som que entra no EQ, com a escala em dBFS à direita. Para ver o som que sai, os dois ou nenhum, clique com o botão direito no gráfico e selecione Spectrum e depois Output, Input and Output ou Off. A escolha é salva com o preset.
- A lista abaixo do gráfico mostra todas as bandas, com a largura tanto em Q quanto em oitavas. Arraste um valor para cima ou para baixo para mudá-lo, ou clique duas vezes nele para digitar um novo.

Para ver a janela da Apple de novo, clique no botão verde da barra de título da janela, ou clique com o botão direito no gráfico e selecione Show Native UI. Clique no botão verde de novo para voltar ao gráfico.

## Headphone Crossfeed

Nos fones de ouvido, cada ouvido ouve só o próprio canal. O crossfeed deixa cada ouvido ouvir também o outro canal, mais baixo e um pouco depois, como ouviria a outra caixa, para um estéreo mais natural. Estéreo.

- **Classic** é um crossfeed com uma mistura forte de graves.
- **Natural** é como ter caixas em um ângulo (**Angle**) de cada lado de você (15 a 60 graus), com o atraso entre os ouvidos de uma cabeça real, então os sons ficam mais para os lados. Um som no centro sai exatamente como entrou.
- **Amount** define a quantidade de crossfeed.

Use o botão liga/desliga na janela dele para comparar com e sem ele.

## Headphone Speaker Emulation

Duas caixas de som em uma sala, nos fones de ouvido. Escolha um modelo com os botões no topo. Nos dois modelos, **Ambience** define o volume da sala em relação às caixas (no mínimo, Off, fica só o som direto das caixas). Estéreo.

![Headphone Speaker Emulation, com o modelo Natural](images/speaker-emulation@2x.png)

### Classic

O som de uma sala de controle: o Headphone Crossfeed, com algumas reflexões iniciais e o som da sala.

- **Size** faz as reflexões da sala chegarem mais tarde e o som dela durar mais, ou o contrário.
- **Damping** encurta o tempo em que os agudos ressoam, para uma sala mais seca e escura.

### Natural

Uma sala que você configura. Ele calcula as reflexões de cada parede, do piso e do teto, as ressonâncias graves da sala e quanto tempo ela ressoa, tudo ouvido através de uma cabeça medida em uma câmara anecoica. Ela começa como uma sala de controle bem tratada: a partir daí, mude o tamanho da sala, abaixe Treatment para uma sala que ressoe mais, ou aumente Reflections para ouvir as paredes com mais clareza.

A sala:

- **Width**, **Length** e **Height** definem o tamanho dela.
- **Treatment** define quanto as paredes absorvem, de nuas a muito tratadas.
- **Finish** define de que são feitos o tratamento e o piso. **Panels**, painéis porosos e carpete, absorve os agudos pelo menos tanto quanto os médios, então o som escurece enquanto se apaga. **Wood**, ripas de madeira e piso de madeira, absorve os médios mais do que os agudos, para uma sala mais brilhante.
- **Reflections** define quanto do som volta como reflexões claras, em vez de se espalhar no som da sala.
- **Console** adiciona uma mesa de mixagem à sua frente, cujo topo reflete parte do som das caixas para os seus ouvidos e bloqueia parte do que vem do piso.
- **Room EQ** corrige os graves da sala, como faria o EQ de uma sala de controle.

As caixas de som:

- **Monitors** define o tipo delas: **Mains**, embutidas na parede frontal, ou caixas **Midfield**, **Coaxial** ou **Nearfield** na altura dos ouvidos. As Mains espalham menos o som que as outras e descem mais nos graves.
- **Distance** e **Angle** definem onde elas ficam. Cada tipo de caixa começa na distância da qual costuma ser ouvido, até você ajustar Distance por conta própria. Se a sala for pequena demais para um ajuste, Distance e Angle mostram o que cabe, e uma sala maior traz o seu ajuste de volta.
- **Hold Level** mantém as caixas com o mesmo volume em qualquer Distance, então afastá-las realça principalmente a sala. Desligado, elas ficam mais baixas ao se afastar, como caixas reais.
- Com Mains, você se senta onde Distance o coloca. Com as outras, você se senta a 38% do comprimento da sala a partir da parede frontal, ou mais atrás se as caixas precisarem.

Sua cabeça:

- **Head** e **Pinna** ajustam essa cabeça à sua: uma cabeça maior ouve as caixas mais afastadas, e orelhas maiores descem os picos e vales dos agudos.
- Carregar um dos [presets](curve-plugins.md#presets-de-um-só-plug-in) dele mantém **Head** e **Pinna** como estão, pois eles se ajustam à sua cabeça, não à sala.

Depois de uma mudança, o Natural mostra **Updating…** enquanto calcula a nova sala, o que pode levar alguns segundos se ela for grande e nua. Até lá, você ouve os ajustes anteriores.

### Como o Natural calcula a sala

O Natural não reproduz a gravação de uma sala. Ele a calcula a partir dos seus ajustes, como quatro respostas ao impulso, de cada alto-falante a cada ouvido, e passa o seu som por elas sem latência. Ele supõe que a sua cabeça fica em uma posição fixa, sempre voltada para a mesma direção. Elas são feitas destas partes:

- **O som direto** vem da direção de cada alto-falante, com as diferenças de tempo, nível e timbre entre os ouvidos que uma cabeça artificial tem. Elas vêm das medições SADIE II da Universidade de York.
- **As primeiras reflexões** são calculadas pelo método das fontes-imagem: cada parede, o piso e o teto agem como um espelho acústico, então uma reflexão é ouvida como outro alto-falante atrás deles. O Natural encontra todos os caminhos com até três rebatidas, cerca de 40 por alto-falante. O comprimento do caminho define quanto ele atrasa e enfraquece, cada superfície que ele encontra absorve uma parte e o ar tira um pouco dos agudos. Alto-falantes emitem menos agudos para os lados, então um caminho que sai em ângulo é mais abafado. Cada reflexão chega então aos ouvidos da sua própria direção, através da cabeça.
- **As superfícies** absorvem uma parte diferente em cada frequência, segundo medições publicadas, e segundo a teoria nos graves mais profundos. As paredes nuas são de drywall e o piso nu é de concreto, ou de parquê com Wood. Treatment cobre uma parte crescente de cada superfície: com painéis de fibra mineral, uma armadilha de graves na parede de trás e carpete ou, com Wood, ripas nas paredes laterais.
- **O espalhamento** é o que uma parede devolve em todas as direções, em vez de como um espelho. Superfícies irregulares espalham pouco nos graves e mais acima deles, e o Natural segue uma curva publicada para isso. Reflections define a intensidade: o que uma parede espalha é retirado das reflexões nítidas e vai para o som difuso.
- **O som difuso** é o que resta quando há reflexões demais para distinguir, vindas de toda parte. É ruído, moldado em bandas de terço de oitava. Cada banda se apaga no tempo que a fórmula de reverberação de Eyring dá para o tamanho, as superfícies e o ar da sala. O volume dele depende da distância até os alto-falantes, de quão aberto é o som deles e de quanto a sala absorve. Ele cresce conforme as primeiras reflexões chegam, e é tão parecido nos dois ouvidos quanto em uma cabeça real: quase igual nos graves e diferente nos agudos.
- **Os graves da sala** são calculados à parte, porque notas graves fazem uma sala ressoar em frequências específicas, o que o ruído não consegue imitar. Abaixo da frequência de Schroeder, cerca de 100 Hz na sala com que o Natural começa, ele segue cada reflexão até o som se apagar. Somadas, elas formam as ressonâncias da sala e os picos e vales no seu lugar. Na oitava acima, isso se funde às outras partes. Uma sala grande e nua tem milhões dessas reflexões, e por isso é a que mais demora para atualizar.
- **O console** é pequeno demais para refletir ondas longas, então reflete os médios e os agudos, mas poucos graves. Da mesma forma, ele encobre os médios e agudos das reflexões que passariam através dele.

A sala é sempre uma caixa retangular, vazia exceto pelo console.
