# Curve Plugins

Curve incluye estos plug-ins. Para añadir un plug-in a un preset, haz clic con el botón derecho en el fondo del editor y selecciona Curve Plugins. Ahí aparecen agrupados con los mismos encabezados que abajo, con las herramientas primero.

Sitúa el puntero sobre un control en una de sus ventanas para ver qué hace, esté o no abierto el editor.

Si haces más pequeña la ventana de Meter, Tuner, Audio Recorder, Looper, Player, Metronome o Music Remote, por ejemplo para que encaje en una disposición para directo, conserva los controles que usas al tocar y va dejando fuera opciones a medida que se reduce. Hazla más grande para recuperarlas.


Las ventanas de Gain, Compressor, Clipper, Pan, Stereo Utility, Delay, Headphone Crossfeed y los efectos (BBD Modulation, Phaser, Reverb, Saturation y Tremolo) pueden tener cualquier tamaño, y sus controles crecen o se encogen para ajustarse. Las que tienen pedal de pie, si las haces lo bastante pequeñas, solo muestran el pedal, bajo el nombre del plug-in, por ejemplo para activarlo desde una disposición para directo.
## Herramientas (Tools)

Las herramientas no tienen audio, solo una ventana: Transport, Score Viewer y Music Remote. Aparecen primero en Curve Plugins, y en el editor se muestran como chips en una franja en la parte superior, fuera del flujo de la señal, en lugar de como nodos que se conectan. Haz doble clic en un chip, o en su botón de ventana, para abrir su ventana, y vuelve a hacer clic en el botón para cerrarla. Haz clic con el botón derecho para ver las mismas opciones que en un nodo. Un preset tiene como mucho una de cada: si eliges una que ya tiene, marcada en el menú, su ventana pasa al frente. El [panel de la barra de menús](menu-bar-panel.md) puede tener un botón para cada una en su sección Tools, que está desactivada hasta que la actives en Preferences > Menu Bar.

### Transport

El tempo, el compás, Tap y Play/Stop del preset, junto con Mono, Dim, Mute, el volumen y el nivel de salida, en una ventana propia. Es la barra superior del editor y las secciones Tempo y de salida del [panel de la barra de menús](menu-bar-panel.md), para una disposición de directo en la que no quieres tener el editor abierto. No tiene audio. En una ventana estrecha, pone los controles de salida en una segunda fila, y en una estrecha y alta usa cuatro filas. Sus controles crecen para llenar una ventana más alta.

El tempo y el compás son los del preset, y los controles de salida son los de Curve, así que son los mismos dondequiera que los cambies. Su ventana se abre con el preset y se queda donde la pongas, como las ventanas de otros plug-ins.

### Score Viewer

Muestra un PDF o una imagen de una partitura, un cifrado o una letra. No tiene audio. Haz clic en Open..., o arrastra un archivo a su ventana. Admite archivos PDF, PNG, JPEG, TIFF, GIF y HEIC.

Pasa las páginas con sus botones, deslizando en el trackpad o, mientras Curve es la app activa, con las flechas, Re Pág y Av Pág, o la barra espaciadora, que es lo que envían la mayoría de los pedales Bluetooth para pasar páginas. También puedes asignar Next Page y Previous Page a un controlador con [MIDI Learn](midi-control.md). Haz clic en Two Pages para mostrar dos páginas una junto a otra.

El archivo y la página se guardan con el preset. Configúralo con Vary by Scene para que cada [escena](presets.md) tenga su propia página. Cuando las ventanas de plug-ins del preset están [bloqueadas](editor.md) con las barras de título ocultas, solo muestra la partitura. Open... empieza en tu carpeta Documentos, o en la carpeta elegida en la pestaña Files de Preferences.

### Music Remote

Controla la app Música o Spotify, para que puedas tocar sobre una canción sin salir de Curve. No tiene audio propio. Para escuchar la app a través de tus plug-ins, usa [loopback](loopback.md).

Su ventana muestra lo que se está reproduciendo, con su portada, y permite reproducirlo y pausarlo, ir a la pista siguiente o anterior y moverse por la canción.

- **Música:** busca en tu biblioteca en la pestaña Library, o reproduce una de tus listas. Search Apple Music abre la búsqueda en la app Música, para canciones que no están en tu biblioteca.
- **Spotify:** Curve no puede buscar en Spotify. En Spotify, selecciona Compartir > Copiar enlace en una canción, un álbum o una lista, pega el enlace en Music Remote y pulsa Retorno.

En una ventana más pequeña, lo que se está reproduciendo y los controles comparten una fila, con la biblioteca todavía debajo. Aún más pequeña, hasta unos 200 puntos de alto, las pestañas y la búsqueda comparten una fila, junto a una imagen más pequeña, con una lista corta de resultados. Una ventana ancha y baja, como una franja en la parte inferior de una disposición de directo, pone la biblioteca junto a lo que se está reproduciendo. Solo una ventana muy baja y estrecha muestra únicamente lo que se está reproduciendo.

La primera vez, macOS pregunta si Curve puede controlar Música o Spotify. Permítelo; de lo contrario, Music Remote no puede funcionar.

## EQ

- **Parametric EQ:** un acceso directo al EQ paramétrico multibanda AUNBandEQ de Apple, muy usado para calibración. Multicanal. El mismo menú puede [importar un perfil de auriculares o un archivo de EQ](eq-and-autoeq.md).

## Auriculares (Headphones)

- **Headphone Crossfeed:** crossfeed para una imagen estéreo más natural con auriculares, con cantidad ajustable. El pedal de pie de la ventana lo activa y desactiva, para comparar, y hace lo mismo que el botón de bypass del propio nodo. Estéreo.
- **Headphone Speaker Emulation:** emula monitores de estudio de campo medio en auriculares, incluido el crossfeed. Estéreo.

## Nivel (Level)

- **Gain:** ajuste de volumen de -96 dB a +24 dB, con un interruptor de silencio. Multicanal. 0 dB está en el centro del potenciómetro. Para más ganancia, añade un segundo nodo Gain.
- **Compressor:** dos pedales compresores clásicos, un amplificador nivelador y un limitador (Limiter). Elija uno con los botones de arriba; al cambiar, se hace un fundido cruzado de uno a otro. El medidor de abajo muestra cuánto se está bajando la ganancia o, con **Output** seleccionado a su lado, el nivel de salida, como lo muestra el Meter: RMS, pico real y una línea en el pico real retenido.
  - **OTA** está modelado según un pedal compresor de los años 70 al estilo del Dyna Comp, construido en torno a un chip OTA (amplificador operacional de transconductancia): un sustain aplastado y parejo, con un clic en el ataque de cada nota, porque la ganancia baja un instante después de que empieza la nota. **Sensitivity** ajusta cuánto suben las notas suaves, de unos 13 a 39 dB. **Output** ajusta el nivel. Después de cada nota, la ganancia tarda uno o dos segundos en volver a subir.
  - **VCA** está modelado según un pedal compresor de los años 80 al estilo del CS-3, construido en torno a un chip VCA (amplificador controlado por tensión): más suave, con mucho sustain. **Sustain** ajusta cuánto suben las notas suaves, de unos 7 a 46 dB. **Attack** ajusta lo rápido que vuelve a subir la ganancia entre notas, de alrededor de un segundo a una décima de segundo: más alto deja pasar más del ataque de cada nota, y al máximo las notas graves ganan algo de aspereza porque la ganancia sigue cada ciclo. **Tone** recorta o realza los agudos hasta 10 dB. **Level** ajusta el nivel de salida.
  - **Optical** está modelado según un amplificador nivelador de estado sólido al estilo del LA-3A, cuya ganancia la fija una célula óptica, un panel luminoso que ilumina una fotorresistencia: suave y uniforme, para voces, bajo y mezclas. **Peak Reduction** ajusta cuánto comprime, y **Gain** el nivel después. Con **Limit** desactivado, la relación es de unos 2,5:1; activado, de unos 4:1 en compresión profunda. Responde en alrededor de un milisegundo, se recupera a la mitad en unos 60 ms y luego lentamente, en unos segundos, o hasta 15 tras una compresión larga e intensa, como la célula.
  - **Limiter** es un limitador limpio con anticipación (lookahead): su salida no supera **Ceiling**, de -12 a 0 dBTP, medido como pico real (true peak), igual que lo mide el Meter. **Input** ajusta la ganancia de entrada, de -12 a +24 dB: más alto limita más y suena más fuerte. **Release** ajusta lo rápido que se recupera la ganancia tras picos breves, de 10 ms a 1 segundo. Tras una limitación larga se recupera hasta 5 veces más despacio, para que el material sostenido no bombee.
  - OTA y VCA tienen **Drive**, de -24 a +12 dB, que ajusta con qué fuerza la señal ataca el pedal. Mantienen el nivel de salida más o menos igual, pero más Drive comprime antes y añade más de la aspereza del circuito.
  - **Link**, activado por defecto, da a todos los canales un mismo detector, así que bajan juntos y la imagen estéreo se mantiene. Desactívelo para comprimir cada canal por separado. **Reset** devuelve los controles del modelo a sus valores por defecto; haga doble clic en una perilla para restablecer solo esa. Con **Output**, **Level** o **Gain** al 50 %, la salida se mantiene por debajo de -1 dBFS ajuste lo que ajuste, incluso en los ataques más fuertes. Los valores por defecto quitan unos 10 dB a una interpretación con picos en torno a -12 dBFS; para tocar más suave, en torno a -24 dBFS, suba Sensitivity, Sustain o Peak Reduction a un 75 % aproximadamente. En Optical, más Peak Reduction también baja el nivel, como en el original: recupérelo con Gain, que redondea en lugar de pasar de la escala completa. Los valores por defecto del Limiter dejan esa interpretación intacta y solo atrapan los picos. El pedal de pie de la ventana hace lo mismo que el botón de bypass del propio nodo, y su luz está encendida mientras el efecto lo está.
  - 2 ms de latencia (96 muestras a 48 kHz), la misma para todos los modelos, porque el Limiter mira hacia adelante. Curve la compensa, y Bypass mantiene el mismo retardo, así que cambiar de modelo o activar el bypass no desplaza el tiempo. Multicanal.
- **Clipper:** recorta cada canal de forma dura en un techo de -50 a 0 dBFS, como protección frente a realces de EQ, con un indicador de clipping. Solo aporta protección cuando el techo está por debajo de 0 dBFS. El pedal de pie de la ventana hace lo mismo que el botón de bypass del propio nodo. Sin latencia. Multicanal.
- **Meter:** muestra una de cuatro vistas de lo que conectes a él. Levels muestra RMS, promediado en unos 300 ms (una senoidal marca 3 dB por debajo de su pico), true peak en dBTP y correlación estéreo, donde +1 es mono y -1 es fuera de fase. VU muestra medidores de aguja con un tiempo de subida de 300 ms, y puedes elegir el nivel que marca 0 VU: -20, -18, -14 o -10 dBFS. Loudness muestra LUFS momentáneo, a corto plazo e integrado (ITU-R BS.1770 / EBU R128), con el historial del último minuto. Spectrum muestra la potencia combinada de ambos canales, y L/R los superpone por separado. Clip se ilumina cuando una muestra supera 0 dBFS y sigue iluminado hasta que haces clic. Mide mientras su ventana está abierta o mientras el [panel de la barra de menús](menu-bar-panel.md) lo muestra, y la sonoridad integrada se reinicia cada vez que se abre la ventana. Por defecto no tiene salidas, así que conéctalo como derivación desde cualquier pin. Para ponerlo en línea, añade salidas con Configure Audio I/O; el audio pasa entonces sin cambios. Sin latencia. Mono o estéreo.

## Estéreo (Stereo)

- **Pan:** coloca una entrada mono en la salida estéreo, con una ley de panorama de 0, -3, -4,5 o -6 dB en el centro. Con una entrada estéreo, configurada con Configure Audio I/O, funciona como control de balance.
- **Stereo Utility:** intercambia izquierda y derecha, suma mono, solo izquierda o solo derecha, y anchura estéreo de 0 a 200%. Estéreo.
- **Mid/Side Encoder:** convierte izquierda y derecha en Mid en el primer pin y Side en el segundo. Estéreo.
- **Mid/Side Decoder:** convierte Mid y Side de nuevo en izquierda y derecha. Pon un codificador y un decodificador alrededor del procesamiento independiente de los dos pines. El recorrido de ida y vuelta es exacto al bit. Estéreo.

## Tiempo y fase (Time and Phase)

- **Delay:** retardo en muestras enteras de hasta 2 segundos, mostrado en muestras, milisegundos o centímetros, para alinear altavoces o sincronizar audio con vídeo. Cambiarlo durante la reproducción puede provocar un breve clic. Multicanal.
- **Invert Phase:** invierte la polaridad de cada canal. Multicanal.

## Afinación (Tuning)

- **Tuner:** un afinador para guitarra, bajo y otros instrumentos, desde una pastilla o un micrófono. Nombra la nota que oye, de A0 a C8, y muestra cuánto se desvía en cents, centésimas de semitono. La lectura se pone verde dentro de 1 cent. Lee la fundamental de la cuerda, como otros afinadores, y mantiene la última nota durante 3 segundos después de que deja de sonar. Mide mientras su ventana está abierta o mientras el [panel de la barra de menús](menu-bar-panel.md) lo muestra, y no usa CPU en otro caso.
  - La aguja encuentra la nota y muestra aproximadamente cuánto se desvía. Una marca queda un momento donde empezó el ataque, ya que una cuerda suena alta al pulsarla y luego se asienta. El anillo alrededor de la aguja es un estroboscopio, para el último cent: se queda quieto cuando la cuerda está afinada, y gira a la izquierda si está baja y a la derecha si está alta, más rápido cuanto más se desvía.
  - El menú de arriba a la izquierda elige qué afinar. **Chromatic**, la opción predeterminada, lee la nota más cercana. Si eliges un instrumento, el Tuner lee la más cercana de sus cuerdas y las muestra abajo. Entre los instrumentos hay afinaciones de guitarra, guitarra de 7 cuerdas, bajo de 4, 5 y 6 cuerdas, ukelele, violín, viola, violonchelo y mandolina. **Custom Strings...** acepta tu propia afinación, por ejemplo `D2 A2 D3 G3 A3 D4`, con una desviación en cents si quieres, como `G3-2`. Haz clic en una cuerda para medir solo contra ella, si está tan desafinada que no se reconoce como la correcta. Haz clic de nuevo para volver.
  - Cada cuerda se marca en verde o naranja a medida que la afinas. Una marca desaparece tras 2 minutos sin tocar esa cuerda, porque para entonces puede haberse desafinado. **Clear String Marks** en el menú **...** las borra todas a la vez, para empezar de nuevo.
  - El menú de al lado fija la referencia, la altura de A4, de 415 a 466 Hz. **Learn from a Note** la toma de una nota que tocas, para afinar con un piano u otro instrumento. Toca cualquier nota y déjala sonar.
  - **Check Intonation** en el menú **...** comprueba la entonación de una cuerda de guitarra. Toca una cuerda al aire y luego pisa la misma cuerda en el traste 12. Muestra cuánto se aleja la nota pisada de una octava por encima de la cuerda al aire, y hacia dónde mover la selleta. Después de moverla, vuelve a pisar la cuerda para medir de nuevo, o toca otra cuerda al aire para comprobar esa. **Start Over** borra la comprobación y **Done** vuelve al afinador.
  - El menú **...** tiene también los demás ajustes. **Temperament** ofrece Equal, la opción predeterminada, y temperamentos históricos como Just, Quarter-Comma Meantone, Werckmeister III, Vallotti y Pythagorean. **Temperament's Key** fija la tonalidad en la que se centran. **Capo or Tune Down** desplaza las cuerdas hasta 12 semitonos, para una cejilla o para afinar más bajo. **Listen To** elige qué canal de entrada leer cuando el Tuner tiene más de uno. **Show Window When Muted** abre la ventana cuando el pedal silencia, y la vuelve a cerrar al quitar el silencio.
  - El pedal silencia la salida mientras afinas, como el de un afinador de pedal. Asígnalo a un pedal MIDI para afinar entre canciones. Haz clic en **Tone** para oír la nota a la que afinas, o la cuerda que has elegido, y afinar de oído. Suena más o menos al nivel al que has estado tocando, nunca por encima de -21 dBFS, y se detiene al cerrar la ventana.
  - Si haces la ventana pequeña, muestra solo la nota y una barra, para una disposición de escenario. El panel muestra la nota y un punto que indica cuánto se desvía. Haz clic en la flecha que tiene al lado para ver una aguja y las cuerdas. Su interruptor es el pedal.
  - Sin latencia: el audio pasa sin cambios salvo cuando está silenciado. Mono de entrada y salida de forma predeterminada. Añade canales con Configure Audio I/O para leer una entrada estéreo, o quita la salida para usarlo como derivación, como el Meter.

## Efectos (Effects)

- **BBD Modulation:** un flanger, un chorus estéreo, un delay analógico y un vibrato, cada uno modelado a partir del circuito de un pedal BBD (bucket-brigade delay) clásico de los años 80. Elige uno con los botones de arriba.
  - **Flanger** tiene los cuatro controles del pedal. **Manual** ajusta el retardo, de 6,4 ms hasta 0,5 ms. **Depth** ajusta cuánto lo barre el LFO; al 100 %, Manual no tiene efecto, como en el pedal. **Rate** ajusta la velocidad del LFO, desde un barrido cada 14 segundos hasta 12 por segundo, y el barrido se estrecha a velocidades altas. **Res** (resonancia) añade realimentación para un sonido metálico y resonante. Cerca del máximo puede oscilar por sí sola con retardos cortos, así que bájala si silba.
  - **Chorus** tiene **Rate**, desde un barrido cada 3 segundos hasta casi 4 por segundo, y **Depth**, cuánto barre el LFO el retardo alrededor de 5 ms. **Mode** ajusta lo que dan las dos salidas del pedal, a izquierda y derecha: en **I**, señal seca más chorus a la izquierda y seca menos chorus a la derecha, para un chorus estéreo amplio que en mono sigue siendo un chorus normal; en **II**, solo el chorus a la izquierda, para vibrato, y la señal seca a la derecha. Los canales impares reciben la salida izquierda y los pares la derecha. **Width**, un añadido de Curve, ajusta cuánto se separan la izquierda y la derecha: al 100 %, el valor predeterminado, son las dos salidas del pedal; bájalo para acercar la derecha a la salida izquierda, y al 0 % ambos lados reciben la salida izquierda, como suena el pedal en un solo amplificador.
  - **Analog Delay** tiene **Repeat Rate**, el retardo de 300 ms hasta 20 ms, con la mayor parte del cambio cerca del máximo del control, como en el pedal; **Echo**, el nivel de los ecos; e **Intensity**, cuántas repeticiones hay. Cada repetición es más oscura que la anterior. A partir de un 90 % aproximadamente, los ecos se acumulan y se desbocan por sí solos, así que baja Intensity si se dispara. Como en el pedal, un compansor mantiene bajo el siseo del chip de retardo: solo lo oyes debajo de los ecos. Con retardos largos, el chip también añade un leve chisporroteo metálico por encima de los ecos, que el altavoz de un amplificador de guitarra normalmente ocultaría. **Smooth** lo elimina. El pedal no lo tiene, así que está desactivado por defecto.
  - **Vibrato** da solo la señal procesada: la afinación de todo el sonido oscila. **Rate** ajusta la velocidad, de 2 a 14 oscilaciones por segundo, y la oscilación se estrecha a velocidades altas, como en el pedal. **Depth** ajusta cuánto oscila la afinación; cerca del máximo se vuelve muy profunda. **Rise Time** ajusta cuánto tarda el vibrato en llegar a su plenitud cada vez que se activa el efecto, desde al instante hasta unos 3 segundos, como en el pedal.
  - Los cuatro tienen **Drive**, que ajusta con qué fuerza la señal excita el circuito, para más o menos saturación, sin cambiar el nivel de salida. Más alto comprime y colorea más el sonido, como una guitarra con mucha señal en el pedal; en el chorus se nota más que en el flanger. **Noise** ajusta el siseo del chip de retardo, desde desactivado, por defecto, hasta 0 dB, el nivel del propio pedal. El pedal de pie de la ventana hace lo mismo que el botón de bypass del propio nodo, y su luz está encendida mientras el efecto lo está.
  - Sin latencia. Multicanal, con un solo LFO o reloj para todos los canales, para que la imagen estéreo no se mueva.
- **Phaser:** tres phasers, cada uno modelado sobre el circuito de un pedal phaser clásico de los años setenta. Elija uno con los botones de arriba. Un phaser mezcla el sonido con una copia que pasa por una cadena de etapas pasatodo, lo que abre muescas en el espectro, y un LFO las desplaza arriba y abajo.
  - **JFET** tiene cuatro etapas, barridas por transistores, para un barrido suave y vocal con dos muescas. **Speed** ajusta el LFO, desde un barrido cada 7 segundos hasta 8 por segundo, y el barrido se estrecha a velocidades altas, como en el pedal. **Feedback** realimenta la última etapa a la segunda, como en la versión posterior del pedal, para un barrido más fuerte y marcado.
  - **Optical** tiene diez etapas, seis de ellas barridas por resistencias dependientes de la luz, para cinco muescas y un sonido rico y líquido. El barrido sube rápido y baja despacio, porque las resistencias tardan en recuperarse de la luz. **Speed** ajusta el LFO, desde un barrido cada 10 segundos hasta 10 por segundo. **Intensity** funciona como el selector del pedal: **1** un barrido estrecho, **2** uno amplio, **3** y **4** lo mismo con realimentación.
  - **OTA** tiene cuatro etapas construidas con amplificadores de transconductancia, que añaden algo de aspereza a las señales fuertes. **Rate** ajusta el LFO, desde un barrido cada 11 segundos hasta 16 por segundo. **Color** realimenta la salida a la entrada, para un barrido profundo y resonante, al borde del silbido. Como en el pedal, también ensancha el barrido y hace el LFO un tercio más lento.
  - Los tres tienen **Drive**, que ajusta cuánto excita la señal al circuito sin cambiar el nivel de salida. Más alto saca la aspereza de los transistores y amplificadores, sobre todo en JFET. El pedal de pie de la ventana hace lo mismo que el botón de bypass del propio nodo, y su luz está encendida mientras el efecto lo está. Como en los pedales, el efecto suena más fuerte que la señal seca, hasta 6 dB en los picos entre muescas.
  - Sin latencia. Multicanal, con un solo LFO para todos los canales para que la imagen estéreo no se mueva.
- **Reverb:** una reverberación estéreo suave para el día a día, desde una sala pequeña hasta un gran auditorio, ajustada para sintetizadores y otros sonidos sostenidos. Su salida es estéreo, con una entrada mono o estéreo, así que un sintetizador mono también tiene reverberación estéreo.
  - **Mix** ajusta cuánta reverberación oyes, desde seco hasta solo reverberación. Cuando el Reverb está en una rama propia, mezclada de nuevo junto al sonido seco, ponlo al 100 %.
  - **Pre-delay** deja un hueco de hasta 250 ms antes de que empiece la reverberación, lo que mantiene claro el ataque de cada nota. **Size** ajusta el tamaño del espacio, y **Decay**, cuánto tarda la reverberación en desvanecerse, de 0,2 a 30 segundos (el tiempo que tarda en caer 60 dB).
  - **Modulation** añade un movimiento lento a la cola, que suaviza el sonido metálico. Bájalo si las notas sostenidas oscilan de afinación.
  - **Low Cut** y **High Cut** filtran lo que entra en la reverberación. **Low Decay** y **High Decay** ajustan cuánto suenan los graves, por debajo de unos 200 Hz, y los agudos, por encima de unos 4 kHz, como proporción de Decay. Un Low Decay más bajo evita que el bajo y los pads se vuelvan turbios, y un High Decay más bajo da una cola más oscura y suave. **Width** estrecha la reverberación desde estéreo completo hasta mono.
  - **Freeze** mantiene la reverberación tal como está mientras esté activado, y no deja entrar nada nuevo, para un drone o un pad bajo lo que tocas. El pedal de pie de la ventana hace lo mismo que el botón de bypass del propio nodo, y su luz está encendida mientras el efecto lo está. Al volver a activarlo, el Reverb empieza sin cola.
  - Sin latencia. Usa muy poca CPU, y casi nada mientras no hay sonido.
- **Saturation:** saturación de cinta (Tape), transformador (Transformer) y válvula (Tube). Elija una con los botones de arriba. La cinta sigue el modelo de cinta analógica de Jatin Chowdhury, y la válvula Airwindows Tube2 de Chris Johnson.
  - **Tape** modela la histéresis magnética de la cinta, que redondea y comprime los picos con armónicos sobre todo impares, y después el cabezal de reproducción. **Saturation** baja el nivel al que satura la cinta, de modo que comprime antes. **Bias** ajusta la polarización de la cinta: más alto suena más limpio; más bajo ensancha la histéresis para un sonido más áspero, y por debajo de un 25 % los sonidos suaves desaparecen, como en una cinta con poca polarización. **Speed** ajusta la velocidad de la cinta, 7,5, 15 o 30 pulgadas por segundo: más lenta pierde más agudos y baja el head bump, un leve realce de graves de unos 3 dB (38, 76 o 152 Hz).
  - **Transformer** modela el núcleo de un transformador, que satura primero en los graves, y más cuanto más graves son, con armónicos impares que engordan el bajo mientras los medios y agudos siguen limpios. **Core Size** ajusta cuándo satura el núcleo: uno pequeño satura antes y más arriba, y adelgaza un poco los graves profundos, como los transformadores pequeños; uno grande sigue limpio hasta que se le exige mucho.
  - **Tube** es una etapa de preamplificador de válvulas, con armónicos pares para un sonido cálido y denso. **Character** ajusta cuándo y con qué suavidad satura: más alto satura antes y añade más armónicos pares. Muy exigida, redondea con suavidad en lugar de recortar.
  - Los tres tienen **Drive**, de −24 a +24 dB, que ajusta con qué fuerza la señal ataca el modelo. El nivel se iguala: una señal a −12 dBFS sale al mismo nivel con cualquier Drive, así que las partes fuertes se comprimen y las suaves suben. El pedal de pie de la ventana hace lo mismo que el botón de bypass del propio nodo, y su luz está encendida mientras el efecto lo está.
  - 4 muestras de latencia, iguales para todos los modelos: funcionan a 8 veces la frecuencia de muestreo, para que la distorsión no se repliegue como tonos inarmónicos. Curve la compensa, y Bypass mantiene el mismo retardo para que el tiempo no se desplace. Multicanal, cada canal se satura por separado. Tape es el que más CPU usa de los tres.
- **Tremolo:** tres trémolos, cada uno modelado sobre el circuito de un trémolo clásico: un pedal de los años noventa y dos amplificadores de los sesenta. Elija uno con los botones de arriba. Un trémolo sube y baja el nivel con un LFO.
  - **VCA** es el pedal, desde un latido suave hasta un corte seco. **Rate** ajusta el LFO, desde aproximadamente una vez por segundo hasta 13 veces por segundo. **Wave** ajusta su forma: abajo del todo, un triángulo, para un latido suave y regular; al subirlo, el triángulo se recorta hacia una onda cuadrada, que mantiene el nivel arriba la mayor parte de cada ciclo y corta un hueco breve en el sonido, como en el pedal. **Depth** ajusta cuánto baja el nivel: con 0 % no hay trémolo, con 100 % las bajadas llegan casi al silencio. Como en el pedal, el bajo más grave, por debajo de unos 85 Hz, queda algo más ligero con el efecto activado.
  - **Optical** es el trémolo de un amplificador de mediados de los sesenta: una lámpara de neón destella una vez por ciclo sobre una resistencia dependiente de la luz, que baja el nivel. El nivel cae rápido con cada destello y vuelve más despacio mientras la resistencia se recupera, para un latido profundo y pulsante. **Speed** ajusta el LFO, desde unas 4 hasta 12 veces por segundo. A velocidades altas la resistencia no llega a recuperarse del todo entre destellos, así que el trémolo se vuelve menos profundo, como en el amplificador. **Intensity** ajusta cuánto baja el nivel.
  - **Harmonic** es el trémolo armónico de un amplificador de principios de los sesenta: divide el sonido en graves y agudos, y sube unos mientras baja los otros, para un movimiento más suave y envolvente en lugar de un latido. **Speed** ajusta el LFO, desde unas 3 hasta 9 veces por segundo; la oscilación se estrecha a velocidades altas, como en el amplificador. **Intensity** ajusta cuánto suben y bajan las bandas; la mayor parte del cambio está en el último cuarto del mando. **Drive** ajusta cuánto excita la señal a la válvula, de −24 a +6 dB, sin cambiar el nivel: más alto añade calidez y compresión, y estrecha la oscilación. Como en el amplificador, los medios donde se cruzan las bandas, hacia 400 Hz, suenan más bajos que los graves y los agudos, incluso con Intensity a 0.
  - En los tres, el nivel nunca supera el de la señal seca, salvo las bandas de Harmonic en lo más alto de su oscilación.
  - **Sync**, un añadido de Curve, toma la velocidad del tempo del preset: la velocidad pasa a ser una figura, desde una redonda hasta una fusa, con figuras con puntillo y tresillos. Mientras el transporte está en marcha, el LFO sigue el pulso: en cada tiempo de la figura, el nivel de VCA y Optical está arriba del todo, y los agudos de Harmonic suenan más fuertes. Los osciladores de los amplificadores van libres, como en los amplificadores, así que Sync ajusta su velocidad y los lleva suavemente al pulso: si arrancan en el pulso, van a tempo desde el principio; si no, se asientan en pocos segundos. Una figura más rápida o más lenta de lo que da el circuito se queda en su velocidad máxima o mínima, y el indicador bajo los controles lo dice; entonces el LFO va libre.
  - El indicador bajo los controles muestra la velocidad actual del LFO. El pedal de pie de la ventana hace lo mismo que el botón de bypass del propio nodo, y su luz está encendida mientras el efecto lo está. Al activarlo, o al cambiar de modelo, el LFO empieza de nuevo, en lo alto de su ciclo.
  - Sin latencia. Multicanal, con un solo LFO para todos los canales para que la imagen estéreo no se mueva. Harmonic es el que más CPU usa de los tres.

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

Hace loops con lo que entra, como un pedal de loop. Estéreo. Asigna sus botones a pedales con [MIDI Learn](midi-control.md) para usarlo sin manos.

- **El botón principal** graba, cierra el loop y lo reproduce, superpone grabaciones sobre él y lo vuelve a reproducir, por turnos. Muestra lo que hará a continuación.
- **Stop** detiene el loop. Asignado a un controlador, también vuelve a reproducir un loop detenido. **Undo** deshace la última superposición, y Redo la recupera. **Clear** borra el loop.
- **Start:** si la primera grabación empieza al momento (Immediately), tras una cuenta atrás de un compás al tempo y compás del preset (After a 1-Bar Count-in), o cuando entra sonido (When Sound Starts).
- **Sync to Tempo:** redondea el primer loop a un número entero de compases según el [tempo y el compás](editor.md) del preset.
- **Loop Volume:** el volumen al que suena el loop.
- **Older Layers:** cuánto de lo que ya hay conserva cada superposición, desde el 100% hacia abajo. Los valores más bajos hacen que las capas antiguas se desvanezcan.
- **Reverse** y **Half Speed:** reproducen el loop al revés, o a media velocidad, una octava más grave.
- **Fade Out on Stop:** Stop hace un fundido de salida del loop en 3 segundos. Pulsa Stop otra vez para parar al momento.
- **Save as File...:** guarda el loop como archivo WAV de 24 bits. Los loops no se guardan con los presets.

En una ventana más pequeña, Looper conserva los controles que usas al tocar y muestra tantas opciones como quepan, empezando por Loop Volume y Start.

Un loop puede durar hasta 60 segundos.

### Player

Reproduce archivos de audio de una lista, como pistas de acompañamiento. Solo tiene salidas, como un instrumento, así que conéctalo al nodo Audio Output junto con el resto de tu audio. Estéreo, o mono con ambos lados de la pista mezclados.

- Haz clic en Add..., o arrastra archivos a su ventana, para añadir archivos WAV, AIFF, FLAC, MP3, M4A, AAC, CAF u Ogg. Arrastra las pistas para reordenarlas.
- Usa los botones de reproducir/pausa, parar, anterior y siguiente, y haz clic en la forma de onda para moverte por la pista.
- El menú sobre la lista define qué ocurre cuando termina una pista: Stop at End, Play Next Track o Repeat Track.

La lista y la pista actual se guardan con el preset. Configura Player con Vary by Scene para que cada [escena](presets.md) tenga las suyas. Add... abre tu carpeta Música, o la carpeta elegida en la pestaña Files de Preferences.

### Metronome

Hace clic en cada tiempo mientras suena el transporte, al tempo del preset y en su compás, con el primer tiempo de cada compás más agudo. Como Player, solo tiene salidas, así que conéctalo al nodo Audio Output para oírlo. Conéctalo solo a algunas salidas, como las de tus monitores in-ear o tus auriculares, para mantener el clic fuera de la mezcla principal.

Su ventana muestra los tiempos del compás, con el actual iluminado, e incluye el [tempo y el transporte](editor.md), así que puedes iniciarlo y detenerlo desde ahí.

- **Volume:** el volumen del clic.
- **Clicks:** en cada tiempo mientras suena el transporte (Continuous), o solo durante el primer compás tras iniciarse (Count-in (First Bar Only)). Tras una cuenta atrás, la ventana indica Count-in complete.
- **Accent First Beat:** el primer tiempo de cada compás suena más agudo. Si está desactivado, todos los tiempos suenan igual.

El transporte empieza desde el principio del compás 1, así que el primer clic es el primer tiempo de un compás. En una ventana pequeña, Metronome solo muestra los tiempos y el transporte.

## Controles asignables por MIDI

Consulta [Control MIDI](midi-control.md) para ver qué ofrece cada plug-in.
