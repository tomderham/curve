# Los plug-ins de Curve en un DAW

Muchos de los plug-ins de Curve también están disponibles como Audio Units y VST3, para usarlos en un DAW como Logic Pro, Ableton Live o Cubase. Son gratuitos y son los mismos plug-ins: el mismo sonido, los mismos controles y los mismos presets. Curve ya los lleva integrados, así que no necesitas estas versiones para usarlos allí, y Curve no las muestra en sus menús.

## Instalarlos

Necesitan macOS 14.2 o posterior, en un Mac con chip de Apple o procesador Intel.

1. Descarga [Curve_FX_Installer.pkg](https://github.com/tomderham/curve/releases/latest/download/Curve_FX_Installer.pkg) y ábrelo. Los instala todos, en ambos formatos. Para omitir algunos, haz clic en «Personalizar» en la página «Tipo de instalación».
2. Abre tu DAW, o ciérralo y vuelve a abrirlo. Los nombres de los plug-ins empiezan todos por Curve, y su fabricante es Curve FX.

Cada versión de Curve tiene un instalador con el mismo número de versión. Para actualizar, ejecuta el nuevo.

Para eliminarlos, cierra tu DAW y borra los que empiezan por Curve de `/Library/Audio/Plug-Ins/Components` y `/Library/Audio/Plug-Ins/VST3`.

## Cuáles hay

- [Amplificadores y gabinetes](amps-and-cabinets.md): Guitar Amp, Bass Amp, IR Loader
- [Drive y Saturation](drive-and-saturation.md): Drive, Saturation
- [EQ y dinámica](eq-and-dynamics.md): Graphic EQ, Exciter, Noise Gate, Compressor, De-Esser
- [Modulation y filtros](modulation-and-filters.md): BBD Modulation, Phaser, Tremolo, Rotary, Envelope Filter
- [Delay y Reverb](delay-and-reverb.md): Digital Delay, Tape Echo, Granular, Reverb
- [Afinación y Pitch](tuning-and-pitch.md): Chords, Harmony Ideas, Pitch, Resonator
- [Estéreo (Stereo)](stereo.md): Widener
- [EQ y corrección para auriculares](eq-and-autoeq.md): Headphone Speaker Emulation
- [Loops](loops.md): Looper

## Qué cambia en un DAW

- **La ventana** siempre muestra todos los controles. Arrastra su esquina inferior derecha para agrandarla o reducirla. Su tamaño se guarda con tu proyecto.
- **La automatización** funciona con las perillas y los interruptores, pero no con la elección de modelo, circuito, modo o género, ni con el carácter de Reverb. Tu proyecto sí los guarda.
- **MIDI Learn**, las escenas y los pedales son propios de Curve. En un DAW, usa en su lugar su automatización y sus asignaciones de controladores. Los botones de Looper se pueden automatizar, así que puedes asignarlos a una pedalera.
- **Los presets** que guardas para un plug-in se comparten entre Curve y tu DAW.
- **Chords** retiene el sonido unos segundos, igual que en Curve, y tu DAW retrasa las demás pistas para que coincidan. Apágalo mientras grabas o tocas en directo.
- **Harmony Ideas** va en la pista que reproduce el loop. Para darle acordes desde un teclado MIDI, tu DAW tiene que poder enviar MIDI a un efecto de audio.
- **Looper** no guarda su loop con tu proyecto. Para conservar uno, haz clic en **Save as File...**.
