# Herramientas y reproducción

Transport, Score Viewer y Music Remote son herramientas: no tienen audio, solo una ventana. En el editor se muestran como chips en una franja en la parte superior, en lugar de como nodos que conectar.

- Haz doble clic en un chip, o clic en su botón de ventana, para abrir su ventana. Vuelve a hacer clic en el botón para cerrarla.
- Haz clic con el botón derecho para ver las mismas opciones que en un nodo.
- Un preset tiene como máximo una de cada. Si eliges una que ya tiene, marcada en el menú, su ventana pasa al frente.
- El [panel de la barra de menús](menu-bar-panel.md) puede tener un botón para cada una, en su sección Tools. Actívalo en Preferences > Menu Bar.

## Transport

El tempo, el compás, Tap y Play/Stop del preset, junto con Mono, Dim, Mute, el volumen y el nivel de salida, en una ventana propia. Es la barra superior del editor y las secciones Tempo y de salida del [panel de la barra de menús](menu-bar-panel.md), para una disposición de directo en la que no quieres tener el editor abierto. No tiene audio. En la parte superior aparece el nombre del preset cargado. A su lado están los tiempos del compás, con el que oyes iluminado mientras suena el transporte, para que puedas seguir el tempo sin un clic. En una ventana estrecha, pone los controles de salida en una segunda fila. Arrastra una esquina de la ventana para agrandar o reducir todo, o un lado para hacerla solo más ancha o más alta.

El tempo y el compás son los del preset, y los controles de salida son los de Curve, así que son los mismos dondequiera que los cambies. Su ventana se abre con el preset y se queda donde la pongas, como las ventanas de otros plug-ins.

## Score Viewer

Muestra un PDF o una imagen de una partitura, un cifrado o una letra. No tiene audio. Haz clic en Open..., o arrastra un archivo a su ventana. Admite archivos PDF, PNG, JPEG, TIFF, GIF y HEIC.

Pasa las páginas con sus botones, deslizando en el trackpad o, mientras Curve es la app activa, con las flechas, Re Pág y Av Pág, o la barra espaciadora, que es lo que envían la mayoría de los pedales Bluetooth para pasar páginas. También puedes asignar Next Page y Previous Page a un controlador con [MIDI Learn](midi-control.md). Haz clic en Two Pages para mostrar dos páginas una junto a otra.

El archivo y la página se guardan con el preset. Configúralo con Vary by Scene para que cada [escena](presets.md) tenga su propia página. Cuando las ventanas de plug-ins del preset están [bloqueadas](editor.md), solo muestra la partitura. Open... empieza en tu carpeta Documentos, o en la carpeta elegida en la pestaña Files de Preferences.

## Music Remote

Controla la app Música o Spotify, para que puedas tocar sobre una canción sin salir de Curve. No tiene audio propio. Para escuchar la app a través de tus plug-ins, usa [loopback](loopback.md).

Su ventana muestra lo que se está reproduciendo, con su portada, y permite reproducirlo y pausarlo, ir a la pista siguiente o anterior y moverse por la canción.

El deslizador que hay después de los controles ajusta el volumen en Música o Spotify, que es el volumen propio de la app, no el de tu Mac. Asigna Volume a una perilla o a un pedal de expresión con [MIDI Learn](midi-control.md) para cambiarlo mientras tocas. Un cambio hecho en la propia app aparece la próxima vez que Music Remote pregunte a la app qué está sonando, lo que puede tardar hasta 15 segundos. Una ventana pequeña omite el deslizador cuando no hay sitio para él.

- **Música:** busca en tu biblioteca en la pestaña Library, o reproduce una de tus listas. Search Apple Music abre la búsqueda en la app Música, para canciones que no están en tu biblioteca.
- **Spotify:** Curve no puede buscar en Spotify. En Spotify, selecciona Compartir > Copiar enlace en una canción, un álbum o una lista, pega el enlace en Music Remote y pulsa Retorno.

En una ventana más pequeña, lo que se está reproduciendo y los controles comparten una fila, con la biblioteca todavía debajo. Aún más pequeña, hasta unos 200 puntos de alto, las pestañas y la búsqueda comparten una fila, junto a una imagen más pequeña, con una lista corta de resultados. Una ventana ancha y baja, como una franja en la parte inferior de una disposición de directo, pone la biblioteca junto a lo que se está reproduciendo. Solo una ventana muy baja y estrecha muestra únicamente lo que se está reproduciendo.

La primera vez, macOS pregunta si Curve puede controlar Música o Spotify. Permítelo; de lo contrario, Music Remote no puede funcionar.

## Audio Recorder

Graba lo que conectes a él. Multicanal. Haz clic en el botón de grabación para empezar y parar. La ventana muestra el tiempo y una forma de onda en desplazamiento mientras graba.

- **Name:** cómo se llaman las grabaciones. Con un nombre, como Verse, se numeran Verse 1, Verse 2, etc. Sin nombre, se llaman Curve Recording seguido de la fecha y la hora.
- **Format:** WAV 16-bit, WAV 24-bit, WAV 32-bit Float, FLAC 16-bit, FLAC 24-bit o AIFF 24-bit. FLAC no tiene pérdidas y ocupa aproximadamente la mitad que WAV. Los formatos de 16 y 24 bits llevan dither, así que los sonidos más débiles se funden en un siseo tenue y constante en lugar de sonar granulosos, y el silencio sigue siendo silencio total.
- **Normalize:** guarda cada grabación con su pico más alto a −1 dBFS, subiendo o bajando su nivel. Curve graba primero en un archivo oculto y, cuando se detiene, guarda la grabación en el formato elegido, mientras la ventana muestra Normalizing. Una grabación en silencio no se sube. Si una grabación no se puede normalizar, por ejemplo porque el disco está lleno, se conserva tal como se grabó, como archivo WAV 32-bit Float con (not normalized) en el nombre, y la ventana muestra Not normalized. Lo mismo ocurre, la próxima vez que se abre Curve, con una grabación que estaba grabando o normalizando cuando se cerró inesperadamente.
- **Pre-roll:** Off, o los 10, 30 o 60 segundos anteriores a Record. Curve conserva entonces el último minuto de lo que oye, así que si tocas algo que te gusta antes de pulsar Record, la grabación lo incluye igualmente.
- **Start on sound, stop after:** graba por sí solo, empezando cuando comienza el sonido, incluido el pre-roll, y parando tras el tiempo de silencio elegido, de 2 a 60 segundos.

La última grabación aparece en la parte inferior. Haz doble clic en ella para abrirla, arrástrala a otra app, o haz clic con el botón derecho para abrirla, mostrarla en el Finder, renombrarla o moverla a la Papelera. Haz clic en Show in Finder para verla en la carpeta de grabaciones.

Las grabaciones se guardan en tu Escritorio, o en la carpeta elegida en la pestaña Files de Preferences. Si una grabación no se puede escribir, por ejemplo porque el disco está lleno, se detiene e indica Recording failed, con el motivo al situar el puntero encima. Si una no puede empezar, por ejemplo porque su carpeta ya no existe, lo indica, y Start on sound espera hasta que lo desactives y vuelvas a activarlo.

## Player

Reproduce archivos de audio de una lista, como pistas de acompañamiento. Solo tiene salidas, como un instrumento, así que conéctalo al nodo Audio Output junto con el resto de tu audio. Estéreo, o mono con ambos lados de la pista mezclados.

- Haz clic en Add..., o arrastra archivos a su ventana, para añadir archivos WAV, AIFF, FLAC, MP3, M4A, AAC, CAF u Ogg. Arrastra las pistas para reordenarlas.
- Usa los botones de reproducir/pausa, parar, anterior y siguiente, y haz clic en la forma de onda para moverte por la pista.
- El menú sobre la lista define qué ocurre cuando termina una pista: Stop at End, Play Next Track o Repeat Track.

La lista y la pista actual se guardan con el preset. Configura Player con Vary by Scene para que cada [escena](presets.md) tenga las suyas. Add... abre tu carpeta Música, o la carpeta elegida en la pestaña Files de Preferences.

## Metronome

Hace clic en cada tiempo mientras suena el transporte, al tempo del preset y en su compás, con el primer tiempo de cada compás más agudo. Como Player, solo tiene salidas, así que conéctalo al nodo Audio Output para oírlo. Conéctalo solo a algunas salidas, como las de tus monitores in-ear o tus auriculares, para mantener el clic fuera de la mezcla principal.

Su ventana muestra los tiempos del compás, con el actual iluminado, e incluye el [tempo y el transporte](editor.md), así que puedes iniciarlo y detenerlo desde ahí.

- **Volume:** el volumen del clic.
- **Clicks:** en cada tiempo mientras suena el transporte (Continuous), o solo durante el primer compás tras iniciarse (Count-in (First Bar Only)). Tras una cuenta atrás, la ventana indica Count-in complete.
- **Accent First Beat:** el primer tiempo de cada compás suena más agudo. Si está desactivado, todos los tiempos suenan igual.

El transporte empieza desde el principio del compás 1, así que el primer clic es el primer tiempo de un compás. En una ventana pequeña, Metronome solo muestra los tiempos y el transporte. Los tiempos se siguen iluminando a compás aunque esté silenciado o en bypass, así que puedes quitar el clic y seguir viéndolos.
