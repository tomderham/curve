# Herramientas y reproducción

## Herramientas (Tools)

Las herramientas no tienen audio, solo una ventana: Transport, Score Viewer y Music Remote. Aparecen primero en Curve Plug-ins, y en el editor se muestran como chips en una franja en la parte superior, fuera del flujo de la señal, en lugar de como nodos que se conectan. Haz doble clic en un chip, o en su botón de ventana, para abrir su ventana, y vuelve a hacer clic en el botón para cerrarla. Haz clic con el botón derecho para ver las mismas opciones que en un nodo. Un preset tiene como mucho una de cada: si eliges una que ya tiene, marcada en el menú, su ventana pasa al frente. El [panel de la barra de menús](menu-bar-panel.md) puede tener un botón para cada una en su sección Tools, que está desactivada hasta que la actives en Preferences > Menu Bar.

### Transport

El tempo, el compás, Tap y Play/Stop del preset, junto con Mono, Dim, Mute, el volumen y el nivel de salida, en una ventana propia. Es la barra superior del editor y las secciones Tempo y de salida del [panel de la barra de menús](menu-bar-panel.md), para una disposición de directo en la que no quieres tener el editor abierto. No tiene audio. En la parte superior aparece el nombre del preset cargado. En una ventana estrecha, pone los controles de salida en una segunda fila. Sus controles se escalan con la ventana, que mantiene su forma al agrandarla.

El tempo y el compás son los del preset, y los controles de salida son los de Curve, así que son los mismos dondequiera que los cambies. Su ventana se abre con el preset y se queda donde la pongas, como las ventanas de otros plug-ins.

### Score Viewer

Muestra un PDF o una imagen de una partitura, un cifrado o una letra. No tiene audio. Haz clic en Open..., o arrastra un archivo a su ventana. Admite archivos PDF, PNG, JPEG, TIFF, GIF y HEIC.

Pasa las páginas con sus botones, deslizando en el trackpad o, mientras Curve es la app activa, con las flechas, Re Pág y Av Pág, o la barra espaciadora, que es lo que envían la mayoría de los pedales Bluetooth para pasar páginas. También puedes asignar Next Page y Previous Page a un controlador con [MIDI Learn](midi-control.md). Haz clic en Two Pages para mostrar dos páginas una junto a otra.

El archivo y la página se guardan con el preset. Configúralo con Vary by Scene para que cada [escena](presets.md) tenga su propia página. Cuando las ventanas de plug-ins del preset están [bloqueadas](editor.md), solo muestra la partitura. Open... empieza en tu carpeta Documentos, o en la carpeta elegida en la pestaña Files de Preferences.

### Music Remote

Controla la app Música o Spotify, para que puedas tocar sobre una canción sin salir de Curve. No tiene audio propio. Para escuchar la app a través de tus plug-ins, usa [loopback](loopback.md).

Su ventana muestra lo que se está reproduciendo, con su portada, y permite reproducirlo y pausarlo, ir a la pista siguiente o anterior y moverse por la canción.

El deslizador que hay después de los controles ajusta el volumen en Música o Spotify, que es el volumen propio de la app, no el de tu Mac. Asigna Volume a una perilla o a un pedal de expresión con [MIDI Learn](midi-control.md) para cambiarlo mientras tocas. Un cambio hecho en la propia app aparece la próxima vez que Music Remote pregunte a la app qué está sonando, lo que puede tardar hasta 15 segundos. Una ventana pequeña omite el deslizador cuando no hay sitio para él.

- **Música:** busca en tu biblioteca en la pestaña Library, o reproduce una de tus listas. Search Apple Music abre la búsqueda en la app Música, para canciones que no están en tu biblioteca.
- **Spotify:** Curve no puede buscar en Spotify. En Spotify, selecciona Compartir > Copiar enlace en una canción, un álbum o una lista, pega el enlace en Music Remote y pulsa Retorno.

En una ventana más pequeña, lo que se está reproduciendo y los controles comparten una fila, con la biblioteca todavía debajo. Aún más pequeña, hasta unos 200 puntos de alto, las pestañas y la búsqueda comparten una fila, junto a una imagen más pequeña, con una lista corta de resultados. Una ventana ancha y baja, como una franja en la parte inferior de una disposición de directo, pone la biblioteca junto a lo que se está reproduciendo. Solo una ventana muy baja y estrecha muestra únicamente lo que se está reproduciendo.

La primera vez, macOS pregunta si Curve puede controlar Música o Spotify. Permítelo; de lo contrario, Music Remote no puede funcionar.

## Grabación y reproducción (Record and Play)

### Audio Recorder

Graba lo que conectes a él. Multicanal. Haz clic en el botón de grabación para empezar y parar. La ventana muestra el tiempo y una forma de onda en desplazamiento mientras graba.

- **Name:** cómo se llaman las grabaciones. Con un nombre, como Verse, se numeran Verse 1, Verse 2, etc. Sin nombre, se llaman Curve Recording seguido de la fecha y la hora.
- **Format:** WAV 16-bit, WAV 24-bit, WAV 32-bit Float, FLAC 16-bit, FLAC 24-bit o AIFF 24-bit. FLAC no tiene pérdidas y ocupa aproximadamente la mitad que WAV. Los formatos de 16 y 24 bits llevan dither, así que los sonidos más débiles se funden en un siseo tenue y constante en lugar de sonar granulosos, y el silencio sigue siendo silencio total.
- **Normalize:** guarda cada grabación con su pico más alto a −1 dBFS, subiendo o bajando su nivel. Curve graba primero en un archivo oculto y, cuando se detiene, guarda la grabación en el formato elegido, mientras la ventana muestra Normalizing. Una grabación en silencio no se sube. Si una grabación no se puede normalizar, por ejemplo porque el disco está lleno, se conserva tal como se grabó, como archivo WAV 32-bit Float con (not normalized) en el nombre, y la ventana muestra Not normalized. Lo mismo ocurre, la próxima vez que se abre Curve, con una grabación que estaba grabando o normalizando cuando se cerró inesperadamente.
- **Pre-roll:** Off, o los 10, 30 o 60 segundos anteriores a Record. Curve conserva entonces el último minuto de lo que oye, así que si tocas algo que te gusta antes de pulsar Record, la grabación lo incluye igualmente.
- **Start on sound, stop after:** graba por sí solo, empezando cuando comienza el sonido, incluido el pre-roll, y parando tras el tiempo de silencio elegido, de 2 a 60 segundos.

La última grabación aparece en la parte inferior. Haz doble clic en ella para abrirla, arrástrala a otra app, o haz clic con el botón derecho para abrirla, mostrarla en el Finder, renombrarla o moverla a la Papelera. Haz clic en Show in Finder para verla en la carpeta de grabaciones.

Las grabaciones se guardan en tu Escritorio, o en la carpeta elegida en la pestaña Files de Preferences. Si una grabación no se puede escribir, por ejemplo porque el disco está lleno, se detiene e indica Recording failed, con el motivo al situar el puntero encima. Si una no puede empezar, por ejemplo porque su carpeta ya no existe, lo indica, y Start on sound espera hasta que lo desactives y vuelvas a activarlo.

### Looper

Hace loops con lo que entra, como un pedal de loop. Estéreo. Asigna sus pedales a pedales reales con [MIDI Learn](midi-control.md) para usarlo sin manos.

Su ventana está dispuesta como un pedal: una pantalla que muestra lo que hace Looper y el loop, con el punto donde suena; perillas; y una fila de pedales, que actúan al pisarlos, no al soltarlos.

- **El pedal principal** graba, cierra el loop y lo reproduce, superpone grabaciones sobre él y lo vuelve a reproducir, por turnos. Su nombre dice lo que hará a continuación, y su luz muestra lo que hace el loop: roja al grabar, amarilla al superponer, verde al reproducir, y parpadea mientras espera para grabar.
- Mientras graba o superpone, la pantalla muestra REC. Al superponer, también sombrea la parte del loop grabada encima hasta el momento.
- **Play Once** reproduce el loop una vez desde el principio y luego se detiene. Púlsalo de nuevo mientras suena para empezarlo otra vez, para tartamudeos y frases repetidas. Mientras graba, cierra el loop y lo reproduce una vez. Una superposición mientras suena hace que el loop vuelva a repetirse.
- **Stop** detiene el loop. Mientras graba, cierra el loop y lo reproduce, como el pedal principal. Asignado a un controlador, también vuelve a reproducir un loop detenido.
- **Undo** quita del loop la última superposición, y **Redo** la recupera. La pantalla dice cuál de las dos hizo, ya que el loop puede verse igual.
- **Clear** borra el loop.
- **On** enciende y apaga Looper, como el bypass de Curve. En bypass, cierra una toma o superposición en curso, detiene el loop y lo conserva, y deja pasar lo que entra. Sus demás pedales no hacen nada hasta que vuelva a estar encendido.
- **Loop Volume:** el volumen al que suena el loop.
- **Older Layers:** cuánto de lo que ya hay conserva cada superposición, desde el 100% hacia abajo. Los valores más bajos hacen que las capas antiguas se desvanezcan.
- **Reverse** y **Half Speed:** reproducen el loop al revés, o a media velocidad, una octava más grave. Con Half Speed activado mientras grabas el primer loop, graba a media velocidad: el loop puede durar el doble, suena como lo tocaste, y al desactivar Half Speed suena el doble de rápido, una octava más agudo. Como una cinta más lenta, y como en los pedales de loop, Half Speed no conserva la afinación.

Debajo del panel:

- **Start:** si la primera grabación empieza al momento (Immediately), tras una cuenta atrás de un compás al tempo y compás del preset (After a 1-Bar Count-in), o cuando entra sonido (When Sound Starts).
- **Sync to Tempo:** redondea el primer loop a un número entero de compases según el [tempo y el compás](editor.md) del preset.
- **Fade Out on Stop:** Stop hace un fundido de salida del loop en 3 segundos. Pulsa Stop otra vez para parar al momento.
- **Save as File...:** guarda el loop como archivo WAV de 24 bits. Los loops no se guardan con los presets.
- **Load File...:** carga un archivo de audio, por ejemplo un loop que guardaste, como el loop, en lugar del que hay. También puedes soltar el archivo sobre la ventana. Si ya hay un loop, pregunta antes. El loop cargado queda detenido, listo para reproducir. De un archivo más largo solo se cargan los primeros 60 segundos.

En una ventana más pequeña, Looper conserva la pantalla y los pedales, luego las perillas, y deja fuera lo que está debajo del panel.

Un loop puede durar hasta 60 segundos, o 120 segundos grabado a media velocidad.

### Player

Reproduce archivos de audio de una lista, como pistas de acompañamiento. Solo tiene salidas, como un instrumento, así que conéctalo al nodo Audio Output junto con el resto de tu audio. Estéreo, o mono con ambos lados de la pista mezclados.

- Haz clic en Add..., o arrastra archivos a su ventana, para añadir archivos WAV, AIFF, FLAC, MP3, M4A, AAC, CAF u Ogg. Arrastra las pistas para reordenarlas.
- Usa los botones de reproducir/pausa, parar, anterior y siguiente, y haz clic en la forma de onda para moverte por la pista.
- El menú sobre la lista define qué ocurre cuando termina una pista: Stop at End, Play Next Track o Repeat Track.

La lista y la pista actual se guardan con el preset. Configura Player con Vary by Scene para que cada [escena](presets.md) tenga las suyas. Add... abre tu carpeta Música, o la carpeta elegida en la pestaña Files de Preferences.

### Loop Player

Reproduce loops de tus propias carpetas, como loops de batería y riffs, al compás del [tempo y el transporte](editor.md) del preset. Cambia el tempo de un loop sin cambiar su tono: los loops de batería se cortan en porciones y los tonales se estiran. Como Player, solo tiene salidas, así que conéctalo al nodo Audio Output junto con el resto de tu audio. Estéreo.

Para añadir loops, haz clic en **Folders** y luego en **Add Folder...**. Encuentra los archivos WAV y AIFF de la carpeta y de las carpetas que contiene, y nunca los modifica. **Rescan All** busca archivos nuevos, modificados o eliminados.

El tempo, la tonalidad y el tipo de un loop salen de los nombres de su archivo y sus carpetas, y después de la información guardada en el archivo. Lo que aún falte se deduce del sonido. Dos opciones de **Folders** añaden otras fuentes:

- **Use Logic Pro's loop analysis where it has one:** toma tempos, tonalidades y etiquetas de Logic Pro, para carpetas que también estén en su biblioteca de loops. Curve solo los lee.
- **Use the system's music analysis for tempos and keys names don't give:** comprueba los tempos y tonalidades deducidos del sonido. Es más lento y requiere macOS 27 o posterior.

Para elegir y reproducir loops:

- Busca por nombre, o usa los botones y menús para mostrar solo un tipo, tempo, tonalidad o pack (una carpeta dentro de la que añadiste). Haz clic en el título de una columna para ordenar por ella. **Loops** omite los archivos que Curve no puede identificar como loops, salvo que sus nombres o los propios archivos indiquen un tempo; **One-shots** muestra solo esos y **Loops and one-shots**, ambos.
- La segunda fila de botones muestra solo un género, que sale de los nombres del pack y las carpetas del loop. **No Genre** muestra los loops cuyos nombres no indican ninguno. Para asignar un género a todo un pack, haz clic derecho en uno de sus loops. **New Genre...**, en el mismo menú, añade uno propio, que puedes renombrar o eliminar haciendo clic derecho en él en la fila. En una ventana estrecha, desliza cualquiera de las filas hacia los lados para ver el resto.
- Haz clic en la estrella junto a un loop para añadirlo a tus favoritos. **★ Favorites** muestra solo esos.
- Haz clic en un loop para reproducirlo. Las flechas arriba y abajo eligen entonces los de encima y debajo, y los reproducen si hay un loop sonando. El botón redondo **Play**, o la barra espaciadora, reproduce o pausa el loop que se muestra a su lado, y lo reanuda desde el mismo punto. Si el transporte está en marcha, el loop vuelve a entrar a tiempo con él. El botón cuadrado para el loop y vuelve a su inicio.
- Con el transporte parado, un loop empieza al instante, al tempo del preset. Cuando el transporte arranca, el loop vuelve a empezar desde el compás 1, y cuando el transporte se para, el loop también.
- **Launch** define cuándo empieza el siguiente loop: en el siguiente compás (Bar), en el siguiente tiempo (Beat) o al instante (Immediately).
- **Slots** muestra ocho ranuras para tener loops preparados. Haz clic en una ranura vacía para guardar en ella el loop elegido, con el tono, la velocidad y la parte que hayas ajustado, o arrastra uno desde la lista. Haz clic en una ranura ocupada para reproducirla o pararla. Cada ranura tiene su propio volumen y sus propios ajustes. Haz clic derecho en una ranura para abrir su menú. Las flechas junto a las ranuras reproducen la anterior o la siguiente. Para reproducir ranuras con pads o pedales MIDI, haz clic en cada una durante [MIDI Learn](midi-control.md). **Empty** vacía todas las ranuras.

Los controles de la parte superior actúan sobre el loop que se muestra ahí, que es el que suena o el último que elegiste:

- Arrastra sobre la forma de onda para reproducir solo una parte del loop, de tiempo a tiempo. Arrastra la parte para moverla, o sus bordes para cambiar su tamaño. Haz doble clic para volver al loop entero. Para colocarla fuera de los tiempos, mantén pulsada la tecla Opción mientras arrastras, o apunta a la forma de onda y elige en **Snap** un paso más fino, u Off. Si Curve no conoce el tempo del loop, no hay tiempos a los que ajustarse: haz clic derecho en la forma de onda y elige **Set Length to Snap**.
- **Pitch** desplaza su tono hasta 12 semitonos hacia arriba o hacia abajo: haz clic en **−** o **+**, arrastra la barra o haz clic en el número para escribir otro. La barra más pequeña lo afina en cents. Haz doble clic en cualquiera de las dos para volver a 0.
- **Match Key** ajusta su tono a la canción. Elige la tonalidad de la canción, y los loops tonales pasan a esa tonalidad, moviéndose hasta seis semitonos. Un loop menor en una canción mayor pasa a la relativa menor. En un loop de batería es **Tune Kick**, que define la nota a la que se afinan los bombos. **Original** deja este loop en su propio tono, hagan lo que hagan los demás.
- **Sync** lo reproduce al tempo del preset. **½×** lo reproduce a medio tiempo, **2×** a doble tiempo y **1×** de forma normal. Si Curve no conoce el tempo del loop, pregunta cuánto dura.
- **Free** lo reproduce a cualquier velocidad, del 50 % al 200 %, sin cambiar su tono. Arrastra la barra, o haz clic en el número para escribir un tempo. Haz doble clic en ella, o clic en **1×**, para volver al tempo propio del loop.
- Si Curve ha leído mal el tempo de un loop, haz clic derecho en él en la lista y elige su duración en **Length**, o bien **Halve the Tempo** o **Double the Tempo**. Curve recuerda el cambio, y el archivo queda como estaba.

Las ranuras, sus ajustes y Launch se guardan con el preset.

### Metronome

Hace clic en cada tiempo mientras suena el transporte, al tempo del preset y en su compás, con el primer tiempo de cada compás más agudo. Como Player, solo tiene salidas, así que conéctalo al nodo Audio Output para oírlo. Conéctalo solo a algunas salidas, como las de tus monitores in-ear o tus auriculares, para mantener el clic fuera de la mezcla principal.

Su ventana muestra los tiempos del compás, con el actual iluminado, e incluye el [tempo y el transporte](editor.md), así que puedes iniciarlo y detenerlo desde ahí.

- **Volume:** el volumen del clic.
- **Clicks:** en cada tiempo mientras suena el transporte (Continuous), o solo durante el primer compás tras iniciarse (Count-in (First Bar Only)). Tras una cuenta atrás, la ventana indica Count-in complete.
- **Accent First Beat:** el primer tiempo de cada compás suena más agudo. Si está desactivado, todos los tiempos suenan igual.

El transporte empieza desde el principio del compás 1, así que el primer clic es el primer tiempo de un compás. En una ventana pequeña, Metronome solo muestra los tiempos y el transporte.
