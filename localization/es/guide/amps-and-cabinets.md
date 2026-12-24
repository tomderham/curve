# Amplificadores y gabinetes

Para montar un amplificador a partir de archivos, carga un modelo de amplificador en NAM Loader y, después, un gabinete en un IR Loader. Pon los pedales, como [Drive](drive-and-saturation.md), antes, y el delay y la reverb después.

## NAM Loader

Reproduce un modelo de Neural Amp Modeler (un archivo .nam): un amplificador, un pedal o un amplificador con su gabinete, capturado del equipo real por una red neuronal. Se comparten miles gratis en internet, por ejemplo en TONE3000. Los reproduce como lo hace el plug-in oficial de Neural Amp Modeler, así que un modelo suena igual en Curve. Su salida es estéreo, con entrada mono o estéreo; una entrada estéreo se mezcla primero a mono, como hace el plug-in oficial.

- **Open...** abre un modelo, o suelta uno en la ventana. ◀ y ▶ pasan al modelo anterior y al siguiente de la misma carpeta, volviendo al principio, y al hacer clic en el nombre se listan los modelos de la carpeta, carpeta a carpeta, con una búsqueda en todas ellas. Mientras no haya ninguna abierta, buscan en tu carpeta Documentos, o en la carpeta elegida en la pestaña Files de Preferences.
- La ventana muestra qué tipo de modelo es, su frecuencia de muestreo y si indica su sonoridad y los niveles con los que se capturó.
- El preset guarda dónde está el archivo, no el archivo en sí. Si se ha movido, la ventana indica File not found y la entrada pasa sin cambios hasta que vuelva. Cambiar de modelo baja el sonido un instante, para que no haga clic. Pon NAM Loader en Vary by Scene para dar a cada [escena](presets.md) su propio modelo.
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

Reproduce una respuesta al impulso (IR) desde un archivo. Su salida es estéreo, con entrada mono o estéreo.

Una IR registra cómo responde un espacio o un equipo a un solo clic, así que todo lo que tocas a través de ella suena como si se tocara allí: un gabinete de guitarra con su micrófono, una habitación, un auditorio, un muelle o una placa, o cualquier otra IR, incluidas las que hagas tú.

- **Open...** abre una IR, un archivo WAV, AIFF, FLAC o CAF, o puedes soltar uno sobre la ventana. ◀ y ▶ pasan a la IR anterior y a la siguiente de la misma carpeta, volviendo al principio, y al hacer clic en el nombre se listan las IR de la carpeta, carpeta a carpeta, con una búsqueda en todas ellas. Mientras no haya ninguna abierta, buscan en tu carpeta Documentos, o en la carpeta elegida en la pestaña Files de Preferences.
- **Canales:** un archivo mono suena en ambos lados, y uno estéreo de izquierda a izquierda y de derecha a derecha. Un archivo de cuatro canales es estéreo real: de izquierda a izquierda, de izquierda a derecha, de derecha a izquierda y de derecha a derecha.
- La ventana muestra los canales, la duración y la frecuencia de muestreo de la IR, y su nivel a lo largo del tiempo o, si es tan corta como la de un gabinete, su respuesta en frecuencia, que sigue a Length, Low Cut y High Cut. Una IR con otra frecuencia de muestreo se convierte al cargarla. De un archivo más largo solo se usan los primeros 30 segundos.
- El preset guarda dónde está el archivo, no el archivo en sí. Si se ha movido, la ventana dice File not found, y la entrada pasa sin cambios hasta que el archivo vuelva o abras otro. Configura IR Loader con Vary by Scene para que cada [escena](presets.md) tenga su propia IR, por ejemplo otro gabinete para un solo; al cambiar de IR, se pasa de una a otra con un fundido.
- **Length** fija cuánto de la IR suena, desde su inicio, para acortar una reverb o la resonancia de un gabinete: por debajo del 100 % el resto se descarta, y lo que queda se desvanece en su último quinto. Con una IR más larga, como una reverb, la ventana sombrea lo descartado.
- **Pre-delay** retrasa el sonido de la IR hasta 250 ms, para dejar espacio entre una nota y su reverb.
- **Low Cut** y **High Cut** filtran el sonido de la IR; en los extremos de su rango están desactivados.
- **Width** estrecha el sonido de la IR hasta mono (0 %) o lo ensancha hasta el doble (200 %). **Level** fija su nivel.
- **Auto Level**, activado al principio, lleva cada IR más o menos al nivel de su entrada, para que puedas comparar y cambiar IR al mismo nivel. Desactivado, una IR suena tan fuerte como lo hace su archivo.
- **Mix** equilibra la entrada y el sonido de la IR, de solo la entrada a solo el sonido de la IR; en medio, por ejemplo, mezcla una guitarra directa con su gabinete.
- Sus [Custom Controls](curve-plugins.md#ventanas) pueden incluir Next IR y Previous IR.
- Sin latencia, por larga que sea la IR. Una IR larga, como un auditorio, usa más CPU que una corta, como un gabinete, pero incluso una IR de 10 segundos en estéreo real a 96 kHz usa solo un pequeño porcentaje de un núcleo.
