# Curve Plug-ins

Curve incluye estos plug-ins. Para añadir un plug-in a un preset, haz clic con el botón derecho en el fondo del editor y selecciona Curve Plug-ins. Ahí aparecen agrupados por encabezados, con las herramientas primero.

Sitúa el puntero sobre un control en una de sus ventanas para ver qué hace, esté o no abierto el editor.

Si haces más pequeña la ventana de Meter, Tuner, Audio Recorder, Looper, Player, Metronome o Music Remote, por ejemplo para que encaje en una disposición para directo, conserva los controles que usas al tocar y va dejando fuera opciones a medida que se reduce. Hazla más grande para recuperarlas.


Las ventanas de Graphic EQ, Exciter, Gain, Volume, Compressor, Clipper, Pan, Stereo Utility, Widener, Sample Delay, Headphone Crossfeed, Headphone Speaker Emulation, IR Loader, NAM Loader, Noise Gate, A/B Switch y los efectos (BBD Modulation, Digital Delay, Drive, Envelope Filter, Phaser, Pitch, Reverb, Resonator, Saturation, Tape Echo y Tremolo) se pueden redimensionar, y sus controles crecen o se encogen para ajustarse. Las que tienen pedal de pie, si las haces lo bastante pequeñas, solo muestran el pedal, por ejemplo para activarlo desde una disposición para directo. La barra de título de la ventana indica el modelo, como Rodent; si las barras de título de las ventanas bloqueadas no muestran nada (Nothing), el nombre aparece encima del pedal, o de los Live Controls o Custom Controls. Compressor, Graphic EQ, NAM Loader, Noise Gate, Volume y los efectos muestran antes solo los controles que usas al tocar, como las perillas propias de un pedal. A/B Switch, Sample Delay, Gain, Pan y Stereo Utility no tienen pedal, y solo se reducen mientras sus controles se puedan leer.

El botón verde de la barra de título lleva cualquiera de estas ventanas a un tamaño que muestra todos sus controles, y de vuelta al anterior.

Para que una ventana muestre siempre lo mismo a cualquier tamaño, haz clic derecho en su fondo o en su pedal, o usa Plug-in Window Shows en el menú de su nodo, y selecciona Live Controls (los controles que usas al tocar y el pedal), Custom Controls (los que elijas) o Footswitch Only. Con Native UI vuelve a cambiar según el tamaño de la ventana. Clipper, Exciter, Headphone Crossfeed, Headphone Speaker Emulation, IR Loader y Widener no tienen Live Controls. Clipper, Headphone Crossfeed y Headphone Speaker Emulation tienen un botón de encendido en lugar del pedal, así que en su menú aparece Power Button Only. Gain, Pan, Stereo Utility, Sample Delay y A/B Switch también tienen un botón de encendido, y muestran todos los controles a cualquier tamaño. En tamaño pequeño, A/B Switch muestra un solo botón que recorre sus opciones. El botón verde sigue mostrando todos los controles y luego devuelve la ventana a como estaba. La elección se guarda como parte del diseño de ventanas. En otra app, con los efectos de Curve como plug-ins, dura hasta que se cierra la ventana, y no hay Custom Controls.

Custom Controls muestra hasta ocho controles que tú eliges, junto al pedal. Empieza con los que usas al tocar. Haz clic en el + que hay después de ellos para elegir otros, o haz clic derecho en uno para moverlo o quitarlo, como en los [demás plug-ins](editor.md). Un control que el modelo actual no usa se atenúa y conserva su sitio. En IR Loader puedes incluir Next IR y Previous IR, y en NAM Loader, Next Model y Previous Model.

La mayoría de las ventanas de efectos están dispuestas como el frente de un aparato: los controles principales están en un panel, y los más finos, y los añadidos de Curve, debajo. Una ventana en el panel muestra lo que hace el efecto con los ajustes actuales, calculado por el propio efecto, y se vuelve a dibujar al cambiarlos; no se mueve con lo que tocas. BBD Modulation y Phaser muestran su barrido, o en Analog Delay sus repeticiones; Envelope Filter, cómo su filtro sigue dos notas punteadas; Compressor, las dos notas a la entrada y a la salida; Tremolo, su nivel a lo largo del tiempo; Saturation y Drive, una senoide a la entrada y a la salida; Tape Echo, su cinta y los cabezales que elige Mode; Reverb y Digital Delay, lo que sigue a una breve ráfaga de ruido; Exciter, un tono en Tune y los armónicos que le añade; Resonator, el acorde que hace sonar en el ruido rosa; Graphic EQ, su respuesta; Headphone Crossfeed, cuánto del sonido de un lado llega a cada oído; Headphone Speaker Emulation, el sonido de la sala tras el de los altavoces; Widener, los niveles en el centro y a los lados; IR Loader, la IR; y Pitch, el tono que sale frente a tu nota, en semitonos (en Bend, mientras el pedal va del talón a la punta y vuelve, o mientras se pulsa y se suelta Hold). En Noise Gate, la ventana es su medidor en directo, y las lecturas en directo, como la velocidad actual de Tremolo, también aparecen en la ventana.

La mayoría de estas ventanas tienen una barra en la parte superior. Haz clic en ? en su extremo derecho para abrir la parte de esta guía dedicada a ese plug-in. Los efectos que tienen presets (BBD Modulation, Compressor, Digital Delay, Drive, Envelope Filter, Exciter, Graphic EQ, Noise Gate, Phaser, Pitch, Resonator, Reverb, Saturation, Tape Echo, Tremolo, Volume y Widener) también muestran ahí el nombre del preset actual. Haz clic en el nombre para cargar uno de los Factory Presets o uno de tus User Presets, o haz clic en ‹ o › para recorrerlos. Un * tras el nombre indica que algún ajuste ha cambiado desde que se cargó el preset.

En el mismo menú, Save As... guarda los ajustes actuales como un preset propio, y Save, Rename... y Delete cambian el que está cargado. Tus presets se guardan en ~/Library/Audio/Presets/Curve, en una carpeta para cada efecto; Show User Presets in Finder la abre. Cargar un preset deja Bypass como está, y también los controles que tocas en lugar de ajustar, como Freeze en Reverb. Un preset de Curve guarda los ajustes de cada plug-in junto con el nombre del preset del que vienen. Si haces la ventana lo bastante pequeña, la barra desaparece.

## Buscar un plug-in

- [Herramientas y reproducción](tools-and-playback.md): Transport, Score Viewer, Music Remote, Audio Recorder, Looper, Player, Loop Player, Metronome
- [EQ y dinámica](eq-and-dynamics.md): Parametric EQ, Graphic EQ, Exciter, Gain, Volume, Noise Gate, Compressor, Clipper, Meter
- [Amplificadores, auriculares y estéreo](amps-headphones-stereo.md): IR Loader, NAM Loader, Headphone Crossfeed, Headphone Speaker Emulation, Pan, Stereo Utility, Widener, Mid/Side Encoder, Mid/Side Decoder, Sample Delay, Invert Phase, A/B Switch
- [Afinación y Pitch](tuning-and-pitch.md): Tuner, Pitch, Resonator
- [Drive y Saturation](drive-and-saturation.md): Drive, Saturation
- [Modulation y filtros](modulation-and-filters.md): BBD Modulation, Phaser, Tremolo, Envelope Filter
- [Delay y Reverb](delay-and-reverb.md): Digital Delay, Tape Echo, Reverb

## Controles asignables por MIDI

Consulta [Control MIDI](midi-control.md) para ver qué ofrece cada plug-in.
