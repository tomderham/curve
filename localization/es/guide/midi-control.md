# Control MIDI

Un controlador o teclado MIDI puede tocar plug-ins de instrumento, cambiar parámetros de plug-ins, omitir o silenciar nodos y cambiar de preset. Actívalo en las entradas MIDI de [Audio Settings](audio-settings.md).

## Elegir cómo controlar un plug-in

Hay dos formas de controlar un plug-in desde tu controlador:

- **Conectar MIDI al plug-in.** Un nodo MIDI Input envía MIDI directamente al pin de entrada ámbar del plug-in, y el plug-in decide qué hacer con él. Úsalo para tocar un instrumento y para usar cualquier asignación MIDI integrada en el plug-in.
- **Usar MIDI Learn de Curve.** Curve lee el controlador por sí mismo y cambia por ti los parámetros, la omisión o el silencio del plug-in. No necesita ningún nodo MIDI Input ni conexiones. Úsalo para plug-ins sin pin de entrada ámbar, y para la omisión y el silencio.

MIDI Learn solo puede llegar a los parámetros que un plug-in pone a disposición de su host. Algunos plug-ins, sobre todo los instrumentos grandes, solo ofrecen algunos de sus controles. Si mover un control en la ventana del plug-in durante MIDI Learn no tiene efecto, Curve no puede asignar ese control.

Si un plug-in tiene un pin de entrada ámbar y su propia función de aprendizaje MIDI, suele ser la opción más sencilla, porque normalmente llega a todos los controles. Conecta un nodo MIDI Input al plug-in y configura la asignación en la ventana del plug-in. Su manual explica cómo.

Usa un solo método para cada perilla o botón. Un control asignado con MIDI Learn de Curve no llega a los plug-ins a través del nodo MIDI Input, así que el plug-in no responderá a él.

## Tocar un plug-in de instrumento

1. Haz clic con el botón derecho en el fondo del editor y añade tu plug-in de instrumento.
2. Haz clic con el botón derecho en el fondo del editor y selecciona MIDI I/O > MIDI Input.
3. Arrastra desde el pin ámbar del nodo MIDI Input hasta el pin ámbar de la parte superior del instrumento. Los pines y conexiones MIDI son ámbar, y los de audio son grises.
4. Arrastra desde los pines de salida grises del instrumento hasta el nodo Audio Output.
5. Selecciona Save As Preset... para conservar la configuración.

Los plug-ins de efecto que responden a MIDI se conectan de la misma forma. Para enviar MIDI desde un plug-in a un dispositivo externo, activa el dispositivo como salida MIDI en Audio Settings y conecta el pin de salida ámbar del plug-in a un nodo MIDI Output.

## Asignar un control con MIDI Learn

1. Haz clic en el icono de menú de la parte superior izquierda del editor y selecciona MIDI Learn. El editor muestra un borde resaltado y la barra de estado te guía.
2. Elige qué controlar:
   - Para un parámetro de plug-in, abre la ventana del plug-in y mueve el control. En los plug-ins propios de Curve, como Looper, haz clic en el botón.
   - Para la omisión de un nodo, haz clic en su botón de encendido.
   - Para silenciar un nodo, haz clic con el botón derecho en él y selecciona Mute.
   - Para el tempo, Tap o Start/Stop, haz clic en él en la barra superior del editor o en la ventana de la herramienta Transport.
3. Mueve una perilla, fader o botón de tu controlador. La asignación se crea al momento y puedes seguir asignando otros controles.
4. Pulsa Esc, o vuelve a seleccionar MIDI Learn, para terminar.

Las asignaciones se guardan con el preset, así que usa Save As Preset... para conservarlas.

Los nodos del máster se asignan de la misma forma, y esas asignaciones se guardan con el preset de máster. Consulta [El máster](master.md).

## Eliminar una asignación

- Para eliminar la asignación del parámetro, la omisión o el silencio seleccionados, pulsa Suprimir durante MIDI Learn.
- Para eliminar todas las asignaciones de un nodo, haz clic con el botón derecho en él y selecciona Clear MIDI Mappings.
- Para mover un control a otro destino, elimina su asignación anterior, ya que volver a asignarlo añade un destino.

## Cómo se comportan los controles asignados

- Las perillas y los faders (CC) cubren todo el rango de un parámetro. Puedes reducirlo en MIDI Mappings..., más abajo.
- Las notas y los cambios de programa alternan el destino.
- Para la omisión y el silencio, y para parámetros de activado/desactivado como Record, Curve detecta si un botón CC es momentáneo, en el que cada pulsación lo alterna, o enclavado, en el que sigue el estado del botón.
- Un control puede manejar varios destinos: vuelve a asignarlo con MIDI Learn para añadir otro. Un control con varios destinos no toca los parámetros de los nodos silenciados, así que en las [escenas](presets.md) una misma perilla puede controlar el instrumento que use cada escena.
- Una perilla o un fader asignado al tempo recorre de 40 a 240 BPM, un rango que puedes reducir en MIDI Mappings.... Un botón en Tap marca el tempo, y uno en Start/Stop inicia y detiene el transporte.

Los nodos con asignaciones muestran un pequeño icono de conector MIDI. Sitúa el puntero sobre el nodo para ver sus asignaciones en la barra de estado.

Los mensajes MIDI asignados no se pasan a los plug-ins a través del nodo MIDI Input. El resto del MIDI sí.

## Ajustar una asignación

Haz clic en el icono de menú de la parte superior izquierda de la ventana del editor y selecciona MIDI Mappings... para ver las asignaciones del preset cargado y las del máster. La ventana puede quedarse abierta mientras usas MIDI Learn o cambias de preset. Para cada asignación puedes ajustar:

- **Mode:** Range, en el que una perilla o fader fija el valor; Toggle, en el que cada pulsación cambia entre dos valores; o Follow, en el que el destino sigue a un botón y está activado mientras se mantiene pulsado o enclavado.
- **Input:** los valores que envía una perilla, fader o pedal de un extremo a otro de su recorrido, 0–127 si no lo cambias. Si un pedal de expresión no llega a 0 o 127, de modo que el parámetro nunca alcanza del todo From o To, haz clic en Learn, mueve el pedal de un extremo al otro y haz clic en Done. O escribe los dos valores, por ejemplo 5–120. Input solo se aplica al modo Range.
- **From y To:** los valores entre los que se mueve una perilla o fader. Un rango más estrecho da pasos más finos, por ejemplo de -20 dB a +6 dB en un nodo Gain. En Toggle y Follow, son los valores de desactivado y activado. Escribe un valor en las unidades del parámetro, o un porcentaje como 25%.
- **Invert:** invierte el control.

Las asignaciones de omisión y silencio no tienen From ni To. Haz clic en × para eliminar una asignación. Las asignaciones se guardan con el preset, así que usa Save As Preset... para conservar los cambios.

## Cambiar de preset desde un controlador

Selecciona Settings > Preferences... y luego la pestaña MIDI. Estos ajustes se aplican a todos los presets:

- **Program Change Selects Preset:** desactivado por defecto. Los cambios de programa seleccionan presets por orden alfabético: el programa 1 carga el primer preset, el 2 el segundo, y así sucesivamente. Los números son los que muestran la mayoría de los controladores, empezando por 1. El MIDI en sí envía uno menos, así que un controlador que muestra de 0 a 127 selecciona el primer preset con 0.
- **Program Numbers...:** da a un preset un número propio, para que no cambie al añadir o renombrar presets. Los demás presets toman los números que quedan.
- **Next Preset Control** y **Previous Preset Control:** haz clic en MIDI Learn... junto a uno y pulsa el botón de tu controlador que quieras usar. Recorren los presets en el orden en que aparecen en el [panel de la barra de menús](menu-bar-panel.md), con cada grupo de escenas junto.
- **Clear Preset Controls:** elimina ambas asignaciones de botones.

Si el preset cargado o el máster asigna ese mismo control, se usa esa asignación. Los presets no cambian por MIDI mientras está abierta una ventana como Save As Preset... o Audio Settings.

## Controles para toda la app

En Plug-in Windows, Output y Master, en la misma pestaña, puedes asignar botones que funcionan en todos los presets:

- **Show/Hide Windows:** muestra u oculta a la vez las ventanas de plug-ins del preset. Consulta [Ventanas de plug-ins](editor.md).
- **Restore Layout:** vuelve a dejar las ventanas de plug-ins del preset como las tiene su diseño de ventanas.
- **Mono**, **Dim** y **Mute Output:** los interruptores de salida del [panel de la barra de menús](menu-bar-panel.md).
- **Next Master** y **Previous Master:** cambian al [preset de máster](master.md) siguiente o anterior.

Haz clic en MIDI Learn... junto a uno y pulsa el botón de tu controlador. Cada pulsación lo activa o desactiva o, en Next Master y Previous Master, cambia de preset de máster. Haz clic en Clear para eliminarlo.

## Controles de los plug-ins propios de Curve

| Plug-in | Controles |
|---|---|
| Gain | Ganancia y silencio |
| Volume | Mode, Curve, Restart, Position, Min Volume, Rise y Sensitivity |
| Pan | Panorama |
| Clipper | Ceiling |
| Tuner | Mute, Reference y Tone |
| Chords | Delay, Capo y Spelling |
| Harmony Ideas | Genre, Ideas, Section, Level, After My Loop, Mute Input, Chords, Bass y Drums |
| Stereo Utility | Mode y anchura |
| Widener | Modelo, sus botones y sus controles |
| Headphone Crossfeed | Modelo, Amount y Angle |
| Headphone Speaker Emulation | Modelo, Finish, Monitors, Console, Hold Level y sus controles |
| A/B Switch | Select |
| Audio Recorder | Inicio y parada de grabación, y Auto (iniciar con sonido) |
| Looper | Loop, Stop/Play, Undo/Redo, Clear, Play Once, Loop Volume, Older Layers, Reverse y Half Speed |
| Player | Play/Pause, Stop, Next Track, Previous y Level |
| Loop Player | Play/Pause, Stop/Play, Play Slot 1–8, Next Slot, Previous Slot, Launch, Pitch, Speed, Sync, Time y Level |
| Metronome | Volume, Accent y Clicks |
| Music Remote | Play/Pause, Next Track, Previous Track y Volume |
| Score Viewer | Next Page y Previous Page |
| IR Loader | Next IR y Previous IR, y sus controles |
| NAM Loader | Next Model y Previous Model, Output Mode y sus controles |
| Los demás efectos, como Compressor, Drive, Phaser y Reverb | El modelo, si hay varios, sus botones y sus controles |

Invert Phase y Mid/Side Encoder y Decoder no tienen ajustes, así que asigna su omisión. Sample Delay no se puede asignar.
