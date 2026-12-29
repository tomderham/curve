# EQ e dinâmica

## Parametric EQ

Um atalho para o AUNBandEQ da Apple, um EQ paramétrico multibanda, muito usado para calibração. Multicanal. O mesmo menu pode [EQ e correção para fones de ouvido](eq-and-autoeq.md). A janela dele mostra o EQ como um gráfico cujas bandas você pode arrastar, sobre um espectro em tempo real; veja [EQ e correção para fones de ouvido](eq-and-autoeq.md).

## Graphic EQ

Um pedal de EQ gráfico de sete bandas, para guitarra ou baixo. Escolha **Guitar** ou **Bass** com os botões no topo; cada um guarda os próprios ajustes, e a troca faz um crossfade de um para o outro. A curva acima dos controles deslizantes mostra o que ele faz com cada frequência, enquanto você ajusta.

![Graphic EQ, ajustado para realçar os médios em um solo](images/graphic-eq@2x.png)

- **Guitar** (Boss GE-7) é modelado no circuito de um pedal de EQ para guitarra, com bandas em 100, 200, 400 e 800 Hz e 1,6, 3,2 e 6,4 kHz. A banda de 6,4 kHz é um shelf: ela realça ou corta tudo acima de cerca de 4 kHz.
- **Bass** (Boss GE-7B) é modelado no circuito da versão para baixo do mesmo pedal, com bandas em 62, 125, 250 e 500 Hz e 1 e 2 kHz. A banda de 4 kHz é um shelf a partir de cerca de 4 kHz.
- Cada controle deslizante realça ou corta sua banda em até 15 dB, e seu número mostra quanto, no centro da banda; a banda mais alta, um shelf, chega a cerca de 11 dB no Guitar e 12 dB no Bass. Como no pedal, as bandas interagem: quanto mais um controle se move, mais estreita fica sua banda, e bandas vizinhas se somam, então dois controles levantados juntos elevam as frequências entre eles mais do que cada um sozinho. **Level** ajusta o nível de saída, de -15 a +15 dB. Clique duas vezes num controle para centralizá-lo.
- Por exemplo: suba 800 Hz e 1,6 kHz, e um pouco o Level, para um realce de médios que você liga nos solos; antes de um drive, corte 100 e 200 Hz para graves mais firmes; depois de um, corte 3,2 e 6,4 kHz para domar o chiado áspero.
- O chiado e a saturação do pedal não são modelados: ele continua limpo, por mais longe que os controles vão. Sem latência. Multicanal.

## Exciter

Acrescenta brilho e presença como um excitador de estúdio clássico. Ele pega os agudos acima de **Tune**, gera harmônicos a partir deles e mistura só esses harmônicos ao sinal seco. Ao contrário de aumentar os agudos, ele acrescenta harmônicos novos acima das notas em vez de aumentar o que já existe, então uma gravação abafada soa mais clara sem ficar áspera tão cedo. O que se toca baixo e o que se toca alto recebem a mesma proporção de harmônicos, e o início de cada nota recebe mais, o que realça o ataque.

- **Tune** define onde a faixa começa, de 800 Hz a 10 kHz: mais baixo dá presença a vozes e guitarras, mais alto acrescenta ar.
- **Drive**, de -24 a +12 dB, ajusta com que força os agudos geram os harmônicos, seja qual for o nível em que você toca: diminua para uma excitação mais leve e limpa, ou aumente para harmônicos mais numerosos e mais duros.
- **Harmonics** vai de sutil e suave, principalmente uma oitava acima, a rico e rasgado.
- **Mix** ajusta quanto é acrescentado. O sinal seco fica sempre no nível total, e um pouco já faz muito: aumente o Mix até ouvir o efeito e depois recue um pouco. 100% é mais do que a maioria dos sons precisa.
- **Solo** toca só o que é acrescentado, para ouvi-lo sozinho enquanto ajusta os outros controles.
- Não é um treble booster (o Boost do Drive), que realça e satura o sinal inteiro, para uma guitarra indo ao amplificador. O excitador deixa o sinal seco como está e acrescenta a ele, então serve para vozes, bateria e mixagens tanto quanto para guitarras depois do amplificador.
- 15 amostras de latência: os harmônicos são gerados ao dobro da taxa de amostragem, para não se dobrarem como tons inarmônicos. O Curve compensa isso, e o Bypass mantém o mesmo atraso para que o tempo não se desloque. Multicanal, cada canal separadamente.

## Noise Gate

Corta o ruído entre as notas, como o chiado e o zumbido de uma guitarra enquanto você não está tocando. Coloque-o no início da cadeia, logo depois da entrada da interface, ou mais adiante na cadeia com **Sidechain** (abaixo).

Escolha um modelo com os botões no alto; trocar não interrompe o som. O medidor abaixo dos botões de modelo mostra o que o gate ouve, em relação ao ponto em que ele abre (a linha clara) e em que fecha (a linha fraca), com o ganho abaixo. A luz ao lado fica verde enquanto o gate está aberto, âmbar enquanto ele esmaece uma nota e vermelha quando está fechado.

- **Guitar** tem dois botões. **Threshold** define onde ele abre, e **Decay** com que rapidez fecha quando você para, como o tempo para cair 60 dB, de 30 ms a 1,5 s. Uma nota que morre devagar é esmaecida junto com ela, nos últimos dB acima do ruído, em vez de ser cortada. Ele abre em uma fração de milissegundo, então o ataque da palheta passa inteiro.
- **Studio** tem todos os controles, para bateria, vozes e mixagem, além de guitarra. Seus controles mais finos, **Hysteresis**, **Knee**, **SC HPF**, **SC LPF** e **Lookahead Time**, abrem em **Advanced**.
  - **Hysteresis** define quanto abaixo de **Threshold** ele fecha, de 0 a 20 dB, para não tremular com um som que fica rondando ali.
  - **Ratio** vai até ∞:1, um gate; razões menores abaixam o som aos poucos abaixo do limiar, como um expansor, e acompanham um som que decai.
  - **Range** é o máximo que ele abaixa, de 0 dB a Mute: de -10 a -20 dB soa natural na bateria.
  - **Knee** suaviza a transição no limiar.
  - **Attack**, de 0,02 a 50 ms, define com que rapidez ele abre: mais lento para swells.
  - **Hold**, até 500 ms, o mantém aberto depois que o som cai abaixo do ponto de fechamento, e **Release**, de 5 ms a 4 s, define com que rapidez ele fecha depois, como o tempo para cair 60 dB.
  - **SC HPF** e **SC LPF** filtram o que o gate escuta, a 24 dB/oitava, por exemplo para ignorar um zumbido, ou o vazamento do bumbo no microfone da caixa, e **Sidechain Listen** toca o que ele ouve através deles.
  - **Link**, ligado por padrão, dá a todos os canais um único detector, para que abram e fechem juntos.
- **Calibrate** define o limiar para você. Abafe as cordas e pressione **Start**: ele escuta o ruído por cerca de 4 segundos. Depois toque algumas notas soltas, tão suave quanto você chega a tocar. Ele para sozinho depois de quatro notas, ou pressione **Done**. Ele mostra quanto suas notas mais suaves estão acima do ruído, o limiar escolhido e quanto tempo uma nota tão suave soa antes que o gate a esmaeça. Pressione **Apply** para usá-lo. **Skip** o define só a partir do ruído. Se o seu toque mais suave estiver perto demais do ruído para o gate distingui-los, ele avisa: aumente o volume da guitarra ou reduza o ruído na origem. Calibre com a configuração com que você toca, já que ele mede o que o gate ouve. Se depois o ruído subir 6 dB acima do que ele mediu, aparece um ponto no botão Calibrate.
- **Sidechain**: o gate escuta seus pinos de sidechain em vez da sua entrada. Para cortar também o ruído que um drive ou um simulador de amplificador acrescenta, coloque o gate depois deles e ligue também a entrada da interface aos pinos de sidechain. O gate então decide a partir da guitarra limpa, que separa o que você toca do ruído muito melhor do que um sinal distorcido, e corta qualquer ruído que a cadeia tenha acrescentado. O Curve alinha os pinos de sidechain com a entrada do gate, qualquer que seja a latência dos plug-ins no meio. Se nada chegar aos pinos de sidechain, o gate escuta a sua entrada no lugar, e a janela avisa.
- **Lookahead**, desligado por padrão, abre o gate logo antes de cada nota, para que até o primeiro instante dela passe. Ele acrescenta 5 ms de latência (240 amostras a 48 kHz), que o Curve compensa; em bypass, não acrescenta nenhuma. No Studio, **Lookahead Time** define com quanta antecedência ele abre, até 5 ms; no Guitar são 2 ms.
- Cada modelo tem um preset padrão, **Guitar Default** e **Studio Default**, que volta os controles dele aos padrões; clique duas vezes em um botão para redefinir só ele. Sem Lookahead, não há latência. Multicanal; os pinos de sidechain são mono ou estéreo.

## Compressor

Dois pedais compressores clássicos, um limitador de picos de estúdio, um amplificador nivelador, dois compressores valvulados e um limitador limpo (Limiter). Escolha um com os botões no topo; a troca faz um crossfade de um para o outro.

O medidor embaixo mostra quanto o ganho está sendo reduzido ou, com **Output** selecionado acima, o nível de saída, como o Meter mostra: RMS, pico real e uma linha no pico real retido.

- **OTA** (MXR Dyna Comp) é modelado em um pedal compressor dos anos 1970, construído em torno de um chip OTA (amplificador operacional de transcondutância): um sustain esmagado e uniforme, com um clique no ataque de cada nota, porque o ganho cai um instante depois que a nota começa. **Sensitivity** ajusta quanto as notas fracas sobem, de cerca de 13 a 39 dB. **Output** ajusta o nível. Depois de cada nota, o ganho leva um ou dois segundos para voltar a subir.
- **VCA** (Boss CS-3) é modelado em um pedal compressor dos anos 1980, construído em torno de um chip VCA (amplificador controlado por tensão): mais suave, com muito sustain. **Sustain** ajusta quanto as notas fracas sobem, de cerca de 7 a 46 dB. **Attack** ajusta a rapidez com que o ganho volta a subir entre as notas, de cerca de um segundo a um décimo de segundo: mais alto deixa passar mais do ataque de cada nota, mesmo ao tocar rápido, e no máximo as notas graves ganham um pouco de aspereza, porque o ganho acompanha cada ciclo. **Tone** corta ou realça os agudos em até 10 dB. **Level** ajusta o nível de saída.
- **FET** (UREI 1176) é modelado no circuito de um limitador de picos de estúdio dos anos 1970, cujo ganho é controlado por um FET (transistor de efeito de campo): muito rápido, com alguma mordida, para vocais, baixo e bateria. Ele não tem threshold: **Input** ajusta quanto ele comprime, e **Output** o nível depois disso, que fica abaixo de -1 dBFS com Output em 0 dB. Os valores padrão tiram até cerca de 7 dB de uma execução com picos em torno de -12 dBFS; aumente Input para comprimir mais. **Attack**, de 20 a 800 µs, e **Release**, de 50 ms a 1,1 segundo, ajustam a rapidez com que o ganho cai e se recupera. Mais baixo é mais rápido, ao contrário dos botões do original. **Ratio** vai de 4:1 a 20:1; **All** é o original com todos os botões de razão pressionados ao mesmo tempo, para um som agressivo, que bombeia. Com Attack e Release no mais rápido, as notas graves distorcem, porque o ganho segue cada ciclo. Depois de um trecho forte e longo, os últimos dB levam cerca de um segundo para se recuperar, mesmo com o Release mais rápido.
- **Optical** (UREI LA-3A) é modelado em um amplificador nivelador de estado sólido, cujo ganho é definido por uma célula óptica, um painel luminoso que ilumina um fotorresistor: suave e uniforme, para vozes, baixo e mixagens. **Peak Reduction** ajusta quanto ele comprime, e **Gain** o nível depois. Com **Limit** desligado, a razão é de cerca de 2,5:1; ligado, de cerca de 4:1 em compressão profunda. Ele responde em cerca de um milissegundo, recupera metade em cerca de 200 ms e depois devagar, ao longo de alguns segundos, ou até 10 após uma compressão longa e forte, como a célula.
- **Variable-Mu** (Gates Sta-Level) é modelado em um amplificador nivelador valvulado dos anos 1950, com todo o circuito, do transformador de entrada ao de saída: suave e encorpado, para vozes, baixo e mixagens. Seu ganho é definido por uma válvula que amplifica menos à medida que o sinal carrega os capacitores de tempo. **Input** ajusta quanto ele comprime, e **Output** o nível depois. **Recovery** ajusta a rapidez com que o ganho volta, de cerca de um segundo em Fast a vários em Slow. Com **Double** ligado, ele volta antes após picos breves, mas devagar após trechos longos e fortes. **Balance** em 0% tem válvulas de saída perfeitamente casadas; mais alto, elas deixam de casar, o que acrescenta um pouco de calor, sobretudo nos graves. Por volta de 50% é o mais próximo das gravações de uma unidade real com as quais foi comparado. A diferença é sutil.
- **Tube Opto** (Tube-Tech CL 1B) é modelado em um compressor valvulado, que tem uma célula óptica como a do Optical, mas com controles de tempo e um amplificador valvulado depois: limpo e uniforme, para vozes, baixo e instrumentos acústicos. Um tom constante no nível de **Threshold**, de -50 a 0 dBFS, é reduzido em 1 dB, e o que soa mais forte, cada vez mais. **Ratio** vai de 2:1 a 10:1, e **Gain** ajusta o nível depois. **Timing** em Fixed age em poucos milissegundos e se recupera rápido; Manual segue **Attack** e **Release**, em que mais alto é mais lento; Both age como Fixed e se recupera conforme Release. Ataques fortes podem passar da escala cheia com Gain alto.
- **Limiter** é um limitador limpo com antecipação (lookahead): sua saída não passa de **Ceiling**, de -12 a 0 dBTP, medido como pico real (true peak), como o Meter mede. **Input** ajusta o ganho na entrada, de -12 a +24 dB: mais alto limita mais e soa mais alto. **Release** ajusta a rapidez com que o ganho se recupera após picos breves, de 10 ms a 1 segundo. Depois de uma limitação longa, ele se recupera até 5 vezes mais devagar, para que material sustentado não bombeie.
- OTA e VCA têm **Drive**, de -24 a +12 dB, que ajusta com que força o sinal excita o pedal. O nível de saída fica mais ou menos igual, mas mais Drive comprime mais cedo e acrescenta mais da aspereza do circuito.
- **Link**, ligado por padrão, dá a todos os canais um único detector, para que sejam reduzidos juntos e a imagem estéreo se mantenha. Desligue-o para comprimir cada canal separadamente.
- Cada modelo tem um preset padrão, **OTA Default**, **VCA Default**, **FET Default**, **Optical Default**, **Variable-Mu Default**, **Tube Opto Default** e **Limiter Default**, que volta seus controles aos valores padrão; clique duas vezes em um botão giratório para redefinir só ele.
- Com **Output**, **Level** ou **Gain** em 50%, a saída fica abaixo de -1 dBFS seja qual for o resto dos ajustes, mesmo nos ataques mais fortes. Os valores padrão tiram cerca de 10 dB de uma execução com picos por volta de -12 dBFS; para tocar mais suave, por volta de -24 dBFS, suba Sensitivity, Sustain ou Peak Reduction para cerca de 75%. No Optical, mais Peak Reduction também baixa o nível, como no original: traga-o de volta com Gain, que arredonda em vez de passar da escala cheia. Os valores padrão do Limiter deixam essa execução intacta e só pegam os picos.
- Variable-Mu e Tube Opto calculam um circuito valvulado inteiro para cada amostra, então usam mais o processador do que os outros modelos.
- Quase sem latência (4 amostras), exceto no Limiter: 2 ms (96 amostras a 48 kHz), porque ele olha à frente. O Curve compensa isso, e o Bypass mantém o mesmo atraso, então usar o bypass não desloca o tempo. Mudar para o Limiter ou sair dele desloca, ligeiramente. Multicanal.

## De-Esser

Suaviza os sons de “s” e “ch” estridentes de uma voz e deixa o resto como está. Ele os compara com o volume recente da voz, então funciona do mesmo jeito se a pessoa canta baixo ou alto, e não há threshold para ajustar.

- **Split**, o padrão, reduz só os agudos, e a voz mantém seu corpo. **Wide** reduz o som inteiro naquele momento, o que pode ser mais natural em fala.
- **Frequency** ajusta onde os sons estridentes começam, de 2 a 12 kHz: mais baixo para uma voz grave, mais alto para uma aguda. Ligue **Listen** para ouvir só o que ele retira: devem ser os “s” e nada mais. Se ouvir palavras, aumente Frequency ou diminua Sensitivity.
- **Sensitivity** ajusta quão fraco um “s” pode ser e ainda ser detectado. Se palavras comuns ficarem abafadas, diminua.
- **Reduction** ajusta quanto ele os reduz no máximo, até 20 dB. Demais, e a voz fica com a língua presa.
- A barra embaixo mostra quanto ele está reduzindo agora.
- Coloque-o depois de um compressor, que realça os “s”, e antes de um delay ou de uma reverberação, que os repetiriam. Sem latência. Multicanal, todos os canais são reduzidos juntos.

## Clipper

Faz clipping rígido de cada canal em um teto de -50 a 0 dBFS, como proteção contra reforços de EQ, com indicador de clipping. Só adiciona proteção quando o teto está abaixo de 0 dBFS. Sem latência. Multicanal.

## Volume

Um pedal de volume e um swell de volume automático. Escolha um modelo com os botões no topo. Multicanal, todos os canais no mesmo nível. Sem latência, exceto no Swell com **Every Note**.

- **Curve** define como o nível acompanha o pedal, ou o swell. **Linear** é uniforme, **Audio**, o padrão, é como a curva logarítmica de um pedal real, e **Steep** deixa quase todo o volume para o final. Um amp ou drive distorcido nivela o som, então antes dele o som parece chegar cedo: experimente **Steep**, ou ponha o Volume depois.
- **Pedal** é um pedal de volume.
  - **Position** vai do calcanhar em 0% à ponta em 100%. Na curva Audio, na metade fica 12 dB abaixo. Mapeie um pedal de expressão para ele com [MIDI Learn](midi-control.md).
  - **Min Volume** define o nível no calcanhar: Off para silêncio, ou até 0 dB, para o pedal ir de um nível mais baixo a um mais alto, por exemplo de base a solo.
- **Swell** faz cada nota entrar a partir do silêncio, para swells como de violino sem girar o botão de volume da guitarra.
  - **Rise** define quanto tempo cada nota leva para crescer, de 50 ms a 4 segundos.
  - **Sensitivity** define o quão suave uma nota pode ser e ainda crescer; as mais suaves ficam em silêncio.
  - **Restart** define o que inicia o próximo swell. Com **After Pause**, o padrão, a nota se mantém até o som parar, então tocar de novo soa no volume total. Com **Every Note**, uma nova nota reinicia o swell, mesmo sobre uma nota que ainda soa, que cai 20 dB e volta a crescer, mas uma nota na primeira metade de **Rise**, ou logo depois da anterior, como a próxima corda de um acorde tocado em batida, junta-se ao swell em andamento. Uma nota que vai sumindo é mantida até ficar 10 dB abaixo de **Sensitivity**, e então desaparece em fade, pronta para a próxima.
  - Ponha o Swell antes de um delay ou reverb para pads ambientes. Position continua definindo o nível, então um pedal de expressão continua sendo o volume geral. Com **Every Note** o som é atrasado em 10 ms, que o Curve compensa, para que a nota anterior possa ser abaixada antes de a nova chegar. Em bypass, não há atraso.
- A barra sob os botões mostra o ganho no momento.

Os nomes de produtos e empresas nesta página são marcas de seus donos, que não são afiliados ao Curve nem o endossam. Consulte [Nomes de produtos](curve-plugins.md#nomes-de-produtos).
