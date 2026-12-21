# EQ para fones de ouvido e AutoEQ

O Curve pode configurar um Parametric EQ a partir de um perfil de fone de ouvido medido, para que você corrija a resposta de frequência dos seus fones em todo o áudio do Mac.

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
