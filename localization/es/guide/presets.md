# Presets

Un preset guarda un grafo completo: sus plug-ins y ajustes, conexiones, enrutamiento de canales de audio y asignaciones MIDI. Cambiar de preset te permite modificar los ajustes de los mismos plug-ins, pasar a otros plug-ins o cambiar el enrutamiento de canales.

## Guardar un preset

1. Haz clic en Save... en el [panel de la barra de menús](menu-bar-panel.md), o selecciona Save As Preset... en el menú de Curve. En el editor, pulsa ⇧⌘S.
2. Escribe un nombre y haz clic en Save.

Los cambios no se guardan automáticamente en el preset. Usa Save As Preset... siempre que quieras conservarlos. Mientras el preset actual tiene cambios sin guardar, el encabezado Presets del panel indica modified. El título del editor dice entonces Edited tras el nombre del preset, con un punto en su botón de cerrar. Cuenta cualquier cambio, también los ajustes de un plug-in, a mano o por MIDI, y ponerlo en bypass o silenciarlo. No cuenta el punto en el que está un Player, Score Viewer o Loop Player. Algunos plug-ins de terceros no comunican todos los cambios hechos en su propia ventana, así que puede que no se marquen hasta que Curve se abra de nuevo, pero se guardan con el preset.

En el editor, pulsa ⌘S o selecciona Save en el menú del editor para guardar el preset actual con su propio nombre. Una [escena](#escenas) abre en su lugar la ventana Save Preset, que indica qué otras escenas actualiza el guardado.

⌘S no guarda dónde están las ventanas de tus plug-ins a menos que lo confirmes. El preset conserva el diseño de ventanas que ya tiene, así que las ventanas que hayas abierto o movido un momento no cambian cómo se abrirá la próxima vez. Para guardar las ventanas tal como están ahora, haz clic en el botón de diseño de ventanas, junto al candado de la barra superior del editor, y selecciona Save Window Layout to, seguido del nombre del preset. Si difieren del diseño guardado, el botón tiene un punto, y ⌘S te pregunta si quieres guardar también el diseño. Si eliges Save Preset Only, Curve no vuelve a preguntar hasta que cargues de nuevo el preset. O usa Save As Preset... y marca Save window layout: ya está marcado cuando guardas con un nombre nuevo, pero no cuando sobrescribes el preset actual. Consulta [Diseños de ventanas](editor.md#diseños-de-ventanas).

Por defecto, si sales de Curve con cambios sin guardar, los conserva y los restaura al volver a abrirse, sin modificar el archivo del preset. Cargar otro preset los descarta. También puedes hacer que Curve haga una copia de seguridad cada 5 minutos, para poder restaurarlos tras un cierre inesperado. Consulta [Referencia de ajustes](settings.md).

## Cambiar un preset existente

1. Carga el preset haciendo clic en él en el panel de la barra de menús.
2. Haz tus cambios.
3. Selecciona Save As Preset..., elige el nombre existente y confirma que quieres sustituirlo. O, en el editor, pulsa ⌘S.

## Cambiar de preset

Tus presets aparecen en el [panel de la barra de menús](menu-bar-panel.md), por orden alfabético, con cada grupo de escenas junto, y el actual tiene una marca de verificación. Haz clic en uno para cambiar a él de inmediato. Curve no pregunta antes, así que guarda los cambios que quieras conservar antes de cambiar. También aparecen en el menú de Curve.

Mientras Curve es la app activa, por ejemplo con una ventana de plug-in delante, el nombre del preset cargado aparece en la barra de menús de macOS, justo después de Curve. Haz clic en él y elige Show Presets para abrir lo que abre el icono de la barra de menús, el panel o su menú, donde puedes cambiar, o Show Editor. Un preset que aún no se ha guardado aparece como Untitled. La ventana [Transport](tools-and-playback.md#transport) también muestra el nombre, algo útil en una disposición de directo. Mientras el preset tiene un nodo Master, ambos muestran también el nombre del preset de máster, después de un punto.

También puedes cambiar de preset [con el teclado](keyboard-shortcuts.md) o [desde un controlador MIDI](midi-control.md). Para cargar directamente un archivo de preset, arrástralo a la ventana del editor.

## Empezar un preset nuevo

Para empezar de nuevo, haz clic en el icono de menú de la parte superior izquierda de la ventana del editor y selecciona New Preset, o pulsa ⌘N en el editor. Elige con qué empieza el nuevo preset:

- **Blank**: Audio Input, Interface Loopback (In) y Audio Output, sin conectar, así que no hay sonido hasta que los conectes.
- **Blank, with Master**: lo mismo, con un nodo Master en lugar de Audio Output, para un preset que envía al [máster](master.md). Ya está seleccionado si el preset actual lo hace.
- **System Sound with EQ**: Interface Loopback (In) a través de un Parametric EQ hacia Audio Output, para corregir lo que reproduce tu Mac según tus auriculares o tu sala. El sonido de tu Mac pasa por Curve en cuanto se crea, y se abre la ventana del EQ para que lo ajustes. Consulta [EQ y corrección para auriculares](eq-and-autoeq.md).

Se sustituyen todos los nodos del grafo actual. Salvo que solo tenga los nodos con los que empieza un preset nuevo, Curve te avisa, porque los ajustes cambiados en la ventana de un plug-in no se registran como cambios. Selecciona Save As Preset... para guardar antes la configuración actual, o Discard and Create.

## Escenas

Si varios presets tienen partes en común, puedes convertirlos en escenas. Por ejemplo, un equipo de guitarra podría tener escenas para los sonidos limpio, crunch y solista de una canción, con el mismo amplificador y los mismos pedales, pero con distintos pedales activados o ajustados de otra forma. O las escenas de un concierto podrían compartir una guitarra, un piano y un sintetizador, y en cada una sonar uno distinto. Las escenas comparten sus plug-ins y conexiones, así que solo tienes que hacer un cambio una vez para actualizarlas todas. Cada escena sigue en el menú de Curve como cualquier otro preset, y cambias a ella de la misma forma.

Para tener los mismos plug-ins en presets que no tienen nada más en común, usa [el máster](master.md). Lo que hay en él sigue en su sitio cambies al preset que cambies, y tiene presets propios que eliges por separado. Es adecuado para la corrección de auriculares o altavoces, una grabadora, o un piano que quieras tener a mano junto a cualquiera de tus presets. Puedes usar ambos: escenas para las partes de un equipo que cambian juntas, y el máster para lo que sigue igual.

Las escenas que comparten entre sí se marcan con el mismo color en el panel de la barra de menús, en el menú de Curve y en la ventana Save Preset.

Cambiar a otra escena es rápido: Curve no vuelve a cargar sus plug-ins, sino que ajusta cada uno como lo tiene la escena, incluidos los ajustes compartidos que hayas cambiado desde que la cargaste, así que obtienes la escena tal como se guardó. Si desde que guardaste has añadido o eliminado nodos o conexiones, o falta un plug-in, la escena se carga por completo.

Lo que cada escena guarda para sí:

- Su tempo y su compás. Consulta [Tempo y transporte](editor.md).
- Si cada nodo está omitido o silenciado. Un nodo omitido deja pasar su entrada sin cambios. Un nodo silenciado no deja pasar nada, así que corta la ruta en la que está. Consulta [Silenciar un nodo](editor.md).
- Los ajustes de los nodos configurados con Vary by Scene. Haz clic con el botón derecho en un nodo y selecciona Vary by Scene; mostrará una pequeña insignia de tarjetas apiladas.
- Su diseño de ventanas: qué ventanas de plug-ins se abren con ella, dónde están, si cada una se mantiene encima y cómo está recortada. Un nodo que añadas a una escena no se abre con las demás. Consulta [Ventanas de plug-ins](editor.md).
- Si sus ventanas de plug-ins están bloqueadas.

Todo lo demás se comparte: los demás nodos y sus ajustes, las conexiones, el enrutamiento de canales y las asignaciones MIDI. Si cambias un nodo compartido en cualquier escena y la guardas, todas las escenas reciben el cambio. Un nodo con Vary by Scene sigue compartiendo sus canales y conexiones.

Para crear una escena:

1. Carga el preset del que debe partir la nueva escena.
2. Para cada plug-in que deba ajustarse de otra forma en la nueva escena, haz clic con el botón derecho en él y selecciona Vary by Scene.
3. Haz los cambios para la nueva escena. Para dejar fuera una ruta, silencia un nodo de esa ruta.
4. Selecciona Save As Preset..., escribe un nombre nuevo, elige la opción Scene y haz clic en Save.

![La ventana Save Preset, guardando una escena nueva de un equipo de guitarra](images/save-preset@2x.png)

Antes de guardar, la ventana Save Preset indica qué otras escenas se actualizan al guardar y nombra los nodos compartidos cuyos ajustes cambiarán en ellas. Si un cambio es solo para esta escena, cancela, haz clic con el botón derecho en el nodo, selecciona Vary by Scene y vuelve a guardar. Así cada escena conserva sus propios ajustes para ese nodo. Sigue siendo una escena, y las escenas siguen compartiendo todo lo demás.

Para cambiar una escena, cárgala, haz los cambios y guárdala con el mismo nombre. Guardar sobre otra escena con la que comparte reemplaza esa escena, y sigue siendo una escena. Un nodo que añadas también aparece en las demás escenas, omitido, para que suenen igual hasta que lo actives allí. Un nodo omitido sigue dejando pasar su entrada, así que para que una ruta nueva no suene en las demás escenas, silencia allí uno de sus nodos.

Para que una escena deje de compartir con las demás, haz clic con el botón derecho en ella en la ventana Save Preset y selecciona Convert to Standalone Preset. Conserva sus ajustes actuales.

## Teclas y números de programa

Cada preset tiene una tecla que lo selecciona mientras el panel o el menú de Curve están abiertos, y un número de programa MIDI. Por defecto siguen el orden de los presets, así que cambian al añadir o renombrar presets. Para fijar la tecla de un preset, haz clic con el botón derecho en él en el panel de la barra de menús o en la ventana Save Preset y selecciona Key. Para fijar su número de programa, selecciona Settings > Preferences..., luego la pestaña MIDI, y haz clic en Program Numbers.... Consulta [Atajos de teclado](keyboard-shortcuts.md) y [Control MIDI](midi-control.md). También puedes asignar teclas a los presets en Settings > Preferences..., en la pestaña Keyboard: haz clic en Keys... junto a Preset Keys.

## Renombrar o eliminar un preset

En la ventana Save Preset, haz clic con el botón derecho en un preset para renombrarlo, moverlo a la Papelera o mostrarlo en el Finder. La tecla y el número de programa de un preset se mantienen al renombrarlo.

Los presets son archivos `.filtergraph` en `~/Library/Application Support/Curve/Presets/`, por lo que también puedes gestionarlos en el Finder.

## Compartir un preset

En la ventana Save Preset, haz clic con el botón derecho en el preset para mostrarlo en el Finder. Ese archivo es el preset completo, así que puedes enviárselo a alguien o publicarlo en el [Curve Forum](https://tomderham.github.io/curve/forum/). Para usar el de otra persona, ponlo en `~/Library/Application Support/Curve/Presets/`. Baja el volumen antes de cargarlo, ya que se hizo para otro equipo.

Un preset no incluye los plug-ins de otros fabricantes ni los archivos que usa, como respuestas de impulso, modelos NAM, partituras y pistas de acompañamiento. Indica cuáles necesita. Quien lo use tendrá que instalar los plug-ins y volver a elegir los archivos en los plug-ins que los usan.
