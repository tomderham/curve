# Primeros pasos con Curve

Curve necesita macOS Sonoma 14.2 o posterior, en Apple silicon o Intel.

## Instalar Curve

1. Descarga Curve desde la [última versión publicada](https://github.com/tomderham/curve/releases/latest/download/Curve_Installer.dmg).
2. Abre la imagen de disco y arrastra `Curve.app` a la carpeta Aplicaciones que aparece a su lado.
3. Abre Curve desde tu carpeta Aplicaciones. Si lo abres desde la imagen de disco, Curve se ofrece a moverse allí: haz clic en Move to Applications.

Curve se ejecuta en la barra de menús. La ventana del editor se abre la primera vez que lo usas. A partir de entonces, Curve se inicia sin ventanas abiertas, y solo aparece en el Dock mientras el editor o la ventana de algún plug-in están abiertos.

Haz clic en el icono de Curve en la barra de menús para abrir el [panel de la barra de menús](menu-bar-panel.md), desde donde cambias de preset y abres el editor. El menú de Curve es el icono de menú de la parte superior izquierda de la ventana del editor. Los elementos de ajustes, como Audio Settings... y Preferences..., están en su submenú Settings y en el menú del engranaje de la parte superior derecha del panel.

## Buscar plug-ins

Omite este paso si solo quieres usar los plug-ins integrados de macOS, como AUNBandEQ, o [los plug-ins propios de Curve](curve-plugins.md).

La primera vez que se abre, Curve ofrece escanear los plug-ins que ya hay en tu Mac: haz clic en Scan Now. Para escanear más tarde, o de nuevo:

1. Selecciona Settings > Plug-in Manager.
2. Haz clic en Scan for New Plug-ins. Busca plug-ins AU, VST3 y LV2, y omite los formatos de los que no haya ninguno instalado. Esto puede tardar un rato, y es posible que macOS te pida permitir que Curve acceda a las carpetas que usan los plug-ins.
3. Cierra la ventana.

More..., a su lado, ofrece las demás opciones, como vaciar la lista. En Plug-in Formats, desmarca un formato que no uses, por ejemplo VST3 si solo usas plug-ins AU: sus plug-ins se quitan de la lista y las búsquedas lo omiten. Los presets que usen alguno lo siguen cargando, y los AU integrados de macOS se mantienen siempre. Vuelve a marcarlo para buscarlo.

Cuando se instalan, actualizan o eliminan plug-ins, incluso con Curve en ejecución, Curve pregunta si quieres actualizar la lista, para que no quede desactualizada. Haz clic en Update List para buscar solo los que cambiaron. Si alguno es un plug-in que has usado desde que se abrió Curve, Curve te ofrece después reiniciarse, porque macOS sigue ejecutando la versión que cargó primero hasta que Curve se cierra. Para que deje de preguntar, desmarca Ask When Plug-ins Change en More....

## Elegir tus dispositivos de audio

1. Selecciona Settings > Audio Settings...
2. Selecciona la interfaz de salida y, salvo que uses [loopback](loopback.md), la interfaz de entrada. Mientras no haya interfaz de salida, la barra de estado en la parte inferior del editor indica No audio interface: haz clic para abrir Audio Settings.
3. Selecciona los canales que quieras, además de la frecuencia de muestreo y el tamaño de búfer.
4. Si usas MIDI, selecciona tus interfaces MIDI.
5. Cierra la ventana.

## Crear tu primer preset

Un preset es una cadena de nodos conectados en el editor. Si el editor no está abierto, haz clic en Show Editor en la parte inferior del panel de la barra de menús.

1. Verás los nodos Audio Input, Interface Loopback (In) y Audio Output, con pines grises para los canales que activaste.
2. Haz clic con el botón derecho en el fondo del editor y selecciona un plug-in. Su nodo aparece con las entradas arriba y las salidas abajo. O haz clic en el + de la parte superior izquierda del editor y busca uno.
3. Arrastra desde un pin gris del nodo de entrada hasta un pin de entrada del plug-in.
4. Arrastra desde los pines de salida del plug-in hasta el nodo Audio Output.
5. Haz doble clic en el nodo del plug-in para abrir su ventana y ajustarlo.
6. Selecciona Save As Preset... en el menú de Curve y ponle un nombre al preset.

Esto es todo lo que necesita un preset. Si quieres la misma corrección de auriculares o altavoces, u otros plug-ins, después de cada preset, más adelante puedes conectar tus presets a un nodo Master en lugar de directamente a Audio Output. Consulta [El máster](master.md).

Si un preset no usa el nodo Interface Loopback (In), elimínalo o, al menos, deja sus pines sin conectar. De lo contrario, puede silenciar tu audio.

Ten cuidado con los enrutamientos poco habituales. Curve tiene cierta protección frente a bucles de realimentación, pero una mala configuración aún puede dañar el equipo o tu audición.

## Terminar la configuración

- La primera vez que se abre, Curve pregunta si debe abrirse al iniciar sesión. Para cambiarlo más tarde, selecciona Settings > Preferences... y activa o desactiva Open at Login.
- La búsqueda automática de actualizaciones está activada por defecto. Para desactivarla, selecciona Settings > Preferences... y desactiva Auto-Check for App Updates.

## Siguientes pasos

- [El panel de la barra de menús](menu-bar-panel.md)
- [Presets](presets.md)
- [El máster](master.md)
- [EQ y corrección para auriculares](eq-and-autoeq.md)
- [Loopback y audio del sistema](loopback.md)
