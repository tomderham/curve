# Referencia de ajustes

El menú Settings es el engranaje de la parte superior derecha del [panel de la barra de menús](menu-bar-panel.md) y el submenú Settings del menú de Curve, en la parte superior izquierda del editor.

| Elemento | Qué hace |
|---|---|
| Audio Settings... | Elige los dispositivos de audio y MIDI. Consulta [Ajustes de audio y dispositivos](audio-settings.md). |
| Plug-in Manager | Busca y gestiona plug-ins. Consulta [Primeros pasos](getting-started.md). |
| Preferences... | Abre la ventana Preferences, descrita más abajo. |
| Restore Window Layout | En el menú del panel. Vuelve a dejar las ventanas de plug-ins del preset como las tiene su diseño. Consulta [Diseños de ventanas](editor.md). |
| Lock Plug-in Windows for This Preset | En el menú del panel. Bloquea en su sitio las ventanas de plug-ins del preset. Consulta [Ventanas de plug-ins](editor.md). |
| Curve Help | Abre esta guía. |
| Curve Forum | Abre el Curve Forum en el navegador, para pedir ayuda, compartir presets y proponer ideas. |
| About Curve | Muestra la versión y los detalles de la licencia. |
| Quit Curve | Cierra Curve y detiene su procesamiento de audio. |

## Preferencias (Preferences)

La ventana Preferences tiene cinco pestañas. Puede quedarse abierta mientras usas Curve.

### General

| Elemento | Qué hace | Valor predeterminado |
|---|---|---|
| Open at Login | Inicia Curve al iniciar sesión. | |
| Prevent macOS from automatically sleeping | Impide que tu Mac entre en reposo por inactividad mientras el audio de Curve está en marcha. | Desactivado |
| Release audio interface when idle | Libera la interfaz tras 5 segundos de silencio, para que los AirPods puedan cambiar automáticamente aunque tu preset use una entrada de audio virtual. Consulta [Ajustes de audio](audio-settings.md). | Desactivado |
| Protect against sudden loud output | Justo después de una interrupción del audio, mantiene la salida de Curve más o menos al volumen que tenía antes y la silencia un momento si sigue mucho más alta, como ocurre con un acople. No puede detenerlo todo al instante, así que usa un volumen razonable, sobre todo con auriculares. | Activado |
| Show plug-in windows on all Spaces | Muestra las ventanas de plug-ins en todos los Spaces, en lugar de solo en el que están. | Desactivado |
| Show Dock Icon | Never, While a Window Is Open o Always. While a Window Is Open incluye el editor y las ventanas de plug-ins, también las ocultas. Con icono en el Dock, Curve también aparece en el selector de Comando-Tab, y al hacer clic en el icono sus ventanas de plug-ins pasan al frente, mostrándose si estaban ocultas, junto con el editor si está abierto. Si no hay ninguna ventana abierta, abre el editor. Haz clic con el botón derecho en el icono para ver los botones del editor y de las ventanas de plug-ins de la parte inferior del panel de la barra de menús. | While a Window Is Open |
| Multi-Core Processing | Automatic u Off. Cuando un preset es pesado, Automatic procesa a la vez, en otros núcleos, los plug-ins de ramas separadas: por ejemplo, instrumentos con sus propios efectos. Los plug-ins que van uno tras otro en una cadena siguen turnándose en un núcleo. Off lo procesa todo en un núcleo. Consulta [Ver cuánto consume cada nodo](editor.md). | Automatic |
| When a preset's plug-in windows are locked: Title bars show | Only the Name: la barra de título de cada ventana bloqueada muestra su nombre, sin los botones, así que las ventanas se quedan como se ordenaron. Nothing: las ventanas de plug-ins bloqueadas solo muestran el plug-in. Consulta [Ventanas de plug-ins](editor.md). | Only the Name |
| When a preset's plug-in windows are locked: Show a backdrop behind them | Cubre el escritorio detrás de las ventanas de plug-ins bloqueadas. | Activado |
| Unsaved changes to current preset: Save when Curve quits and restore on re-open | Conserva los cambios sin guardar del preset cargado, incluidos los ajustes de los plug-ins, y los restaura la próxima vez que se abre Curve. El archivo del preset no cambia salvo que lo guardes, y los cambios se descartan si se carga otro preset. Curve pregunta antes de restaurarlos si no se cerró correctamente, si se le pidió abrir otro preset o si la interfaz en uso tiene otro preset predeterminado. | Activado |
| Unsaved changes to current preset: Save backup every 5 minutes and restore on re-open after unexpected quit | También los guarda mientras Curve funciona, para poder restaurarlos tras un fallo. Algunos plug-ins detienen brevemente su audio mientras se guardan sus ajustes. | Desactivado |
| Auto-Check for App Updates | Busca nuevas versiones automáticamente. | Activado |
| Check for Updates... | Busca una nueva versión ahora. | |
| Record audio diagnostics for 24 hours | Registra cómo funciona el audio, para ayudar a encontrar la causa de chasquidos, cortes o latencia. Se desactiva solo a las 24 horas. Show Log in Finder muestra el archivo. Consulta [Solución de problemas](troubleshooting.md). | Desactivado |

### Barra de menús (Menu Bar)

| Elemento | Qué hace | Valor predeterminado |
|---|---|---|
| Use legacy menu | Al hacer clic en el icono de la barra de menús se abre el menú de Curve en lugar del panel. | Desactivado |
| Menu Bar Panel Shows | Qué secciones muestra el panel: Tools, Plug-ins, Output controls, Output volume, Output level meter y Tempo and transport. | Todas excepto Tools y Tempo and transport |
| Panel Background | Frosted (same as macOS menus), Liquid Glass, que sigue el ajuste de Liquid Glass de Ajustes del Sistema > Aspecto, o Solid. | Frosted |
| Panel Appearance | Follow System, Light o Dark. | Follow System |

Consulta [El panel de la barra de menús](menu-bar-panel.md).

### Archivos (Files)

| Elemento | Qué hace | Valor predeterminado |
|---|---|---|
| Recordings | Dónde guarda Audio Recorder las grabaciones y dónde Looper propone primero guardar los loops. | Escritorio |
| Scores | Dónde busca primero Score Viewer cuando abres una partitura. | Documentos |
| Backing Tracks | Dónde busca primero Player cuando añades pistas. | Música |
| Impulse Responses | Dónde busca primero IR Loader cuando abres una IR, y las IR que recorre mientras no hay ninguna abierta. | Documentos |
| NAM Models | Dónde busca primero NAM Loader cuando abres un modelo, y los modelos que recorre mientras no hay ninguno abierto. | Documentos |

Haz clic en Choose... para elegir una carpeta. Si una carpeta elegida ya no existe, Curve usa la predeterminada. Consulta [Curve Plug-ins](curve-plugins.md).

### Teclado (Keyboard)

| Elemento | Qué hace | Valor predeterminado |
|---|---|---|
| Volume Keys | Permite que las teclas de volumen del teclado ajusten el volumen de salida de Curve, o solo el volumen de Interface Loopback (In), en interfaces sin control de volumen propio. Consulta [Atajos de teclado](keyboard-shortcuts.md). | Desactivado |
| Show Volume Overlay | Muestra el volumen de Curve bajo el icono de Sonido de la barra de menús cuando las teclas de volumen lo cambian. | Activado |
| Global Menu Shortcut | Define una combinación de teclas que abre el panel de la barra de menús desde cualquier lugar. Consulta [Atajos de teclado](keyboard-shortcuts.md). | Desactivado |
| Plug-in Windows Shortcut | Define una combinación de teclas que muestra u oculta las ventanas de plug-ins del preset desde cualquier lugar. | Desactivado |
| Window Layout Shortcut | Define una combinación de teclas que vuelve a dejar las ventanas de plug-ins del preset como las tiene su diseño de ventanas, desde cualquier lugar. | Desactivado |
| Preset Keys | Haz clic en Keys... para ver la tecla que selecciona cada preset mientras el panel o el menú de Curve están abiertos, y asignar a los presets teclas propias. Consulta [Atajos de teclado](keyboard-shortcuts.md). | Automático |

### MIDI

| Elemento | Qué hace | Valor predeterminado |
|---|---|---|
| Program Change Selects Preset | Los cambios de programa de un controlador cargan presets. Consulta [Control MIDI](midi-control.md). | Desactivado |
| Program Numbers... | Da a los presets números de programa propios. | Automático |
| Next Preset Control, Previous Preset Control | Botones de un controlador que recorren los presets. | |
| Clear Preset Controls | Elimina ambas asignaciones de botones. | |
| Show/Hide Windows, Restore Layout, Mono, Dim, Mute Output | Botones de un controlador que muestran u ocultan las ventanas de plug-ins, las vuelven a dejar como las tiene el diseño de ventanas o accionan los interruptores de salida de Curve. Consulta [Controles para toda la app](midi-control.md). | |
| Next Master, Previous Master | Botones de un controlador que cambian al [preset de máster](master.md) siguiente o anterior. | |

Las asignaciones MIDI propias del preset cargado están en MIDI Mappings..., en el menú del editor. Consulta [Control MIDI](midi-control.md).
