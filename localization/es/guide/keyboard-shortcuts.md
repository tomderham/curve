# Atajos de teclado

## Abrir el panel de la barra de menús desde cualquier lugar

El atajo global abre el [panel de la barra de menús](menu-bar-panel.md), o el menú de Curve si usas el menú clásico, incluso cuando otra app está en primer plano. Está desactivado hasta que lo configures.

1. Selecciona Settings > Preferences..., luego la pestaña Keyboard, y haz clic en Change... junto a Global Menu Shortcut.
2. Haz clic en Record Shortcut y pulsa una combinación de teclas que incluya Comando, Opción o Control. Pulsa Esc para cancelar.
3. Haz clic en Save.

Haz clic en Reset to Default para usar ⌥⇧C, o en Disable para desactivar el atajo.

## Mostrar u ocultar las ventanas de plug-ins desde cualquier lugar

El Plug-in Windows Shortcut muestra u oculta a la vez las ventanas de plug-ins del preset actual, incluso cuando otra app está en primer plano. Está desactivado hasta que lo configures: haz clic en Change... junto a Plug-in Windows Shortcut en la pestaña Keyboard y graba un atajo como se indica arriba. No tiene valor predeterminado. Consulta [Ventanas de plug-ins](editor.md).

## Restaurar el diseño de ventanas desde cualquier lugar

El Window Layout Shortcut vuelve a dejar las ventanas de plug-ins del preset actual como las tiene su diseño de ventanas, incluso cuando otra app está en primer plano. Está desactivado hasta que lo configures: haz clic en Change... junto a Window Layout Shortcut en la pestaña Keyboard y graba un atajo como se indica arriba. No tiene valor predeterminado. Consulta [Ventanas de plug-ins](editor.md).

## Ajustar el volumen de Curve con las teclas de volumen

Algunas interfaces de audio no tienen un control de volumen que macOS pueda usar, así que las teclas de volumen del teclado no hacen nada. Curve puede usar esas teclas para ajustar su propio volumen de salida.

1. Selecciona Settings > Preferences... y luego la pestaña Keyboard. Ajusta Volume Keys en When macOS Can't Control the Interface's Volume.
2. Cuando macOS lo pida, da a Curve acceso de Accesibilidad en Ajustes del Sistema > Privacidad y seguridad > Accesibilidad. Curve lo necesita para captar las teclas.

Curve muestra entonces su propio indicador de volumen bajo el icono de Sonido de la barra de menús, como hace macOS.

- Las teclas de volumen avanzan en 16 niveles, como en macOS. Mantén pulsadas Mayúsculas y Opción junto con una tecla de volumen para pasos más finos.
- La tecla de silencio desactiva y vuelve a activar la salida de Curve.

Curve solo usa las teclas mientras la salida de macOS es la interfaz de salida de Curve y macOS no puede ajustar el volumen de los canales por los que suena Curve. Esto incluye las interfaces sin ningún control de volumen y las interfaces cuyo control de volumen de macOS solo abarca algunos de sus canales, no los que usa Curve. En los demás casos, las teclas funcionan como siempre en macOS. Para que las teclas ajusten siempre el volumen de Curve, selecciona Always.

Por defecto, el volumen de Curve se aplica a todo lo que sale de Curve, después de tus plug-ins. Para ajustar solo el volumen del audio de macOS y de otras apps, selecciona Control Interface Loopback Volume en el menú bajo Volume Keys. Así las teclas solo bajan el nodo [Interface Loopback (In)](loopback.md), de modo que el audio de Audio Input y de los plug-ins de instrumento de Curve mantiene su nivel. Si el preset no tiene un nodo Interface Loopback (In) conectado, las teclas funcionan como siempre en macOS. Selecciona Control Curve's Output Volume para volver.

El volumen de Curve se aplica cuando las teclas lo ajustan, y cuando la interfaz no tiene un volumen que macOS pueda ajustar, ya que entonces lo ajusta el control deslizante del [panel de la barra de menús](menu-bar-panel.md). En los demás casos, Curve suena a nivel completo. Curve lo recuerda al salir. Al volumen máximo, el audio no se modifica.

Para ocultar el indicador, desactiva Show Volume Overlay en la pestaña Keyboard.

## Cambiar de preset con el teclado

Mientras el panel de la barra de menús o el menú de Curve están abiertos, pulsa una tecla para seleccionar un preset. La tecla aparece junto a cada preset.

| Presets | Teclas |
|---|---|
| 1 a 10 | 1 a 0 |
| 11 a 20 | Opción con 1 a 0 |
| 21 a 30 | Mayúsculas con 1 a 0 |

Por ejemplo, pulsa el atajo global y luego 2 para cambiar a tu segundo preset desde cualquier app.

Por defecto, las teclas recorren la lista en el orden en que el panel muestra los presets, así que la tecla de un preset cambia al añadir o renombrar presets. Para dar a un preset una tecla propia, haz clic con el botón derecho en él en el panel de la barra de menús o en la ventana Save Preset, selecciona Key y elige una tecla. Los demás presets toman las teclas que quedan. Selecciona Automatic, from Its Place in the List para volver. Para ver y asignar las teclas de todos los presets en una sola lista, selecciona Settings > Preferences..., luego la pestaña Keyboard, y haz clic en Keys... junto a Preset Keys.

## En el editor

| Tecla | Acción |
|---|---|
| ⌘N | Nuevo preset, o un nuevo preset de máster mientras editas el máster |
| ⌘S | Guardar el preset, o el preset de máster, con su propio nombre |
| ⇧⌘S | Save As Preset..., o Save Master Preset As... |
| Esc | Volver del máster al preset |

## En el editor durante MIDI Learn o el recorte

| Tecla | Acción |
|---|---|
| Esc | Terminar MIDI Learn o terminar de recortar una ventana de plug-in |
| Suprimir | Eliminar la asignación del control seleccionado, durante MIDI Learn |

Esc o Retorno también terminan el recorte en la propia ventana del plug-in, salvo que el plug-in use esa tecla. Consulta [Ventanas de plug-ins](editor.md).
