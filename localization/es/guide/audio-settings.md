# Ajustes de audio y dispositivos

Selecciona Settings > Audio Settings... para elegir tus dispositivos de audio y MIDI.

## Elegir interfaces y canales

Selecciona una interfaz de salida y, si tu preset la usa, una interfaz de entrada. Después activa los canales que quieras. Aparecen como pines grises en los nodos Audio Input y Audio Output.

Si usas el [nodo Interface Loopback (In)](loopback.md) de Curve, no necesitas una interfaz de entrada.

Curve abre la interfaz de entrada solo mientras haya algo conectado a un nodo Audio Input en tu preset. El sonido puede cortarse un instante cuando se abre la entrada, y otra vez cuando se cierra, unos segundos después de desconectarla. La entrada no se abre ni se cierra durante una grabación.

Curve recuerda la frecuencia de muestreo, el tamaño de búfer y los canales de salida activados para cada interfaz de salida, y los restaura cuando vuelves a ella.

Las conexiones de un preset a canales que la interfaz no tiene, o que has desactivado, se conservan, y quedan en silencio hasta que esos canales vuelvan a estar disponibles. Por ejemplo, si desactivas todas las entradas, se silencia lo que alimentaba el nodo Audio Input, y al volver a activarlas se restaura.

## Seguir la salida de macOS

Activa **Use output interface selected in macOS** para que macOS elija la salida de Curve. Cuando eliges una salida en Ajustes del Sistema, el Centro de control o la barra de menús, Curve traslada su procesamiento a ella en aproximadamente un segundo. Si tu preset usa el loopback, las demás apps quedan silenciadas hasta que termina el cambio. Si esa interfaz se desconecta, Curve pasa a la siguiente salida que use macOS. El menú Output de Curve aparece atenuado mientras esta opción está activada.

Las conexiones de tu preset a salidas que la nueva interfaz no tiene se conservan, pero quedan en silencio hasta que vuelvas a una interfaz que las tenga. Las correcciones pensadas para una interfaz, como el EQ para unos auriculares concretos, se aplican a la interfaz a la que cambie macOS.

Mientras esta opción está activada, selecciona **Default Presets for each output interface...** para elegir un preset para cada interfaz. Cuando macOS cambia a una interfaz, Curve carga su preset predeterminado. Las interfaces configuradas como None conservan el preset que esté cargado. Activa **Also load at launch** para cargar, al iniciarse Curve, el preset predeterminado de la interfaz que esté usando macOS en lugar del último preset usado. Si no se encuentra un preset predeterminado, Curve conserva el preset actual y lo indica en la barra de estado del editor.

## Mantener macOS en la interfaz de Curve

**Force macOS system output to this interface** está activado por defecto. Mantiene la salida del sistema de macOS en la interfaz de salida de Curve, para que el [nodo Interface Loopback (In)](loopback.md) reciba todo el audio del sistema. Desactívalo si quieres elegir tú la salida del sistema. Aparece atenuado mientras Use output interface selected in macOS está activado, porque en ese caso la salida de macOS siempre es la de Curve.

Selecciona **Apps Excluded from Loopback...** para elegir aplicaciones que suenen directamente por la interfaz de salida en lugar de pasar por el loopback. Consulta [Loopback y audio del sistema](loopback.md).

## Frecuencia de muestreo y tamaño de búfer

Selecciona aquí la frecuencia de muestreo y el tamaño de búfer. Un búfer más pequeño implica menos latencia, pero exige más a tu Mac y puede provocar cortes.

**Always enforce sample rate** está desactivado por defecto. Cuando está desactivado, Curve se adapta si la interfaz de audio u otra app cambia la frecuencia de muestreo del hardware. Cuando está activado, Curve fuerza de nuevo la frecuencia que elegiste.

## Dispositivos MIDI

Activa las entradas y la salida MIDI que quieras usar. Usa un nodo MIDI Input o MIDI Output para conectarlas a los plug-ins. Un controlador que uses para el [control MIDI](midi-control.md) debe estar activado aquí.

## Cuando cambian los dispositivos

Curve gestiona por ti los cambios de dispositivo habituales:

- Se mantiene en la interfaz que seleccionaste, salvo que Use output interface selected in macOS esté activado. Si esa interfaz se desconecta, Curve deja de sonar en lugar de pasar a otra salida, como los altavoces de tu Mac.
- Vuelve a conectarse y restaura el audio cuando la interfaz vuelve.
- Reinicia el audio cuando tu Mac sale del reposo.

## AirPods y cambio automático

Los AirPods pueden cambiar automáticamente entre tu Mac y tus otros dispositivos mientras Curve reproduce sonido, siempre que no haya nada conectado a un nodo Audio Input en tu preset. macOS no los cambia mientras una app tenga abiertas a la vez una entrada y una salida de audio. El nodo Interface Loopback (In) no impide el cambio.

Si tu preset usa Audio Input con un dispositivo virtual como BlackHole, los AirPods solo pueden cambiar mientras Curve ha liberado la interfaz. Para permitirlo, selecciona Settings > Preferences... y activa Release audio interface when idle.

Curve libera entonces la interfaz tras 5 segundos de silencio y la vuelve a abrir cuando otra app empieza a usarla. Mientras está liberada, el panel de la barra de menús y la barra de estado del editor indican Released while idle. Esto solo ocurre si Curve puede reactivarse de forma fiable, así que la interfaz no se libera en estos casos:

- Hay un micrófono físico o una entrada de línea conectados mediante el nodo Audio Input en tu preset. Los dispositivos virtuales, como BlackHole, no son un problema.
- Otra app está usando el dispositivo.
- Curve está ocupado, por ejemplo grabando.
