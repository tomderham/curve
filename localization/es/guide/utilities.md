# Utilidades

## Gain

Ajuste de volumen de -96 dB a +24 dB, con un interruptor de silencio. Multicanal. 0 dB está en el centro de la perilla. Para más ganancia, añade un segundo nodo Gain.

## Meter

Muestra una de cinco vistas de lo que conectes a él. Mono o estéreo, sin latencia.

- **Levels** muestra RMS, promediado en unos 300 ms (una senoidal marca 3 dB por debajo de su pico), true peak en dBTP, factor de cresta y correlación estéreo, donde +1 es mono y -1 es fuera de fase. El factor de cresta es cuánto supera el pico al RMS en los últimos 3 segundos, así que la compresión lo reduce.
- **VU** muestra medidores de aguja con un tiempo de subida de 300 ms, y puedes elegir el nivel que marca 0 VU: -20, -18, -14 o -10 dBFS.
- **Loudness** muestra LUFS momentáneo, a corto plazo e integrado (ITU-R BS.1770 / EBU R128), con el historial del último minuto. También muestra, desde el último reinicio, el rango de sonoridad en LU (EBU Tech 3342; dale cerca de un minuto), cuánto supera el pico a la sonoridad integrada y el true peak más alto.
- **Spectrum** muestra la potencia combinada de ambos canales. El menú junto a Clip puede mostrar en su lugar los canales izquierdo y derecho por separado, o un espectrograma: los últimos 20 segundos, con el nivel como color.
- **Stereo** muestra un vectorscopio, la correlación en cada frecuencia y el balance entre izquierda y derecha. En el vectorscopio, el mono es una línea vertical y un sonido amplio se extiende hacia los lados. Las frecuencias por debajo de la línea central están fuera de fase, así que bajan de nivel en mono.

Para comparar dos sonidos, como una fuente con y sin tus plug-ins, haz clic en **Compare**. Esto añade una segunda entrada, **B** (pines 3-4), y cada vista muestra ambas. Curve compensa cualquier diferencia de latencia.

- La fila inferior indica cuánto más fuerte suena B que A, medido solo mientras ambas tienen sonido.
- **Match Levels** dibuja las curvas de B en Loudness y Spectrum como si B sonara tan fuerte como A. Los números se quedan como se midieron.
- Spectrum también muestra la diferencia entre las dos, promediada durante el tiempo que elijas junto a Match Levels. Para comparar dos grabaciones distintas, elige 5 minutos. Reset vuelve a empezar los promedios.
- Haz clic de nuevo en **Compare** para quitar B y sus conexiones.

Clip se ilumina durante 5 segundos cuando una muestra supera 0 dBFS y después queda con el contorno en rojo hasta que haces clic. Meter solo mide cuando su ventana está abierta, o cuando el [panel de la barra de menús](menu-bar-panel.md) lo muestra. La sonoridad integrada se reinicia cada vez que se abre la ventana.

Por defecto no tiene salidas, así que conéctalo como derivación desde cualquier pin. Para ponerlo en línea, añade salidas con Configure Audio I/O; el audio pasa entonces sin cambios. Al comparar, solo pasa A.

## A/B Switch

Cambia entre plug-ins o cadenas, para compararlos o para cambiar de sonido dentro de un mismo preset. Cada cambio hace un fundido de 5 ms, así que no hace clic, y Curve compensa cualquier diferencia de latencia, así que las entradas siguen sincronizadas. Mono o estéreo.

Para mostrar solo un botón grande, que pasa a la siguiente opción, haz clic derecho en el fondo de la ventana y elige **Live Controls**. Se mantiene así a cualquier tamaño.

Hay dos en el menú.

**A/B Switch (Inputs)** reproduce una de sus entradas. Conecta la misma fuente a cada una, a través de sus propios plug-ins.

- Haz clic en el botón de una entrada, o pulsa su letra (o 1 a 4) con su ventana al frente. Espacio vuelve a la anterior, para alternar entre dos.
- Las entradas son **A** (pines 1-2) y **B** (pines 3-4). Haz clic en **3** o **4** en su ventana para añadir **C** (5-6) y **D** (7-8). Quitar una entrada quita solo sus propias conexiones.
- Lo más fuerte suele parecer mejor, así que haz clic en **Match Levels** y toca unos segundos para comparar con justicia. Baja las entradas más fuertes hasta la más suave, 24 dB como máximo, y las deja así. Haz clic de nuevo para deshacerlo. Si después cambias un nivel dentro de una cadena, iguala otra vez.
- En bypass, suena A.

**A/B Switch (Outputs)** envía su única entrada a una de sus salidas, de **A** a **D**, y las demás reciben silencio.

- Para que un delay o una reverb sigan sonando al cambiar de cadena, conecta cada salida a su propia cadena y luego ambas cadenas a la misma entrada detrás de ellas.
- O cambia entre destinos, como tus altavoces y tus auriculares, con Headphone Crossfeed solo en el camino de los auriculares.
- En bypass, todas las salidas reciben la entrada.

Para ambos:

- Para cambiar desde un controlador MIDI, asigna **Select** con [MIDI Learn](midi-control.md).
- Haz doble clic o clic con el botón derecho en un botón para darle un nombre, como Clean o Lead, que también aparece en sus pines. Borra el nombre para recuperar la letra. Las teclas no cambian.
- Si la haces pequeña, su ventana es un solo botón que muestra la opción actual. Haz clic en él para pasar a la siguiente.
- Para darle la vuelta más adelante, haz clic con el botón derecho en su nodo y selecciona Configure Audio I/O. Quita buses con **-** hasta que el lado que conmuta tenga uno, y luego añádelos al otro lado con **+**. Esto desconecta todos sus pines, así que vuelve a conectarlos.

## Matrix Convolver

Reproduce un conjunto de respuestas al impulso (IR), cada una de una entrada a una salida, por ejemplo para corregir una sala con varios altavoces y subwoofers. De 1 a 16 entradas y salidas, ajustadas por separado, sin latencia. Para una pantalla o una reverb, usa el [IR Loader](amps-and-cabinets.md).

Un archivo de texto enumera las IR, en el formato `.conf` de jconvolver, que otros programas pueden escribir. Haz clic en **Open...** o suelta el archivo en la ventana. Si lo sueltas en el editor, crea un nuevo Matrix Convolver. Este envía dos altavoces también a un subwoofer compartido:

```
/convolver/new 2 3 256 65536
/impulse/read 1 1 1 0 0 0 1 left.wav
/impulse/read 1 3 0.5 0 0 0 1 left-to-sub.wav
/impulse/read 2 2 1 0 0 0 1 right.wav
/impulse/read 2 3 0.5 0 0 0 1 right-to-sub.wav
```

- **/convolver/new** indica el número de entradas y de salidas. Curve ignora los dos números que siguen.
- **/impulse/read** añade una IR: su entrada, salida, ganancia, retardo, desplazamiento, longitud, canal en el archivo y archivo. Todo se cuenta desde 1. La ganancia es un multiplicador, no está en dB. El retardo, el desplazamiento (cuánto se salta del principio del archivo) y la longitud están en muestras del archivo, y una longitud de 0 es el archivo entero. Las IR que van a la misma salida se suman.
- **/impulse/dirac** pasa una entrada a una salida sin IR: entrada, salida, ganancia y retardo. **/impulse/copy** vuelve a usar una IR: entrada, salida, y la entrada y la salida que se copian.
- **/cd** indica la carpeta de las IR, a partir de la carpeta del propio archivo `.conf`, que es donde se buscan si no. Las líneas que empiezan por # son comentarios.

Cada IR suena al nivel que tiene en su archivo, sin recortar nada. Si tiene otra frecuencia de muestreo se convierte, y la ventana lo indica.

- El primer archivo que abres da al nodo los canales que necesita. Si otro posterior necesita más, la ventana tiene un botón **Add Channels**. También puedes ajustarlos con Configure Audio I/O.
- Sin ningún archivo abierto, o si el archivo tiene un error, falta una IR o hay pocos canales, queda en silencio en lugar de enviar sonido sin corregir a tus altavoces. La ventana dice qué falla y en qué línea.
- El botón de encendido desactiva la corrección: cada entrada pasa entonces sin cambios a la salida del mismo número. Ten cuidado si un altavoz o un subwoofer depende de las IR como filtro de cruce.
- El preset guarda dónde está el archivo, no las IR. Haz clic en **Reload** después de cambiarlas. Ponlo en Vary by Scene para dar a cada [escena](presets.md) su propio archivo; al cambiar de escena hay un fundido de un conjunto completo al otro.

## IR Capture

Crea una respuesta al impulso (IR) de otros plug-ins para que el [IR Loader](amps-and-cabinets.md) la reproduzca en su lugar, por ejemplo para usar el sonido de un plug-in de pantalla con menos CPU, o sin el plug-in.

1. Conecta las salidas de IR Capture al primer plug-in, y las salidas del último plug-in de vuelta a las entradas de IR Capture. Los plug-ins pueden seguir conectados como están, y siguen sonando.
2. Elige los canales y haz clic en **Capture**. Hace pasar un sonido de prueba por copias de los plug-ins, con sus ajustes actuales, así que no lo oyes.
3. Haz clic en **Save...** y luego en **Open in IR Loader** para añadir un IR Loader con la IR.

- **Mono** captura la salida izquierda. **Mono to Stereo** captura las dos salidas, con el mismo sonido en ambas entradas, por ejemplo para una guitarra en una reverb estéreo. **Stereo** captura también lo que pasa de un lado al otro, como en una reverb o un crossfeed.
- Una IR solo contiene lo que es igual a cualquier nivel y en cualquier momento: EQ, pantallas, reverb y ecos. No puede contener distorsión, compresión ni movimiento, como el de un chorus. IR Capture mide al nivel en que los plug-ins distorsionan menos, y la ventana avisa si una IR no puede reproducirlos con precisión.
- La latencia que indican los plug-ins se deja fuera. Un EQ de fase lineal tiene sonido antes de su pico, que se conserva, y la ventana dice cuánta latencia añade eso.
- El archivo es un WAV de 32 bits en coma flotante a la frecuencia de muestreo de la sesión, de hasta 30 segundos, tan fuerte como los plug-ins. Open in IR Loader desactiva [Auto Level](amps-and-cabinets.md) para que siga así.
- Los plug-ins silenciados se dejan fuera, y no se oye nada conectado desde fuera del bucle. No puede capturar un Looper, Loop Player, Player, Metronome o Audio Recorder, ni hardware.

## NAM Capture

Crea un modelo NAM de otros plug-ins para que el [NAM Loader](amps-and-cabinets.md#nam-loader) lo reproduzca en su lugar, sobre todo para usar menos CPU: un modelo usa más o menos la décima parte que el Guitar Amp. El modelo se crea en tu Mac, que debe tener un chip de Apple.

1. Conecta la salida de NAM Capture al primer plug-in, y la salida del último plug-in de vuelta a la entrada de NAM Capture. Los plug-ins pueden seguir conectados como están, y siguen sonando.
2. Haz clic en **Capture...** y elige dónde guardar el modelo. Hace pasar un sonido de prueba por copias de los plug-ins, así que no lo oyes, y luego entrena el modelo con el resultado. Tarda varios minutos, por ejemplo unos 8 en un M4 Pro. Mientras tanto puedes cerrar la ventana o cargar otro preset: cualquier NAM Capture muestra por dónde va.
3. La ventana dice cuánto se acerca el modelo a los plug-ins. Haz clic en **Open in NAM Loader** para añadir un NAM Loader con el modelo, tan fuerte como ellos.

- Un modelo va bien para amplificadores, pedales y otras distorsiones. Deja fuera la pantalla y usa para ella un [IR Loader](amps-and-cabinets.md#ir-loader): una IR la reproduce con exactitud.
- No puede contener reverb, delay ni movimiento, como el de un trémolo o un chorus. Si encuentra algo así, pregunta antes de entrenar.
- Es mono, así que basta un cable en cada sentido. El sonido de prueba va a los dos lados de una entrada estéreo, y si las dos salidas de un plug-in están conectadas de vuelta, solo se captura la izquierda.
- Contiene los plug-ins con sus controles como están ahora. Para otros ajustes, captura de nuevo.
- Los plug-ins propios de Curve se capturan con Oversampling en High, esté como esté ajustado.
- El entrenamiento usa el procesador gráfico. Si el audio ya tiene cortes, pueden aumentar mientras tanto.
- Los plug-ins silenciados se dejan fuera. No puede capturar un Looper, Loop Player, Player, Metronome o Audio Recorder, ni hardware.

### Usar menos CPU para un amplificador

1. Apaga la reverb y el trémolo del amplificador. Si los usas, añade después un [Reverb](delay-and-reverb.md) o un [Tremolo](modulation-and-filters.md) en su lugar.
2. Guarda el preset con otro nombre, para que el que tiene el amplificador quede como está.
3. Captura solo el amplificador, sin su pantalla.
4. Haz clic derecho en el amplificador y elige NAM Loader en **Replace With**, que conserva sus conexiones. Abre en él el modelo y pon **Output Mode** en **Raw**.

Para cambiar más tarde los ajustes del amplificador, vuelve al primer preset y captúralo de nuevo. Para bajo y para tocar suave, prueba primero Oversampling en Low en el amplificador: ahí se acerca más a High que un modelo.

## Sample Delay

Retardo en muestras enteras de hasta 2 segundos, mostrado en muestras, milisegundos o centímetros, para alinear altavoces o sincronizar audio con vídeo. Cambiarlo durante la reproducción puede provocar un breve clic. Multicanal.

## Invert Phase

Invierte la polaridad de cada canal. Multicanal.

## Mid/Side Encoder

Convierte izquierda y derecha en Mid en el primer pin y Side en el segundo. Estéreo.

## Mid/Side Decoder

Convierte Mid y Side de nuevo en izquierda y derecha. Pon un codificador y un decodificador alrededor del procesamiento independiente de los dos pines. El recorrido de ida y vuelta es exacto al bit. Estéreo.
