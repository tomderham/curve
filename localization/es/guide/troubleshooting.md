# Solución de problemas

## No hay sonido o algunos canales están silenciados

- Si la barra de estado en la parte inferior del editor muestra un mensaje en naranja, haz clic en él. Abre lo que lo soluciona, por ejemplo la página de Ajustes del Sistema donde permites a Curve usar el micrófono o grabar el audio del sistema. El panel de la barra de menús muestra el mismo aviso bajo su cabecera.
- Comprueba que los nodos estén conectados en todo el recorrido hasta Audio Output.
- Si el nodo Interface Loopback (In) está en un preset pero no lo usas, elimínalo o deja sus pines sin conectar. Consulta [Loopback](loopback.md).
- Si has desconectado la interfaz seleccionada, Curve permanece en silencio hasta que vuelva, en lugar de usar otra salida. Para usar otra, selecciónala en Audio Settings.
- Si el sonido se detiene con un preset exigente, espera unos segundos: cuando macOS deja de pedirle audio a Curve, Curve reinicia la interfaz y lo indica en la barra de estado. Si vuelve a ocurrir, desactiva algunos plug-ins o elige un búfer mayor en Audio Settings.
- Comprueba que ningún nodo esté omitido o silenciado, y que estén activados los canales correctos en [Audio Settings](audio-settings.md).

## Curve Help dice que el contenido no está disponible

Curve Help solo se abre cuando Curve está en tu carpeta Aplicaciones. Muévelo allí y vuelve a intentarlo.

## No encuentro Curve después de abrirlo

Curve se ejecuta en la barra de menús y normalmente no abre ninguna ventana. Haz clic en su icono de la barra de menús y luego en Show Editor, en la parte inferior del panel. Por defecto, Curve solo está en el Dock mientras el editor o la ventana de algún plug-in están abiertos. Para que se quede ahí, selecciona Settings > Preferences... y ajusta Show Dock Icon en Always.

## Al hacer clic en el icono de Curve en la barra de menús voy a otro Space

Con Show Dock Icon en Never, Curve no tiene barra de menús propia, así que mientras es la app activa la barra de menús sigue perteneciendo a la app que usabas antes. Al hacer clic en la barra de menús, esa app vuelve a activarse, y si la opción "Al cambiar de aplicación, ir a un Space con ventanas abiertas de esa aplicación" está activada en Ajustes del Sistema > Escritorio y Dock, macOS va al Space de esa app. Ajusta Show Dock Icon en While a Window Is Open o en Always en Settings > Preferences....

## Los cambios de un preset han desaparecido

Curve no guarda automáticamente los cambios en el preset. Usa Save As Preset... y sustituye el preset existente. Curve conserva los cambios sin guardar al salir, pero cargar otro preset los descarta. Consulta [Presets](presets.md).

## Falta un plug-in en el menú

Selecciona Settings > Plug-in Manager y haz clic en Scan for New Plug-ins. Consulta [Primeros pasos](getting-started.md).

Si aparece en rojo al final de la lista de Plug-in Manager, con Scan failed como categoría, el plug-in falló o tardó más de 30 segundos en cargarse, y las búsquedas ahora lo omiten. Haz clic con el botón derecho en él y selecciona Retry Scan, o selecciona Remove from List para quitarlo. Para reintentar todos los plug-ins que fallaron, haz clic en More... y selecciona Retry Failed Plug-ins.

## Un plug-in tiene un número de pines incorrecto

Haz clic con el botón derecho en su nodo y selecciona Configure Audio I/O.

## La frecuencia de muestreo cambia continuamente

Puede que otra app esté cambiando la frecuencia de muestreo del hardware. Para que Curve la fuerce de nuevo, activa Always enforce sample rate en [Audio Settings](audio-settings.md).

## La barra de estado indica Released while idle

Release audio interface when idle está activado y Curve ha liberado la interfaz porque no sonaba nada. Vuelve a tomarla cuando empieza a sonar algo. Consulta [Ajustes de audio y dispositivos](audio-settings.md).

## Un plug-in sigue procesando cuando está omitido

Algunos plug-ins tienen su propio bypass, que es el que usa el botón de omisión de su nodo, pero no responden a él. El botón muestra entonces el plug-in como omitido mientras sigue procesando. Haz clic con el botón derecho en el nodo y selecciona Use Curve's Bypass: Curve omitirá entonces el plug-in por sí mismo. Consulta [Menú del nodo](editor.md).

## El audio cruje con un preset pesado

Haz clic derecho en el fondo del editor y selecciona Show Processing Load para ver qué plug-ins consumen más. Comprueba que Multi-Core Processing esté en Automatic en Preferences. Reparte entre núcleos los plug-ins de ramas separadas, pero los plug-ins que van uno tras otro en una cadena siguen turnándose en un núcleo, así que una cadena larga de plug-ins pesados puede seguir siendo demasiado. Un tamaño de búfer mayor en [Audio Settings](audio-settings.md) da más tiempo a cada plug-in, a costa de latencia. Consulta [Ver cuánto consume cada nodo](editor.md).

## Un plug-in cruje o se bloquea solo con Multi-Core Processing

Algunos plug-ins antiguos no funcionan cuando dos copias suyas se ejecutan a la vez. Haz clic derecho en el nodo del plug-in y selecciona Exclude from Multi-Core Processing, que mantiene todas sus copias en un núcleo. Si eso no ayuda, pon Multi-Core Processing en Off en Preferences.

## No sé qué causa los chasquidos, los cortes o la latencia

En Preferences, activa Record audio diagnostics for 24 hours, usa Curve hasta que ocurra el problema y anota la hora. Haz clic en Show Log in Finder para ver el registro. Indica cada bloque que Curve no terminó a tiempo y los plug-ins que más tardaron, cada vez que macOS llamó tarde a Curve, cada vez que el [loopback](loopback.md) se quedó sin datos, la latencia de la interfaz y de cada plug-in, y cómo se repartió el trabajo entre los núcleos. Si no aparece nada a esa hora, Curve iba al día: revisa los propios plug-ins, la interfaz y sus cables, y otras apps.

El registro se queda en tu Mac a menos que se lo envíes a alguien. Contiene los nombres de tus dispositivos de audio, presets y plug-ins, pero no contiene audio. Si informas de un problema, adjunta el registro e indica cuándo ocurrió.

## Un plug-in no se desactiva con Bypass Effects

Bypass Effects solo omite los efectos. Las fuentes de audio, como los instrumentos, Player y Looper, y los Meter siguen funcionando, ya que omitirlos solo los dejaría en silencio. Para desactivar uno, usa su propio interruptor.

## Los AirPods no cambian automáticamente

Comprueba si hay algo conectado a un nodo Audio Input en tu preset. macOS no cambia los AirPods mientras Curve tiene abierta una entrada de audio, así que desconéctala si no la necesitas. Para oír lo que reproduce tu Mac, usa en su lugar el nodo Interface Loopback (In). Si necesitas Audio Input con un dispositivo virtual como BlackHole, selecciona Settings > Preferences... y activa Release audio interface when idle. Consulta [Ajustes de audio y dispositivos](audio-settings.md).

## Las teclas de volumen no cambian el volumen de Curve

- Comprueba que Volume Keys, en la pestaña Keyboard de Settings > Preferences..., no esté en Off.
- Si la pestaña Keyboard muestra Allow Accessibility Access..., haz clic en ello y activa Curve en Accesibilidad. Si Curve ya está activado ahí, desactívalo y vuelve a activarlo.
- Con When macOS Can't Control the Interface's Volume, macOS se queda con las teclas si puede ajustar el volumen de los canales por los que suena Curve, o si la salida de macOS no es la interfaz de salida de Curve. Activa Force macOS system output to this interface en Audio Settings, o selecciona Always. Consulta [Atajos de teclado](keyboard-shortcuts.md).
- Con Control Interface Loopback Volume, Curve solo usa las teclas mientras el preset tiene un nodo Interface Loopback (In) conectado. Consulta [Loopback](loopback.md).

## Curve no responde a mi controlador MIDI

Comprueba que el controlador esté activado en las entradas MIDI de Audio Settings y que la asignación se haya guardado con el preset. Consulta [Control MIDI](midi-control.md).

## Nada de esto ayuda

Pregunta en el [Curve Forum](https://tomderham.github.io/curve/forum/). También está en el menú Settings, como Curve Forum. Explica qué ocurrió, qué versiones de Curve y macOS tienes, y qué interfaz de audio y plug-ins usas. Cualquiera puede leer el foro. Para escribir necesitas una cuenta gratuita.
