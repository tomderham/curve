# El editor

El editor muestra tu preset como un grafo de nodos. El audio fluye desde las salidas de cada nodo, en su parte inferior, hasta las entradas del nodo siguiente, en su parte superior. Para abrirlo, haz clic en Show Editor en el [panel de la barra de menús](menu-bar-panel.md). Para cerrarlo, haz clic en su botón de cerrar o en Hide Editor. El audio sigue funcionando en ambos casos.

La barra de estado de la parte inferior del editor da sugerencias y describe lo que haya bajo el puntero. Para un plug-in, eso incluye su fabricante y su formato, como AudioUnit o VST3. A la izquierda muestra la interfaz de salida, la frecuencia de muestreo, el tamaño de búfer y la latencia de los plug-ins, e indica cuándo están activados Mono, Dim, Mute o Bypass Effects, o cuándo Curve ha liberado la interfaz mientras no suena nada. Si algo impide que Curve oiga lo que debería, lo indica ahí en naranja: por ejemplo, que no hay interfaz de audio, o que macOS no permite a Curve usar el micrófono o grabar el audio del sistema. Haz clic para abrir lo que lo soluciona: Audio Settings, o la página de Ajustes del Sistema donde se permite a Curve. El nodo Audio Input o Interface Loopback (In) afectado aparece con un contorno naranja, y al señalarlo se indica el motivo.

## Añadir un nodo

Haz clic en el + de la parte superior izquierda del editor, o haz clic con el botón derecho en el fondo del editor y selecciona Search Plug-ins..., para buscar un plug-in por su nombre. Escribe parte de su nombre, de su fabricante o de su grupo, como reverb o Effects. Haz clic en un plug-in de la lista, o pulsa Retorno para añadir el seleccionado. Las flechas arriba y abajo recorren la lista, y Esc la cierra. Desde el +, el nodo se coloca en un espacio libre del grafo; desde el menú contextual, donde hiciste clic.

Haz clic con el botón derecho en el fondo del editor y elige entre:

- **Audio I/O:** nodos de entrada de audio, de salida de audio e Interface Loopback (In).
- **MIDI I/O:** nodos de entrada y salida MIDI.
- **Curve Plug-ins:** [los plug-ins integrados de Curve](curve-plugins.md).
- **Tus plug-ins escaneados:** aparecen debajo de esos menús, organizados por fabricante.

También puedes arrastrar un archivo de plug-in, o un [EQ y corrección para auriculares](eq-and-autoeq.md), a la ventana del editor.

## Herramientas (Tools)

Las herramientas de Curve, Transport, Score Viewer y Music Remote, no tienen audio, así que no son nodos que se conecten. Las herramientas del preset se muestran como chips en una franja bajo la barra superior. Haz doble clic en una, o en su botón de ventana, para abrir su ventana, y vuelve a hacer clic en el botón para cerrarla. Haz clic con el botón derecho para ver su menú. Consulta [Curve Plug-ins](curve-plugins.md).

## Conectar nodos

Arrastra desde un pin de un nodo hasta un pin de otro. Los pines de audio son grises y los pines MIDI son ámbar. Puedes crear la cadena que quieras.

Para dividir un sonido, conecta una salida a varias entradas: cada una recibe el mismo sonido. Para mezclar sonidos, conecta varias salidas a la misma entrada: se suman. El grafo alinea en el tiempo las entradas de un nodo, retrasando los caminos más tempranos para compensar la latencia de cualquier plug-in, de modo que los caminos paralelos siguen a tiempo al encontrarse. Lo que tocas en directo, desde Audio Input o con un instrumento MIDI, no espera a la latencia de otros sonidos, como una pista de acompañamiento que pasa por Pitch, así que no se retrasa por ella. Curve muestra entonces dos latencias de los plug-ins: la de tu sonido en directo y la más larga de los demás sonidos. Señala un plug-in para ver la latencia que añade y cuánto retraso lleva el sonido hasta ese punto de su cadena (total). Señala un Audio Output para ver con cuánto retraso le llega el sonido. Los sonidos enviados a nodos Audio Output distintos no se alinean entre sí. Para que espere, haz clic con el botón derecho en el plug-in que tiene la latencia y selecciona Delay Live Sound to Match. Para controlar una mezcla con un solo fader y un silencio, o para llevar muchas fuentes a muchos destinos a través de un solo punto, conéctalas todas a un nodo [Gain](curve-plugins.md) y conecta su salida a lo siguiente. A 0 dB deja pasar la mezcla sin cambios.

Si solo uno de los pines de una entrada estéreo está conectado, NAM Loader, IR Loader, Reverb, Digital Delay, Granular, Rotary, Resonator y Widener reproducen ese sonido en ambos lados, así que para una guitarra basta una conexión. Conecta también el otro pin para tener estéreo. Los demás plug-ins lo reproducen solo en su propio lado.

Los canales consecutivos que van entre los mismos dos nodos, como un par estéreo, se dibujan como una sola línea más gruesa que se bifurca hacia cada pin. Los canales siguen siendo independientes: no se mezcla nada. Arrastra la línea para reconectar un canal cada vez.

## Organizar nodos

Arrastra un nodo para moverlo. Los nodos se ajustan a una cuadrícula, así que los nodos alineados tienen cables rectos. Mantén pulsada Opción mientras arrastras para colocar un nodo libremente. Si lo vuelves a arrastrar sin Opción, vuelve a la cuadrícula.

Para hacer sitio en una cadena, por ejemplo para un nodo nuevo, mantén pulsada Mayúsculas mientras arrastras un nodo: los nodos a los que alimenta se mueven con él, así que el resto de la cadena conserva su separación. Vaya en el sentido que vaya la cadena, solo se mueven los nodos alimentados por sus entradas principales. Un nodo que la cadena alimenta por una entrada de sidechain, y lo que viene después de él, se queda en su sitio.

Para organizar todo el grafo según el flujo de la señal, haz clic con el botón derecho en el fondo y selecciona Tidy Up Layout. Si el grafo necesita más espacio, la ventana crece para que quepa, hasta el tamaño de tu pantalla. Undo Tidy Up restaura después tu disposición y el tamaño de la ventana, hasta que vuelvas a mover un nodo.

## Ver cuánto consume cada nodo

Haz clic derecho en el fondo y selecciona Show Processing Load. Cada nodo muestra entonces qué parte del tiempo de búfer de la interfaz de audio le lleva procesar, como cifra y como barra a lo largo de su borde inferior. Verde es menos de un cuarto, naranja menos de la mitad y rojo más. La barra de estado muestra la carga del preset, la carga de su cadena más larga, que es lo mínimo que puede consumir el preset, y en cuántos núcleos se ejecuta. Mientras editas el máster, muestra en su lugar las del máster. Selecciona Show Processing Load de nuevo para ocultarlo.

Si el audio cruje con un preset pesado, así ves qué plug-ins revisar. Con Multi-Core Processing activado, los plug-ins de ramas separadas reparten el trabajo entre núcleos, de modo que un preset puede consumir más de un núcleo, siempre que ninguna cadena por sí sola consuma más de uno. Consulta [Referencia de ajustes](settings.md).

Si los plug-ins provocan varios cortes de audio en pocos segundos, la barra de estado indica cuál consume más tiempo. Con Guitar Amp, Bass Amp, Drive y Saturation, puedes hacer clic ahí en **Set Oversampling to Low**. Con otros, elige un búfer mayor en Audio Settings o desactiva el plug-in con bypass.

## Omitir un nodo

Haz clic en el botón de encendido del nodo. Vuelve a hacer clic para reactivarlo. También puedes hacer clic con el botón derecho en el nodo y seleccionar Bypass.

Un nodo omitido deja pasar su entrada sin cambios, con un fundido de 15 ms para que no haga clic. Un plug-in que tiene su propio bypass se omite con él. Si un plug-in así sigue sonando procesado al omitirlo, haz clic con el botón derecho en su nodo y selecciona Use Curve's Bypass.

## Silenciar un nodo

Haz clic con el botón derecho en el nodo y selecciona Mute. Un nodo silenciado no deja pasar nada y no se procesa, así que corta la ruta en la que está, mientras que un nodo omitido deja pasar su entrada sin cambios. Aparece atenuado, con un contorno discontinuo y cruces rojas en sus salidas. Para quitar el silencio, haz clic en su botón de encendido o vuelve a seleccionar Mute. En las [escenas](presets.md), cada escena tiene el suyo.

## Barra superior

En la parte superior del editor están:

- **El menú de Curve**, a la izquierda.
- **El candado**, que bloquea las ventanas de plug-ins del preset. Consulta Ventanas de plug-ins, más abajo.
- **El tempo y el transporte**, más abajo.
- **Mono, Dim, Mute y el volumen**, a la derecha, como en la sección de salida del panel. Consulta [El panel de la barra de menús](menu-bar-panel.md).

## Tempo y transporte

Los controles de tempo y transporte de la barra superior del editor ajustan el tempo que siguen los plug-ins sincronizados con el tempo, como los delays, e inician y detienen el transporte para los plug-ins que tocan junto con el host, como las cajas de ritmos.

- Para ajustar el tempo, haz clic en él y escribe un valor, o haz clic en Tap al ritmo al menos dos veces.
- Para ajustar el compás, haz clic en él, junto al tempo, y elige uno, de 2/2 a 15/8. Es 4/4 salvo que elijas otro.
- Haz clic en el botón de reproducción para iniciar el transporte desde el principio del compás 1, y vuelve a hacer clic para detenerlo.

El tempo y el compás se guardan con el preset, y en las [escenas](presets.md) cada escena tiene los suyos. Los plug-ins que siguen los compases del host usan el compás, y Looper y Metronome cuentan sus tiempos en él. El transporte no se guarda y está detenido al iniciarse Curve.

## Abrir la ventana de un plug-in

Haz doble clic en el nodo o haz clic en su botón de ventana. El botón está azul mientras la ventana está abierta: vuelve a hacer clic para cerrarla.

Qué ventanas se abren al cargar el preset, incluso con el editor cerrado, y dónde, es el diseño de ventanas del preset. Consulta Diseños de ventanas, más abajo.

## Ventanas de plug-ins

Las ventanas de plug-ins de un preset pasan al frente juntas cuando se carga o cambia de escena.

- **Ocultarlas y mostrarlas juntas:** haz clic en Hide Plug-in Windows en el [panel de la barra de menús](menu-bar-panel.md), o usa el Plug-in Windows Shortcut ([Atajos de teclado](keyboard-shortcuts.md)) o un [control MIDI](midi-control.md).
- **Ordenarlas:** haz clic en el botón de diseño de ventanas, junto al candado en la barra superior del editor, y selecciona Arrange Plug-in Windows para ordenarlas en filas en su pantalla.
- **Alinearlas:** suelta una ventana a pocos puntos de estar alineada y se ajusta a la línea: pegada a la ventana de al lado, de arriba o de abajo, alineada con sus bordes, o contra los bordes de la pantalla o justo debajo de la barra de menús. Si cambias el tamaño de una ventana, los bordes que arrastraste se ajustan de la misma forma, si el plug-in admite ese tamaño. Las ventanas se alinean con su barra de título, que las ventanas bloqueadas conservan para mostrar su nombre, así que una disposición se ve igual una vez bloqueada. Si las barras de título de las ventanas bloqueadas están configuradas para no mostrar nada (Nothing), las ventanas se alinean por su contenido, así que una disposición queda a ras una vez bloqueada, y puedes meter la barra de título de una ventana bajo la ventana de encima.
- **Mantener una encima:** haz clic con el botón derecho en su nodo y selecciona Keep Plug-in Window on Top. Se mantiene por encima de las ventanas de otras apps. Forma parte del diseño de ventanas.
- **Recortar una:** para mostrar solo parte de un plug-in, por ejemplo para ocultar su navegador de presets en directo, haz clic con el botón derecho en su nodo y selecciona Crop Plug-in Window. Arrastra los bordes de la ventana hacia dentro para recortar el plug-in, que se queda donde está, o hacia fuera para mostrar más. Mientras recortas, el editor tiene un borde de color y el nodo aparece resaltado, como en MIDI Learn. Para terminar, pulsa Esc en el editor o selecciona Done Cropping Plug-in Window. El plug-in en sí no cambia. Para cambiar el recorte más adelante, selecciona Change Plug-in Window Crop. Para deshacerlo, selecciona Remove Plug-in Window Crop. El recorte forma parte del diseño de ventanas, igual que la posición de la ventana. Un plug-in que se puede redimensionar sigue pudiendo hacerlo, con el mismo recorte. Las ventanas bloqueadas no se pueden recortar: desbloquéalas primero.
- **Mostrar solo los controles que elijas:** las ventanas de algunos plug-ins, como los simuladores de amplificador, son demasiado grandes para tocar en directo junto a otras. Haz clic con el botón derecho en el nodo y selecciona Plug-in Window Shows y luego Custom Controls. La ventana muestra entonces solo unos pocos controles, como perillas, interruptores y listas propios de Curve, junto a un pedal que pone el plug-in en bypass.
  - **Elegir los controles:** Curve escoge unos cuantos para empezar, como niveles, controles de tono o las macros de un instrumento. Para cambiarlos, haz clic en el + que hay detrás de los controles, o haz clic con el botón derecho en la ventana y selecciona Choose Controls..., y marca hasta ocho. Puedes buscar en la lista por nombre.
  - **Reordenarlos o renombrarlos:** haz clic con el botón derecho en un control y selecciona Move Left o Move Right. Para mostrarlo con otro nombre, escríbelo en la columna Name Shown de la lista; déjala vacía para usar el nombre propio del control.
  - **Recorrer presets:** los controles de un plug-in para el preset siguiente y el anterior, si los tiene, se muestran como botones. Si tiene programas, como los sonidos de un instrumento, un selector de programas puede mostrarlos. Aparece por defecto en los instrumentos y en los plug-ins cuyos programas tienen nombres propios. Para mostrarlo u ocultarlo, marca Program selector en la lista de controles, o selecciona Show Program Selector en el menú contextual de la ventana.
  - **Usar un controlador MIDI:** activa [MIDI Learn](midi-control.md), mueve una perilla en la ventana y luego mueve el control de tu controlador. El pedal elige el bypass del nodo.
  - **Ver la ventana propia del plug-in:** haz clic en el botón verde de la barra de título de la ventana, o selecciona Show Native UI en su menú contextual. Vuelve a hacer clic en el botón verde para volver al gráfico. Para volver definitivamente a la ventana propia del plug-in, selecciona Native UI en Plug-in Window Shows.
  - Los controles que elijas forman parte del diseño de ventanas, y la ventana siempre se abre con ellos. Una ventana que muestra Custom Controls no se puede recortar.
- **Bloquearlas:** haz clic en el candado de la barra superior del editor, o selecciona Lock Plug-in Windows for This Preset en el menú del engranaje del panel. Las ventanas bloqueadas no se pueden mover ni redimensionar desde sus bordes, aunque un plug-in sí puede cambiar su propio tamaño, y sus barras de título solo muestran el nombre de cada ventana, sin los botones. El nombre es el del nodo, si lo has renombrado, y si no el del plug-in, o en los efectos propios de Curve, el modelo, como Rodent u Optical Filter. Configura las barras de título en Nothing y solo se ven los plug-ins. El bloqueo se guarda con el preset, y en las [escenas](presets.md) cada escena tiene el suyo. Vuelve a hacer clic en el candado para desbloquearlas. Las ventanas que hayas movido a otro Space se quedan allí al bloquearlas, y su fondo aparece cuando vas a ese Space. Si las ventanas difieren del diseño del preset al bloquearlas, Curve te ofrece guardar el diseño. Save Layout Only guarda las ventanas y el bloqueo, y ninguno de tus demás cambios. Si eliges Don't Save, Curve no vuelve a preguntar hasta que cargues de nuevo el preset.
- **Añadir una mientras están bloqueadas:** la ventana de un plug-in que acabas de añadir, o que nunca has abierto, se abre desbloqueada, así que puedes moverla, redimensionarla o recortarla mientras las demás siguen bloqueadas. El candado tiene un punto hasta que haces clic en él para bloquear también la ventana nueva donde está. En el menú del engranaje del panel, selecciona Lock New Plug-in Windows Too. Si sustituyes un plug-in, la ventana del nuevo queda bloqueada donde estaba la del anterior.

En la pestaña General de Preferences puedes elegir qué muestran las barras de título de las ventanas bloqueadas, si muestran un fondo detrás que cubre el escritorio y si las ventanas de plug-ins se muestran en todos los Spaces. Consulta [Referencia de ajustes](settings.md).

## Diseños de ventanas

El diseño de ventanas de un preset indica qué ventanas de plug-ins se abren al cargarlo y, para cada una, su posición, tamaño y pantalla, si se mantiene encima, su recorte y qué muestra. En las [escenas](presets.md), cada escena tiene el suyo.

Abrir, cerrar, mover o recortar ventanas no cambia el preset. Para conservar las ventanas tal como están ahora:

- **Guardar solo el diseño:** haz clic en el botón de diseño de ventanas, junto al candado en la barra superior del editor, y selecciona Save Window Layout to, seguido del nombre del preset. Esto guarda las ventanas directamente en el preset y nada más, así que los demás cambios siguen sin guardar. Un preset que aún no has guardado no tiene diseño, así que guárdalo primero. Curve te pide confirmación antes.
- **Guardarlo con el preset:** la ventana Save Preset tiene la opción Save window layout. Está activada cuando guardas un preset o una escena nuevos, o guardas con otro nombre, y desactivada cuando guardas sobre el preset actual, que conserva entonces su diseño. Con ⌘S, Curve te pregunta si quieres guardar también el diseño cuando las ventanas difieren de él.

Mientras las ventanas difieren del diseño del preset, el botón de diseño de ventanas muestra un punto azul.

Para volver a dejar las ventanas como las tiene el diseño, selecciona Restore Window Layout en el botón de diseño de ventanas, en el menú de Curve o en el menú del engranaje del panel de la barra de menús, o usa el Window Layout Shortcut ([Atajos de teclado](keyboard-shortcuts.md)) o un [control MIDI](midi-control.md). Abre las ventanas del diseño, las devuelve a su sitio y cierra las demás. No cambia nada más, ni siquiera los cambios que no has guardado.

Al cargar un preset se cierran las ventanas del preset anterior y se abre su diseño. Al cambiar de escena, las ventanas se mueven a donde las tiene la nueva escena.

Los presets guardados con versiones anteriores de Curve abren las mismas ventanas que antes: las que estaban configuradas para abrirse con el preset.

## Menú del nodo

Haz clic con el botón derecho en un nodo para ver estas opciones:

| Elemento | Qué hace |
|---|---|
| Bypass | Activa o desactiva la omisión. No aparece en los nodos de E/S ni en los medidores. |
| Mute | Silencia el nodo o le quita el silencio. Un nodo silenciado no deja pasar nada. Consulta más arriba. En un nodo que no deja pasar nada, como Meter, es Turn Off. |
| Replace With | Pone otro plug-in en el lugar del nodo y conserva sus conexiones. No aparece en los nodos de entrada, de salida y máster, ni en las herramientas. |
| Send to Master Instead, Send to Audio Output Instead | Aparece en los nodos Audio Output y Master de un preset. Pone el otro en el lugar del nodo, con sus conexiones. Consulta [El máster](master.md). |
| Delete This Node | Elimina el nodo. |
| Disconnect All Pins | Elimina todas las conexiones del nodo. |
| Rename This Node | Cambia el nombre que se muestra en el nodo. |
| Clear MIDI Mappings | Elimina las asignaciones MIDI del nodo. Solo aparece si tiene alguna. |
| Vary by Scene | Da a cada [escena](presets.md) sus propios ajustes para el nodo. |
| Keep Plug-in Window on Top | Mantiene la ventana del plug-in por encima de las ventanas de otras apps. Forma parte del diseño de ventanas. |
| Crop Plug-in Window | Muestra solo parte de la ventana del plug-in. Arrastra sus bordes hacia dentro y luego selecciona Done Cropping Plug-in Window. Una vez recortada, este elemento es Change Plug-in Window Crop. Consulta más arriba. |
| Remove Plug-in Window Crop | Quita el recorte. Solo aparece si la ventana está recortada. |
| Plug-in Window Shows | Define qué muestra la ventana del plug-in. En los plug-ins propios de Curve que tienen pedal: Native UI, Live Controls, Custom Controls (los que elijas) o Footswitch Only; consulta [Plug-ins propios de Curve](curve-plugins.md). En los demás plug-ins: Native UI, la ventana propia del plug-in, o Custom Controls, solo los controles que tocas en directo, con un pedal; consulta más arriba. En el Parametric EQ, EQ Graph ocupa el lugar de Custom Controls; consulta [EQ y corrección para auriculares](eq-and-autoeq.md). |
| Show in Menu Bar Panel | Muestra el plug-in en el [panel de la barra de menús](menu-bar-panel.md). Activado por defecto, y desactivado para los plug-ins del máster. |
| Import EQ from AutoEQ... | Aparece en los nodos Parametric EQ. Consulta [EQ y corrección para auriculares](eq-and-autoeq.md). |
| Import EQ from file... | Aparece en los nodos Parametric EQ. Consulta [EQ y corrección para auriculares](eq-and-autoeq.md). |
| Configure Audio I/O | Cambia la disposición de canales de un plug-in y desactiva u oculta sus pines. Consulta más abajo. |
| Exclude from Multi-Core Processing | Se muestra en los plug-ins. Mantiene el plug-in fuera de los demás núcleos que usa Multi-Core Processing, para un plug-in que cruje o se bloquea solo cuando está activado. Se aplica a todas las instancias del plug-in y no acelera nada. Consulta [Referencia de ajustes](settings.md). |
| Use Curve's Bypass | Aparece en los plug-ins que tienen su propio bypass, que es el que usa el botón de omisión. Algunos plug-ins no responden al suyo: activa esta opción y Curve omitirá el plug-in por sí mismo, dejando pasar su entrada sin cambios. Mientras Curve lo omite, un plug-in con latencia no retrasa el sonido y los demás caminos no lo esperan, así que su sincronización se desplaza al cambiarlo. Activa también esta opción si el sonido de un plug-in omitido ya no llega tarde pero Curve sigue contando su latencia. |
| Delay Live Sound to Match | Aparece en los plug-ins con latencia por los que no pasa lo que tocas en directo. Retrasa tu sonido en directo para alinearlo con el de este plug-in donde ambos se encuentran. Desactivado de forma predeterminada. |
| Apps Excluded from Loopback... | Aparece en los nodos Interface Loopback (In). Elige aplicaciones que suenan directamente por la interfaz de salida. Consulta [Loopback y audio del sistema](loopback.md). |
| Audio Settings... | Aparece en los nodos de entrada y salida de audio. Abre Audio Settings. |
| Save Plug-in State | Guarda los ajustes del plug-in en un archivo. |
| Load Plug-in State | Carga los ajustes del plug-in desde un archivo. |

## Configurar las entradas y salidas de un plug-in

Haz clic con el botón derecho en el nodo de un plug-in y selecciona Configure Audio I/O. Los pines de un plug-in se agrupan en buses, como una entrada estéreo principal y una entrada de sidechain. Selecciona un bus por su número y usa:

- **Channel Layout:** ajusta cuántos canales tiene el bus. Las disposiciones de más de dos canales se agrupan por número de canales. Un plug-in surround o ambisónico puede tratar de forma distinta dos disposiciones con el mismo número de canales, así que elige la que coincida con tu audio.
- **Enabled:** desactiva el bus, lo que elimina sus pines. Aparece atenuado si el plug-in no puede funcionar sin ese bus.
- **Shown:** oculta los pines del bus en el grafo, pero el bus sigue funcionando. Úsalo para quitar de en medio un bus que no usas y que no se puede desactivar. Ocultar un bus elimina sus conexiones, y una entrada oculta recibe silencio. Shown aparece atenuado mientras el bus está desactivado.

Un plug-in con varias salidas, como un instrumento multisalida, empieza solo con su salida principal activada, como en la mayoría de los DAW. Activa las demás aquí. Si un plug-in no puede desactivarlas, se ocultan. Las entradas, como un sidechain, empiezan todas activadas.

Si el plug-in tiene un pin MIDI, MIDI Port tiene su propio ajuste Shown. Un lado que solo tiene MIDI, como la entrada de un instrumento, solo tiene ese ajuste.

Cambiar una disposición o activar o desactivar un bus desconecta todos los pines del nodo. Los ajustes se guardan con el preset. Cuando sitúas el puntero sobre un nodo con pines ocultos, la barra de estado lo indica.
