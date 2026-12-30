# Loopback y audio del sistema

El loopback te permite enviar el audio de macOS a través de Curve antes de que llegue a tus auriculares o altavoces. Así es como aplicas EQ a todo lo que reproduce tu Mac.

## Usar el nodo Interface Loopback de Curve

No hace falta software ni drivers adicionales.

1. En [Audio Settings](audio-settings.md), selecciona la interfaz de salida por la que quieres escuchar el audio.
2. En tu preset, usa el nodo Interface Loopback (In) como entrada en lugar de Audio Input.
3. Conéctalo, a través de tus plug-ins, al nodo Audio Output.

El nodo recibe audio bit-perfect que, de otro modo, habría ido directamente a la interfaz de salida. Si no está, añádelo desde Audio I/O en el menú contextual del editor.

Mientras el nodo está conectado, lo que reproducen macOS y otras apps ya no va directamente a la interfaz de salida: lo oyes a través de Curve, así que conecta el nodo hasta Audio Output. Si macOS no permite a Curve grabar el audio del sistema o usar el micrófono, o el loopback no puede iniciarse, el nodo aparece con un contorno naranja, y la barra de estado del editor y el panel de la barra de menús lo indican, con un botón que abre la página correspondiente de Ajustes del Sistema.

## Enviar todo el audio del sistema a Curve

**Force macOS system output to this interface**, en [Audio Settings](audio-settings.md), está activado por defecto. Mantiene la salida del sistema de macOS en la interfaz seleccionada en Curve. Desactívalo si quieres elegir tú la salida del sistema. Si prefieres que Curve siga la salida que eliges en macOS, activa en su lugar Use output interface selected in macOS.

## Dejar aplicaciones fuera

En [Audio Settings](audio-settings.md), selecciona **Apps Excluded from Loopback...**, o haz clic derecho en el nodo y selecciónalo ahí. Luego selecciona Add App... para elegir una aplicación. Su sonido va directo a la interfaz de salida, como si Curve no estuviera abierto, mientras Curve sigue procesando todo lo demás. Úsalo, por ejemplo, para reproducir los barridos de prueba de una aplicación de medición sin la corrección de tus altavoces, o para un DAW con su propia cadena de monitorización.

Hay una sola lista para todos tus presets, y Curve la recuerda: una aplicación queda fuera siempre que esté abierta.

El volumen de Curve no se aplica a estas aplicaciones, ni tampoco su protección contra sonidos fuertes repentinos, así que comprueba su nivel antes de reproducir algo fuerte. Su sonido se suma al de Curve, por lo que los dos juntos pueden saturar. Si una aplicación necesita cambiar la frecuencia de muestreo de la interfaz, deja Always enforce sample rate desactivado.

## Usar el loopback propio de tu interfaz de audio

Como alternativa, si tu interfaz tiene loopback por hardware, puede ser una buena opción, ya que puede reducir al mínimo la latencia. Por ejemplo, con RME TotalMix:

1. Usa la función Loopback de TotalMix para enviar un par de canales de salida a un par de canales de entrada libres.
2. En Curve, selecciona esos canales de entrada y usa el nodo Audio Input.
3. Selecciona algunos de los canales de reproducción por software como salidas de Curve.
4. En TotalMix, asigna esos canales de reproducción a tus salidas de hardware.

No uses el nodo Interface Loopback (In) con esta configuración.

## Importante: pines de loopback sin usar

Si el nodo Interface Loopback (In) está conectado, el audio directo de esos canales deja de llegar al dispositivo de salida. Si está en un preset en el que no lo usas, elimínalo o deja sus pines sin conectar; de lo contrario, puede que el audio se silencie inesperadamente.

## Cómo funciona la redirección

Los canales del Stream 0, el stream principal de la interfaz de salida seleccionada, se redirigen al nodo cuando sus pines están conectados. Los canales que el driver de la interfaz asigna a otro stream no se ven afectados.
