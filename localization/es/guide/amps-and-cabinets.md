# Amplificadores y gabinetes

Para un amplificador de guitarra o de bajo, usa Guitar Amp o Bass Amp, o carga un modelo de amplificador en NAM Loader, y después un gabinete en un IR Loader. Pon los pedales, como [Drive](drive-and-saturation.md), antes, y el delay y la reverb después.

## Guitar Amp

Cinco amplificadores de válvulas clásicos. Elige uno con los botones de arriba. Curve resuelve todo el circuito de cada uno a partir de su esquema: las válvulas, los controles de tono, el transformador de salida, la carga de sus altavoces y la fuente de alimentación, que cede cuando tocas más fuerte. Los esquemas no lo dan todo, como los transformadores y los altavoces, así que esos valores proceden de mediciones de piezas similares o son estimaciones.

- **British 100** (Marshall 1959 Super Lead) es un cabezal lead de 100 W, el diseño de finales de los 60 en su reedición de principios de los 90: dos canales, cuatro válvulas de salida EL34 y sin volumen master.
- **British 30** (Vox AC30) es un combo de 30 W con top boost, el diseño de los 60 en su reedición de los 90: brillante y campanilleante en limpio, y distorsiona pronto. Tiene cuatro válvulas de salida EL84 y no tiene realimentación, así que sus altavoces influyen más en el tono.
- **American 85** (Fender Twin Reverb, AB763) es un combo de 85 W de los 60, con cuatro válvulas de salida 6L6GC: potente y limpio, con los medios recortados, reverb de muelles y trémolo.
- **American 100** (Mesa/Boogie Tremoverb) es un amplificador de alta ganancia de 100 W de los 90, con volumen maestro, reverb de muelles, trémolo y cuatro válvulas de salida 6L6GC.
- **British 80** (Orange OR80) es un cabezal de los 70 con dos válvulas de salida EL34: medios densos y uniformes, y un crunch que viene del excitador y de las válvulas de salida.
- No tiene gabinete: pon después un **IR Loader** con una IR de gabinete.
- La fila bajo los modelos define dónde se conecta la guitarra. British 100 y British 30 tienen **Bright**, **Normal** o **Bridged**: los dos a la vez, con un cable corto entre ellos. **Plug Into** define entonces a qué canal va la guitarra; el cable sigue hasta el otro. El canal al final del cable pierde algo de agudos, así que con la guitarra en **Normal** suena un poco más oscuro. En British 30, los graves de los dos canales se cancelan en parte, como en el amplificador.
- El canal **Vib/Trem** de British 30 desvía la afinación con **Vibrato** o mueve el nivel con **Tremolo**, a una de tres velocidades. **Depth** define la intensidad de ambos, como un ajuste interno del amplificador.
- El canal **Vibrato** de American 85 tiene la **Reverb** y el **Tremolo**, que el original llama vibrato, con **Speed** e **Intensity**. **Normal** no tiene ninguno de los dos. **Bright** realza los agudos, más con el **Volume** bajo.
- American 100 tiene cuatro modos. **Clean** se mantiene limpio hasta que **Gain** está bastante alto, y **Blues** va de un sonido cálido a una distorsión ligera. **Vintage** es de alta ganancia, contenida por la realimentación de la etapa de potencia, y **Modern** tiene la mayor ganancia y ninguna realimentación, así que suena más fuerte y más suelto. Los modos tienen niveles distintos: ajusta cada uno con **Master**.
- **Gain** ajusta la distorsión de American 100, y la mayor parte de su recorrido está por encima de 5. **Master** ajusta cuánto se exige a la etapa de potencia. **Rectifier** en **Tube** baja la tensión de alimentación y deja que ceda más cuando tocas más fuerte. **Speed** e **Intensity** aparecen con **Tremolo** activado.
- **Bright** y **Normal** son los volúmenes de los dos canales. A partir de la mitad, más o menos, subir el volumen añade distorsión más que nivel.
- **Treble**, **Middle** y **Bass** se afectan entre sí, como en el amplificador. Con mucha distorsión, poco **Bass** mantiene el sonido firme. Con los tres a 0, American 85 apenas suena, como el amplificador.
- **Presence**, en British 100 y American 100, añade agudos en la etapa de potencia, después de los demás controles. En el modo **Modern** de American 100 lo hace antes de la etapa de potencia.
- **Cut**, en British 30, quita agudos en la etapa de potencia: más alto es más oscuro.
- **Circuit**, en British 100, elige entre dos versiones del amplificador. **1967** sigue un esquema de alrededor de ese año: con graves mucho más llenos y unos 10 dB menos de ganancia, así que se mantiene limpio hasta más arriba en los controles de volumen. **Reissue** es la reedición de los 90, más firme y con más ganancia.
- **1972** y **Mid-70s**, en British 80, son dos versiones de su circuito. **1972** tiene más pegada: se mantiene limpio más tiempo y luego recorta con fuerza. **Mid-70s** es más suave y empieza a distorsionar antes.
- **Low Cut**, en British 80, quita más graves en cada uno de sus cinco pasos, para dar firmeza al sonido. **Boost** añade agudos y mordiente justo antes de la etapa de potencia. **Bass** y **Treble** actúan por separado, y no hay **Middle**.
- **Master**, en British 80, baja lo que llega a las válvulas de salida, para tener crunch a un nivel más bajo. A 10 no hace nada, como en los primeros de estos amplificadores, que no lo tenían.
- **Sensitivity**, en British 100, elige la entrada High o Low del canal. **Low** reduce a la mitad el nivel de la guitarra.
- **Bypass Cap**, en el canal Bright de British 30, es un condensador del top boost que algunos amplificadores posteriores no llevaban. **Off** da al canal unos 8 dB menos de ganancia, así que se mantiene limpio hasta más arriba en el control **Bright**.
- **Input Level** ajusta con qué nivel llega la guitarra al amplificador. Para que coincida con una guitarra conectada al amplificador real, ponlo en el nivel de entrada de tu interfaz a 0 dBFS, en dBu, menos 9: +3 dB para 12 dBu.
- **Attenuator**, en British 100, va entre el amplificador y el altavoz, así que puedes subir el amplificador para que distorsione y aun así tocar a bajo volumen: **Off**, o hasta 30 dB menos en pasos de 3 dB. Sustituye en gran parte al altavoz como carga del amplificador, por lo que el tono también cambia un poco. **Output** compensa el nivel.
- **Output** ajusta el nivel de salida sin cambiar el sonido.
- La imagen muestra el tono de un sonido suave, antes de cualquier distorsión.
- **Oversampling** en **Low**, el valor predeterminado, usa alrededor de un cuarto de un núcleo, mucho más que la mayoría de los plug-ins. **High** es más limpio, con menos aliasing en las notas agudas tocadas fuerte, pero usa hasta la mitad de un núcleo.
- Es mono: una entrada estéreo se mezcla antes a mono.
- Los modelos comparten los controles del mismo nombre, así que al cambiar de modelo se conservan sus ajustes.

## Bass Amp

Dos amplificadores de bajo clásicos, uno de válvulas y otro de transistores. Elige uno con los botones de arriba. Como con Guitar Amp, Curve resuelve todo el circuito de cada uno a partir de su esquema, con su etapa de potencia y su fuente de alimentación. Los esquemas no lo dan todo, como el transformador de salida y los altavoces de Tube 300, así que esos valores proceden de las hojas de datos de piezas similares o son estimaciones.

- **Tube 300** (Ampeg SVT-CL) es un cabezal de 300 W en su versión de los 90, con seis válvulas de salida 6550: lleno y cálido, y gruñe cuando lo fuerzas.
- **Solid-State 400** (Gallien-Krueger 800RB) es un cabezal de principios de los 90, con dos etapas de potencia, de 300 W y 100 W: limpio, firme y con pegada.
- No tiene gabinete: pon un **IR Loader** después, con la IR de un gabinete de bajo, como un 8x10.
- **Gain**, en Tube 300, ajusta el nivel del previo, y distorsiona al subirlo. **Master** define con qué fuerza se excita la etapa de potencia, que también distorsiona cuando está alto.
- **Middle** realza o recorta los medios, en la frecuencia que elijas con los botones de **Mid 220** a **Mid 3k**.
- **Ultra Low** quita los medios, alrededor de 500 Hz, lo que deja los graves más profundos. **Ultra High** realza los agudos.
- **Clamp** limita lo que llega a la etapa de potencia, como en el amplificador desde 1995. En **Off**, la etapa de potencia se puede forzar mucho más.
- **Volume**, en Solid-State 400, ajusta el nivel del previo. **Boost** excita la última etapa del previo: pasada más o menos la mitad, gruñe. Con su interruptor en **Off**, es como si el control estuviera en 0.
- **Low Cut** quita el retumbe, **Contour** quita los medios, alrededor de 500 Hz, y **High Boost** añade filo, más con el **Volume** bajo.
- **Full Range** lo toca todo por la etapa de potencia de 300 W, con **Master** como nivel. **Bi-Amp** divide el sonido en **X-over**: los graves van a la etapa de 300 W y los agudos a la de 100 W, con **Lows** y **Highs** como niveles. Ambas se mezclan en una sola salida, así que basta una IR de gabinete para las dos.
- **Pad**, en Solid-State 400, es para un bajo con mucha salida, como uno activo: el amplificador recibe unos 15 dB menos. En Tube 300, **-15 dB** hace lo mismo.
- **Bright**, junto a **Normal** en Tube 300, es una entrada que solo tenían los amplificadores más antiguos, de dos canales. Deja pasar menos graves, unos 10 dB menos por debajo de 200 Hz, así que suena más bajo y los graves distorsionan menos.
- **Input Level** ajusta con qué nivel llega el bajo al amplificador. Para que coincida con un bajo conectado al amplificador real, ponlo en el nivel de entrada de tu interfaz a 0 dBFS, en dBu, menos 9: +3 dB para 12 dBu.
- **Output** ajusta el nivel de salida sin cambiar el sonido.
- La imagen muestra el tono de un sonido suave, antes de cualquier distorsión.
- **Oversampling** en **Low**, el valor predeterminado, usa hasta alrededor de una quinta parte de un núcleo con Tube 300, y mucho menos con Solid-State 400. **High** es más limpio, con menos aliasing en las notas agudas tocadas fuerte, pero usa más o menos el doble.
- Es mono: una entrada estéreo se mezcla antes a mono.
- Los modelos comparten **Bass** y **Treble**, así que al cambiar de modelo se conservan sus ajustes.

## NAM Loader

Reproduce un modelo de Neural Amp Modeler (un archivo .nam): un amplificador, un pedal o un amplificador con su gabinete, capturado del equipo real por una red neuronal. Se comparten miles gratis en internet, por ejemplo en TONE3000. Los reproduce como lo hace el plug-in oficial de Neural Amp Modeler, así que un modelo suena igual en Curve. Su entrada es mono y su salida estéreo, y Configure Audio I/O puede cambiar ambas; una entrada estéreo se mezcla primero a mono, como hace el plug-in oficial.

- **Open...** abre un modelo, o suelta uno en la ventana. ◀ y ▶ pasan al modelo anterior y al siguiente de la misma carpeta, volviendo al principio, y al hacer clic en el nombre se listan los modelos de la carpeta, carpeta a carpeta, con una búsqueda en todas ellas. Mientras no haya ninguna abierta, buscan en tu carpeta Documentos, o en la carpeta elegida en la pestaña Files de Preferences.
- La ventana muestra qué tipo de modelo es, su frecuencia de muestreo y si indica su sonoridad y los niveles con los que se capturó.
- El preset guarda dónde está el archivo, no el archivo en sí. Si se ha movido, la ventana indica File not found y la entrada pasa sin cambios hasta que vuelva. Cambiar de modelo baja el sonido un instante, para que no haga clic. Pon NAM Loader en Vary by Scene para dar a cada [escena](presets.md) su propio modelo.
- Un [preset tuyo](curve-plugins.md#presets-de-un-solo-plug-in), guardado desde la barra superior de la ventana, conserva qué archivo está abierto además de los controles. El preset Default restablece los controles y deja abierto el archivo.
- Un modelo de solo un amplificador, o de un pedal, no tiene gabinete: pon un **IR Loader** después, con una IR de gabinete. Un modelo de un equipo completo, con su gabinete, no lo necesita.
- NAM Loader no tiene puerta propia: pon un **Noise Gate** después, con **Sidechain** activado y la entrada de la interfaz conectada a sus pines de sidechain, para que decida a partir de la guitarra limpia y corte también el ruido que añade el modelo.
- **Input** fija el nivel que entra al modelo: más lo empuja con más fuerza, como lo haría una guitarra más fuerte o un booster.
- **Bass**, **Middle** y **Treble** dan forma al sonido después del modelo, planos en 5.
- **Output** fija el nivel de salida.
- **Output Mode** ajusta el volumen al que suena un modelo. Los modos que un modelo no admite aparecen atenuados y no tienen efecto con él.
  - **Raw** reproduce el modelo tan fuerte como sale.
  - **Normalized**, el predeterminado, lleva cada modelo a la misma sonoridad, a partir de lo que el modelo indica, para que puedas cambiar de modelo sin saltos de nivel.
  - **Calibrated** reproduce el modelo tan fuerte como sonaba el equipo capturado, a partir del nivel con el que se capturó el modelo y el de tu interfaz.
- **Calibrate Input** y el nivel junto a él describen tu interfaz, así que son un solo ajuste para todos los NAM Loader, en todos los presets. Ajusta el nivel al nivel de entrada de tu interfaz a 0 dBFS, en dBu, según sus especificaciones (12 dBu al principio). Con Calibrate Input activado, un modelo que indica el nivel con el que se capturó recibe la misma señal que recibía el equipo real con la misma guitarra: Input se suma a eso.
- **Slim** aparece con un modelo adelgazable, que contiene varios tamaños de red: desde el más pequeño, que usa menos CPU (0 %), hasta el completo (100 %, el predeterminado). Cambiarlo vuelve a cargar el modelo.
- Los modelos se hacen a una frecuencia de muestreo, casi siempre 48 kHz. A 48 kHz no hay latencia. A otra frecuencia, el modelo funciona a la suya entre dos remuestreadores, lo que añade un poco de latencia, por ejemplo 27 muestras a 44,1 kHz, que Curve compensa; la ventana muestra entonces ambas frecuencias y la latencia.
- Un modelo usa más CPU que la mayoría de los plug-ins: uno estándar, un pequeño porcentaje de un núcleo; uno grande, más.
- Sus [Custom Controls](curve-plugins.md#ventanas) pueden incluir Next Model y Previous Model.
- Neural Amp Modeler es un proyecto de código abierto de Steven Atkinson; NAM Loader usa su código (licencia MIT). TONE3000 es una marca de su propietario, que no está afiliado con Curve.

## IR Loader

Reproduce una respuesta al impulso (IR) desde un archivo. Su salida es estéreo, con entrada mono o estéreo. Configure Audio I/O puede hacerla mono.

Una IR registra cómo responde un espacio o un equipo a un solo clic, así que todo lo que tocas a través de ella suena como si se tocara allí: un gabinete de guitarra con su micrófono, una habitación, un auditorio, un muelle o una placa, o cualquier otra IR, incluidas las que hagas tú.

- **Open...** abre una IR, un archivo WAV, AIFF, FLAC o CAF, o puedes soltar uno sobre la ventana. ◀ y ▶ pasan a la IR anterior y a la siguiente de la misma carpeta, volviendo al principio, y al hacer clic en el nombre se listan las IR de la carpeta, carpeta a carpeta, con una búsqueda en todas ellas. Mientras no haya ninguna abierta, buscan en tu carpeta Documentos, o en la carpeta elegida en la pestaña Files de Preferences.
- **Canales:** un archivo mono suena en ambos lados, y uno estéreo de izquierda a izquierda y de derecha a derecha. Un archivo de cuatro canales es estéreo real: de izquierda a izquierda, de izquierda a derecha, de derecha a izquierda y de derecha a derecha.
- La ventana muestra los canales, la duración y la frecuencia de muestreo de la IR, y su nivel a lo largo del tiempo o, si es tan corta como la de un gabinete, su respuesta en frecuencia, que sigue a Length, Low Cut y High Cut. Una IR con otra frecuencia de muestreo se convierte al cargarla. De un archivo más largo solo se usan los primeros 30 segundos.
- El preset guarda dónde está el archivo, no el archivo en sí. Si se ha movido, la ventana dice File not found, y la entrada pasa sin cambios hasta que el archivo vuelva o abras otro. Configura IR Loader con Vary by Scene para que cada [escena](presets.md) tenga su propia IR, por ejemplo otro gabinete para un solo; al cambiar de IR, se pasa de una a otra con un fundido.
- Un [preset tuyo](curve-plugins.md#presets-de-un-solo-plug-in), guardado desde la barra superior de la ventana, conserva qué archivo está abierto además de los controles. El preset Default restablece los controles y deja abierto el archivo.
- **Overload** añade lo que hace un altavoz de guitarra cuando se le exige mucho, algo que una IR no puede contener: sus graves se distorsionan y, con ajustes altos, dejan de subir de volumen. Cuanto más fuerte tocas, más actúa. Va bien con sonidos limpios o ligeramente saturados y con el bajo; en un sonido muy distorsionado se nota menos. Está modelado a partir de mediciones de un altavoz de guitarra típico de 12 pulgadas, no del de tu IR, y al principio está desactivado.
- **Length** fija cuánto de la IR suena, desde su inicio, para acortar una reverb o la resonancia de un gabinete: por debajo del 100 % el resto se descarta, y lo que queda se desvanece en su último quinto. Con una IR más larga, como una reverb, la ventana sombrea lo descartado.
- **Pre-delay** retrasa el sonido de la IR hasta 250 ms, para dejar espacio entre una nota y su reverb.
- **Low Cut** y **High Cut** filtran el sonido de la IR; en los extremos de su rango están desactivados.
- **Width** estrecha el sonido de la IR hasta mono (0 %) o lo ensancha hasta el doble (200 %). **Level** fija su nivel.
- **Auto Level**, activado al principio, lleva cada IR más o menos al nivel de su entrada, para que puedas comparar y cambiar IR al mismo nivel. Desactivado, una IR suena tan fuerte como lo hace su archivo.
- **Mix** equilibra la entrada y el sonido de la IR, de solo la entrada a solo el sonido de la IR; en medio, por ejemplo, mezcla una guitarra directa con su gabinete.
- Sus [Custom Controls](curve-plugins.md#ventanas) pueden incluir Next IR y Previous IR.
- Sin latencia, por larga que sea la IR. Una IR larga, como un auditorio, usa más CPU que una corta, como un gabinete, pero incluso una IR de 10 segundos en estéreo real a 96 kHz usa solo un pequeño porcentaje de un núcleo.

Los nombres de productos y empresas de esta página son marcas de sus propietarios, que no están afiliados a Curve ni lo respaldan. Consulta [Nombres de productos](curve-plugins.md#nombres-de-productos).
