# El panel de la barra de menús

Haz clic en el icono de Curve en la barra de menús para abrir el panel. Desde él cambias de preset, activas y desactivas plug-ins y eliges la salida de Curve sin abrir el editor. Para cerrarlo, haz clic en cualquier lugar fuera de él o pulsa Esc.

![El panel de la barra de menús, con presets, presets de máster, plug-ins y salida](images/menu-bar-panel@2x.png)

Si prefieres el menú sencillo que abrían desde el icono las versiones anteriores de Curve, selecciona Settings > Preferences..., luego la pestaña Menu Bar, y activa Use legacy menu.

## Cabecera

La cabecera muestra la interfaz de salida y su frecuencia de muestreo. Sitúa el puntero sobre ella para ver el tamaño de búfer y la latencia de los plug-ins. Si Curve ha liberado la interfaz mientras no suena nada, indica Released while idle. Consulta [AirPods y cambio automático](audio-settings.md). Si algo impide que Curve oiga su entrada o el loopback, por ejemplo que macOS no le permita usar el micrófono, un aviso bajo la cabecera lo indica, con un botón que abre lo que lo soluciona.

Haz clic en el engranaje para abrir el menú Settings: Audio Settings..., Plug-in Manager, Preferences..., Restore Window Layout, Lock Plug-in Windows for This Preset, Curve Help, Curve Forum, About Curve y Quit Curve.

## Presets

Tus presets aparecen en orden alfabético, y cada grupo de [escenas](presets.md) está junto en una misma tarjeta, marcada con su color en el borde. El preset actual tiene una marca de verificación. Haz clic en un preset para cambiar a él.

La tecla que aparece junto a cada preset lo selecciona mientras el panel está abierto. Haz clic con el botón derecho en un preset y selecciona Key para asignarle una tecla propia. Consulta [Cambiar de preset con el teclado](keyboard-shortcuts.md).

Cuando el preset actual tiene cambios sin guardar, el encabezado indica Presets • modified. Haz clic en Save... para guardarlo. Consulta [Presets](presets.md).

## Máster (Master)

Mientras el preset actual tiene un nodo Master, una columna Master junto a tus presets muestra tus presets de máster. El actual tiene una marca de verificación. Haz clic en uno para cambiar el máster a él. Un punto naranja junto al encabezado indica que el preset de máster tiene cambios sin guardar. Consulta [El máster](master.md).

## Herramientas (Tools)

Desactivado por defecto. Actívalo en la pestaña Menu Bar de Preferences. Si el preset tiene herramientas, como Transport o Score Viewer, hay un botón para cada una. Está iluminado mientras la ventana de la herramienta está abierta. Haz clic en él para abrir o cerrar la ventana. Para excluir una, haz clic con el botón derecho en su chip en el editor y desactiva Show in Menu Bar Panel. Consulta [Curve Plug-ins](curve-plugins.md).

## Plug-ins

Los plug-ins del preset actual aparecen con un interruptor para activar o desactivar cada uno y un botón para abrir o cerrar su ventana. Los plug-ins omitidos y silenciados aparecen atenuados, y los silenciados lo indican. Un plug-in Meter muestra su nivel. Haz clic en la flecha que tiene al lado para ver sus lecturas, tal como las muestra su ventana. Un Tuner muestra la nota que oye y un punto que indica cuánto se desvía. Haz clic en la flecha que tiene al lado para ver una aguja y las cuerdas, y usa su interruptor para silenciar la salida mientras afinas.

Mientras el preset tenga un nodo Master, los plug-ins del [máster](master.md) también pueden aparecer, bajo un título Master después de los del preset. No aparecen a menos que lo pidas: en el editor del máster, haz clic con el botón derecho en el nodo de un plug-in y elige Show in Menu Bar Panel. Bypass Effects no los omite.

Haz clic con el botón derecho en un plug-in para ver más opciones: abrir o cerrar su ventana, Keep Window on Top (consulta [Ventanas de plug-ins](editor.md)), Bypass, Mute o Hide from Menu Bar Panel. Para volver a mostrar un plug-in oculto, haz clic con el botón derecho en su nodo en el editor y selecciona Show in Menu Bar Panel.

Haz clic en Bypass Effects para omitir todos los efectos del preset a la vez y comparar con y sin ellos. Las fuentes de audio, como los instrumentos, Player y Looper, siguen funcionando, igual que los Meter, los Tuner y Chords. Haz clic en Turn Effects On para volver a activarlos. Esto no modifica el preset.

## Tempo

Desactivado por defecto. Actívalo en la pestaña Menu Bar de Preferences. Muestra el tempo del preset, en el que puedes hacer clic para escribirlo, el compás, Tap y Play/Stop para el transporte. Consulta [Tempo y transporte](editor.md).

## Salida (Output)

Estos controles se aplican a todo lo que reproduce Curve, en todos los presets:

- **Mono:** mezcla cada par de salidas en mono.
- **Dim:** baja la salida de Curve 20 dB.
- **Mute:** silencia la salida de Curve.

Siguen activados hasta que los desactivas, y la barra de estado del editor indica cuándo hay alguno activado. También puedes asignarlos a un controlador MIDI. Consulta [Control MIDI](midi-control.md).

El deslizador ajusta el volumen propio de la interfaz de salida, como hace el menú de volumen de macOS. Si la interfaz no tiene un volumen que macOS pueda ajustar, el control deslizante ajusta en su lugar el volumen propio de Curve. Para que las teclas de volumen de tu teclado ajusten también el volumen de Curve, actívalas en Volume Keys, en la pestaña Keyboard de Settings > Preferences.... Consulta [Ajustar el volumen de Curve con las teclas de volumen](keyboard-shortcuts.md). Si no hay ningún volumen que pueda ajustar, no se muestra. El medidor de la derecha muestra el nivel de salida de Curve.

## Pie

- **Show Editor:** abre el editor. Si ya está abierto, el botón lo oculta, o lo trae al frente si está detrás de otras ventanas o en otro Space.
- **Hide Plug-in Windows:** oculta a la vez las ventanas de plug-ins abiertas del preset, y Show Plug-in Windows las vuelve a mostrar. Consulta [Ventanas de plug-ins](editor.md).

Cuando Curve está en el Dock, también puedes hacer clic con el botón derecho en su icono para ver los mismos dos comandos.

## Personalizar el panel

Selecciona Settings > Preferences... y luego la pestaña Menu Bar:

| Elemento | Qué hace | Valor predeterminado |
|---|---|---|
| Use legacy menu | Al hacer clic en el icono de la barra de menús se abre el menú de Curve en lugar del panel. | Desactivado |
| Menu Bar Panel Shows | Elige qué secciones mostrar: Tools, Plug-ins, Output controls, Output volume, Output level meter y Tempo and transport. | Todas excepto Tools y Tempo and transport |
| Panel Background | Frosted (same as macOS menus), Liquid Glass, que sigue el ajuste de Liquid Glass de Ajustes del Sistema > Aspecto, o Solid. | Frosted |
| Panel Appearance | Follow System, Light o Dark. | Follow System |
