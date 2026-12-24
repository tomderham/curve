# Curve Plug-ins

O Curve inclui estes plug-ins. Para adicionar um plug-in a um preset, clique com o botão direito no fundo do editor e selecione Curve Plug-ins. Lá eles estão agrupados sob títulos, com as ferramentas primeiro.

Aponte para um controle em uma das janelas deles para ver o que ele faz, com o editor aberto ou não.

Diminua a janela do Meter, Tuner, Audio Recorder, Looper, Player, Metronome ou Music Remote, por exemplo para caber em um layout de palco, e ela mantém os controles que você usa para tocar, deixando de fora opções à medida que fica menor. Aumente-a para que elas voltem.


As janelas de Graphic EQ, Exciter, Gain, Volume, Compressor, Clipper, Pan, Stereo Utility, Widener, Sample Delay, Headphone Crossfeed, Headphone Speaker Emulation, IR Loader, NAM Loader, Noise Gate, A/B Switch e dos efeitos (BBD Modulation, Digital Delay, Drive, Envelope Filter, Phaser, Pitch, Reverb, Resonator, Saturation, Tape Echo e Tremolo) podem ser redimensionadas, e os controles crescem ou encolhem para caber. As que têm footswitch, pequenas o bastante, mostram só o footswitch, por exemplo para ligá-lo e desligá-lo em um layout de palco. A barra de título da janela diz qual é o modelo, como Rodent; se as barras de título das janelas bloqueadas não mostram nada (Nothing), o nome aparece acima do footswitch, ou dos Live Controls ou Custom Controls. Compressor, Graphic EQ, NAM Loader, Noise Gate, Volume e os efeitos mostram antes só os controles que você usa para tocar, como os botões do próprio pedal. A/B Switch, Sample Delay, Gain, Pan e Stereo Utility não têm footswitch, e só diminuem enquanto seus controles continuam legíveis.

O botão verde da barra de título leva qualquer uma dessas janelas a um tamanho que mostra todos os seus controles, e de volta ao anterior.

Para que uma janela mostre sempre a mesma coisa em qualquer tamanho, clique com o botão direito no fundo dela ou no footswitch, ou use Plug-in Window Shows no menu do nó, e selecione Live Controls (os controles que você usa para tocar e o footswitch), Custom Controls (os que você escolher) ou Footswitch Only. Com Native UI, ela volta a mudar conforme o tamanho. Clipper, Exciter, Headphone Crossfeed, Headphone Speaker Emulation, IR Loader e Widener não têm Live Controls. Clipper, Headphone Crossfeed e Headphone Speaker Emulation têm um botão liga/desliga no lugar do footswitch, então o menu deles tem Power Button Only. Gain, Pan, Stereo Utility, Sample Delay e A/B Switch também têm um botão liga/desliga, e mostram todos os controles em qualquer tamanho. Reduzido, o A/B Switch mostra um único botão que percorre suas opções. O botão verde continua mostrando todos os controles e depois devolve a janela a como estava. A escolha é salva como parte do layout de janelas. Em outro app, com os efeitos do Curve como plug-ins, ela vale até a janela ser fechada, e não há Custom Controls.

Custom Controls mostra até oito controles que você escolhe, ao lado do footswitch. Começa com os que você usa para tocar. Clique no + depois deles para escolher outros, ou clique com o botão direito em um deles para movê-lo ou removê-lo, como nos [outros plug-ins](editor.md). Um controle que o modelo atual não usa fica esmaecido e mantém seu lugar. No IR Loader, você pode incluir Next IR e Previous IR, e no NAM Loader, Next Model e Previous Model.

A maioria das janelas de efeitos é disposta como a frente de um aparelho: os controles principais ficam num painel, e os mais finos, e os acréscimos do Curve, abaixo dele. Uma janela no painel mostra o que o efeito faz com os ajustes atuais, calculado pelo próprio efeito, e é redesenhada quando você os muda; ela não se move com o que você toca. BBD Modulation e Phaser mostram sua varredura, ou no Analog Delay suas repetições; Envelope Filter, como seu filtro segue duas notas tocadas; Compressor, as duas notas na entrada e na saída; Tremolo, seu nível ao longo do tempo; Saturation e Drive, uma senoide na entrada e na saída; Tape Echo, sua fita e as cabeças que Mode escolhe; Reverb e Digital Delay, o que vem depois de uma curta rajada de ruído; Exciter, um tom em Tune e os harmônicos que ele acrescenta; Resonator, o acorde que ele faz soar num ruído rosa; Graphic EQ, sua resposta; Headphone Crossfeed, quanto do som de um lado chega a cada ouvido; Headphone Speaker Emulation, o som da sala depois do som dos alto-falantes; Widener, onde caem as notas do Double ou as cópias do Micro-Pitch em relação ao som seco (antes ou depois, mais agudas ou mais graves, e maiores quanto mais fortes) e, no Spread e no Width, os níveis no centro e nos lados; IR Loader, o nível da IR ao longo do tempo, ou a resposta de frequência de um gabinete; e Pitch, a altura e o nível de cada voz ao lado da sua nota (no Bend, a altura ao longo do tempo enquanto o pedal vai do calcanhar à ponta e volta, ou enquanto Hold é pressionado e solto). No Noise Gate, a janela é o seu medidor ao vivo, e as leituras ao vivo, como a velocidade atual do Tremolo, também aparecem na janela.

A maioria dessas janelas tem uma barra no topo. Clique em ? na ponta direita dela para abrir a parte deste guia sobre o plug-in. Os efeitos que têm presets (BBD Modulation, Compressor, Digital Delay, Drive, Envelope Filter, Exciter, Graphic EQ, Noise Gate, Phaser, Pitch, Resonator, Reverb, Saturation, Tape Echo, Tremolo, Volume e Widener) também mostram ali o nome do preset atual. Clique no nome para carregar um dos Factory Presets ou um dos seus User Presets, ou clique em ‹ ou › para percorrê-los. Um * depois do nome indica que algum ajuste mudou desde que o preset foi carregado.

No mesmo menu, Save As... salva os ajustes atuais como um preset seu, e Save, Rename... e Delete alteram o que está carregado. Seus presets ficam em ~/Library/Audio/Presets/Curve, em uma pasta para cada efeito; Show User Presets in Finder a abre. Carregar um preset deixa Bypass como está, assim como os controles que você toca em vez de ajustar, como Freeze no Reverb. Um preset do Curve guarda os ajustes de cada plug-in junto com o nome do preset de onde vieram. Deixe a janela pequena o bastante e a barra desaparece.

## Encontrar um plug-in

- [Ferramentas e reprodução](tools-and-playback.md): Transport, Score Viewer, Music Remote, Audio Recorder, Looper, Player, Loop Player, Metronome
- [EQ e dinâmica](eq-and-dynamics.md): Parametric EQ, Graphic EQ, Exciter, Gain, Volume, Noise Gate, Compressor, Clipper, Meter
- [Amplificadores, fones de ouvido e estéreo](amps-headphones-stereo.md): IR Loader, NAM Loader, Headphone Crossfeed, Headphone Speaker Emulation, Pan, Stereo Utility, Widener, Mid/Side Encoder, Mid/Side Decoder, Sample Delay, Invert Phase, A/B Switch
- [Afinação e Pitch](tuning-and-pitch.md): Tuner, Chords, Pitch, Resonator
- [Drive e Saturation](drive-and-saturation.md): Drive, Saturation
- [Modulation e filtros](modulation-and-filters.md): BBD Modulation, Phaser, Tremolo, Envelope Filter
- [Delay e Reverb](delay-and-reverb.md): Digital Delay, Tape Echo, Reverb

## Controles com MIDI Learn

Consulte [Controle MIDI](midi-control.md) para ver o que cada plug-in disponibiliza.
