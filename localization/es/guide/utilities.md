# Utilidades

## Gain

Ajuste de volumen de -96 dB a +24 dB, con un interruptor de silencio. Multicanal. 0 dB está en el centro de la perilla. Para más ganancia, añade un segundo nodo Gain.

## Meter

Muestra una de cuatro vistas de lo que conectes a él. Mono o estéreo, sin latencia.

- **Levels** muestra RMS, promediado en unos 300 ms (una senoidal marca 3 dB por debajo de su pico), true peak en dBTP y correlación estéreo, donde +1 es mono y -1 es fuera de fase.
- **VU** muestra medidores de aguja con un tiempo de subida de 300 ms, y puedes elegir el nivel que marca 0 VU: -20, -18, -14 o -10 dBFS.
- **Loudness** muestra LUFS momentáneo, a corto plazo e integrado (ITU-R BS.1770 / EBU R128), con el historial del último minuto.
- **Spectrum** muestra la potencia combinada de ambos canales, y L/R los superpone por separado.

Clip se ilumina durante 5 segundos cuando una muestra supera 0 dBFS y después queda con el contorno en rojo hasta que haces clic. Meter solo mide cuando su ventana está abierta, o cuando el [panel de la barra de menús](menu-bar-panel.md) lo muestra. La sonoridad integrada se reinicia cada vez que se abre la ventana.

Por defecto no tiene salidas, así que conéctalo como derivación desde cualquier pin. Para ponerlo en línea, añade salidas con Configure Audio I/O; el audio pasa entonces sin cambios.

## A/B Switch

Cambia entre plug-ins o cadenas, para compararlos o para cambiar de sonido dentro de un mismo preset. Cada cambio hace un fundido de 5 ms, así que no hace clic, y Curve compensa cualquier diferencia de latencia, así que las entradas siguen sincronizadas. Mono o estéreo.

Hay dos en el menú.

**A/B Switch (Inputs)** reproduce una de sus entradas. Conecta la misma fuente a cada una, a través de sus propios plug-ins.

- Haz clic en el botón de una entrada, o pulsa su letra (o 1 a 4) con su ventana al frente. Espacio vuelve a la anterior, para alternar entre dos.
- Las entradas son **A** (pines 1-2) y **B** (pines 3-4). Haz clic en **3** o **4** en su ventana para añadir **C** (5-6) y **D** (7-8). Quitar una entrada quita solo sus propias conexiones.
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

## Sample Delay

Retardo en muestras enteras de hasta 2 segundos, mostrado en muestras, milisegundos o centímetros, para alinear altavoces o sincronizar audio con vídeo. Cambiarlo durante la reproducción puede provocar un breve clic. Multicanal.

## Invert Phase

Invierte la polaridad de cada canal. Multicanal.

## Mid/Side Encoder

Convierte izquierda y derecha en Mid en el primer pin y Side en el segundo. Estéreo.

## Mid/Side Decoder

Convierte Mid y Side de nuevo en izquierda y derecha. Pon un codificador y un decodificador alrededor del procesamiento independiente de los dos pines. El recorrido de ida y vuelta es exacto al bit. Estéreo.
