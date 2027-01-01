# Os plug-ins do Curve em uma DAW

Muitos dos plug-ins do Curve também estão disponíveis como Audio Units e VST3, para usar em uma DAW como Logic Pro, Ableton Live ou Cubase. Eles são gratuitos e são os mesmos plug-ins: o mesmo som, os mesmos controles e os mesmos presets. O Curve já os traz integrados, então você não precisa dessas versões para usá-los nele, e o Curve não as mostra nos menus.

## Instalar

Eles exigem o macOS 14.2 ou posterior, em um Mac com chip da Apple ou processador Intel.

1. Baixe o [Curve_FX_Installer.pkg](https://github.com/tomderham/curve/releases/latest/download/Curve_FX_Installer.pkg) e abra-o. Ele instala todos, nos dois formatos. Para deixar alguns de fora, clique em “Personalizar” na página “Tipo de Instalação”.
2. Abra sua DAW, ou encerre-a e abra-a de novo. Os nomes dos plug-ins começam todos com Curve, e o fabricante deles é Curve FX.

Cada versão do Curve tem um instalador com o mesmo número de versão. Para atualizar, execute o novo.

Para removê-los, encerre sua DAW e apague os que começam com Curve de `/Library/Audio/Plug-Ins/Components` e `/Library/Audio/Plug-Ins/VST3`.

## Quais existem

- [Amplificadores e gabinetes](amps-and-cabinets.md): Guitar Amp, Bass Amp, IR Loader
- [Drive e Saturation](drive-and-saturation.md): Drive, Saturation
- [EQ e dinâmica](eq-and-dynamics.md): Graphic EQ, Exciter, Noise Gate, Compressor, De-Esser
- [Modulation e filtros](modulation-and-filters.md): BBD Modulation, Phaser, Tremolo, Rotary, Envelope Filter
- [Delay e Reverb](delay-and-reverb.md): Digital Delay, Tape Echo, Granular, Reverb
- [Afinação e Pitch](tuning-and-pitch.md): Chords, Harmony Ideas, Pitch, Resonator
- [Estéreo (Stereo)](stereo.md): Widener
- [EQ e correção para fones de ouvido](eq-and-autoeq.md): Headphone Speaker Emulation
- [Loops](loops.md): Looper

## O que muda em uma DAW

- **A janela** sempre mostra todos os controles. Arraste o canto inferior direito para aumentá-la ou diminuí-la. O tamanho é salvo com o seu projeto.
- **A automação** funciona para os botões giratórios e as chaves, mas não para a escolha de modelo, circuito, modo ou gênero, nem para o caráter do Reverb. Seu projeto salva esses ajustes mesmo assim.
- **MIDI Learn**, cenas e footswitches são próprios do Curve. Em uma DAW, use a automação e as atribuições de controladores dela. Os botões do Looper podem ser automatizados, então você pode atribuí-los a um controlador de pé.
- **Os presets** que você salva para um plug-in são compartilhados entre o Curve e a sua DAW.
- **Chords** segura o som por alguns segundos, como no Curve, e sua DAW atrasa as outras faixas para acompanhar. Desligue-o enquanto grava ou toca ao vivo.
- **Harmony Ideas** vai na faixa que toca o loop. Para dar acordes a ele com um teclado MIDI, sua DAW precisa conseguir enviar MIDI a um efeito de áudio.
- **O Looper** não salva o loop com o seu projeto. Para guardar um, clique em **Save as File...**.
