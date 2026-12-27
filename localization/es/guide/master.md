# El máster

El máster es un segundo grafo que se ejecuta después de tu preset. Tiene presets propios, que eliges por separado de tus presets. Úsalo para todo lo que quieras conservar al cambiar de preset, o cambiar sin cambiar de preset, en lugar de añadirlo a cada preset. Por ejemplo:

- **Corrección de auriculares o altavoces, o un limitador:** ten un preset de máster para tus auriculares y otro para tus monitores de estudio, y elige cualquiera de los dos con tus presets de guitarra, piano o pista de acompañamiento.
- **Herramientas que siempre quieres a mano:** un Audio Recorder que grabe todo lo que tocas, o un Meter.
- **Un instrumento junto a tu preset:** un preset de máster con un piano te permite tocar el piano un momento sin cambiar el preset que tiene tu equipo de guitarra.
- **El sonido de tu Mac:** un nodo [Interface Loopback (In)](loopback.md) en el máster trae lo que reproducen otras apps, uses el preset que uses.

Combina cualquier preset con cualquier preset de máster. Cambiar entre presets que envían al máster no recarga sus plug-ins, y el máster sigue sonando durante el cambio.

## Cómo funciona

- Un preset envía al máster a través de un nodo **Master**. Conecta a él todo lo que quieras que procese el máster, como harías con Audio Output.
- En el máster, el nodo **From Preset** entrega lo que envió el preset. Un preset de máster nuevo empieza con From Preset conectado a Audio Output.
- El máster envía a tu interfaz a través de su propio Audio Output, así que decide qué salidas reciben qué corrección. Por ejemplo, puede tomar una mezcla estéreo del preset y enviarla a tus auriculares en las salidas 1–2 con un EQ, y a tus altavoces en las salidas 3–4 con otro.
- Un preset sin nodo Master no usa el máster en absoluto: suena exactamente como antes y el máster no consume potencia de procesamiento.
- Un preset también puede enviar directamente a Audio Output, además del nodo Master. Por ejemplo, una pista de clic puede ir directa a una salida de cue, sin la corrección del máster. Curve la retrasa según la latencia del máster para que ambas sigan sincronizadas.

## Enviar un preset al máster

1. En el editor, haz clic derecho en el grafo y selecciona Master. Un preset puede tener uno.
2. Conecta lo que quieras enviar. Normalmente es lo que estaba conectado a Audio Output.
3. Guarda el preset.

Para cambiar un preset que ya está conectado a Audio Output, haz clic derecho en Audio Output y selecciona Send to Master Instead. Master ocupa su lugar, con sus conexiones. Las conexiones a salidas que el bus del máster no tiene se quedan en Audio Output. Send to Audio Output Instead, en el menú del nodo Master, lo deshace.

El nodo Master muestra qué preset de máster está cargado, por ejemplo Master: Headphones.

![Un equipo de guitarra en el editor, enviado al máster por su nodo Master](images/editor@2x.png)

## Editar el máster

Haz doble clic en el nodo Master, o haz clic derecho en él y selecciona Show Master. El editor muestra el grafo del máster en lugar del del preset, con Master y el nombre del preset de máster arriba. Añade plug-ins y conéctalos como en un preset. Para añadir corrección de auriculares, haz clic derecho en el grafo y selecciona Parametric EQ (import from AutoEQ...). Consulta [EQ y corrección para auriculares](eq-and-autoeq.md).

Para volver al preset, haz clic en Preset arriba a la izquierda o pulsa Esc.

Si el preset actual no tiene nodo Master, puedes editar el máster igualmente, pero no lo oirás. El menú del máster lo indica.

## Presets de máster

En el editor del máster, haz clic en el icono de menú de arriba a la izquierda para:

- **New Master Preset**: empieza de nuevo con From Preset conectado a Audio Output.
- **Save** y **Save Master Preset As...**: los presets de máster se guardan en una carpeta Master dentro de tu carpeta de presets, separados de tus presets. Save As abre la ventana Save Master Preset, que muestra tus presets de máster. Haz clic con el botón derecho en uno para cambiarle el nombre o moverlo a la Papelera. En el editor del máster, ⌘S guarda, ⇧⌘S guarda como, y ⌘N empieza un nuevo preset de máster.
- **Master Presets**: tus presets de máster. Selecciona uno para cambiar a él. El máster se desvanece y vuelve a aparecer durante el cambio. Vuelve a seleccionar el actual para recuperarlo tal como se guardó y descartar tus cambios.
- **Show Master Presets in Finder**.
- **Bus from Presets**: cuántos canales tienen el nodo Master y From Preset. Es igual para todos los presets, estéreo por defecto. Al cambiarlo se eliminan las conexiones a canales que ya no existen.

Curve recuerda el último preset de máster que elegiste y lo carga cuando se necesita. Cuando cambias a un preset sin nodo Master, los plug-ins del máster se descargan, para que un máster pesado, por ejemplo uno con un instrumento, no ocupe memoria mientras nada suena a través de él. Los cambios sin guardar del máster se descartan, igual que los de un preset cuando cambias a otro. Al cambiar entre presets que tienen ambos un nodo Master, el máster sigue como está.

## Cambiar de preset de máster

Mientras el preset actual tiene un nodo Master, el [panel de la barra de menús](menu-bar-panel.md) muestra una columna Master junto a tus presets. Haz clic en un preset de máster para cambiar a él. La columna no se muestra para un preset sin nodo Master.

También puedes recorrer los presets de máster desde un controlador MIDI. Consulta [Control MIDI](midi-control.md).

## Conviene saber

- El máster sigue el tempo y el transporte del preset. No tiene los suyos propios.
- El MIDI de tus controladores llega a la entrada MIDI del máster además de a la del preset.
- MIDI Learn también funciona con los nodos del máster, por ejemplo para asignar una perilla a la ganancia de la corrección de tus altavoces. Esas asignaciones se guardan con el preset de máster, así que funcionan con todos los presets que envían al máster, y MIDI Mappings... las muestra bajo el encabezado Master. Un control asignado tanto en el preset como en el máster cambia ambos. El tempo, Tap y Start/Stop pertenecen al preset, aunque hagas clic en ellos en una ventana Transport del máster.
- Show/Hide Plug-in Windows y Restore Window Layout, en la barra de menús, actúan sobre las ventanas del preset, no sobre las del máster.
- El máster tiene su propio diseño de ventanas: abre las ventanas de sus plug-ins y elige Save Window Layout en el editor del máster. Sus ventanas se abren cuando eliges el preset de máster y cuando cambias de un preset sin nodo Master a uno con él. Se cierran cuando cambias a un preset sin nodo Master.
- Las ventanas de plug-ins del máster tienen su propio bloqueo, que se guarda con el preset de máster: haz clic en el candado del editor del máster. Bloqueadas, tienen su propio fondo, y la parte de la pantalla que ocupan queda reservada para ellas: las ventanas del preset se alinean con su borde, y las nuevas y Arrange Plug-in Windows usan el espacio de al lado, si cabe. Los diseños de ventanas que ya has guardado se quedan donde están.
- Un preset de máster no tiene nodo Audio Input: haz entrar ese sonido a través del preset.
- Un preset de máster puede tener un nodo [Interface Loopback (In)](loopback.md), desde Audio I/O en el menú contextual. Por ejemplo, puede enviar lo que reproduce tu Mac directamente a la corrección de altavoces, y puedes usar presets para instrumentos. Solo funciona mientras el preset tiene un nodo Master: con otros presets, el audio de tu Mac va directamente a la interfaz, sin la corrección, a menos que el preset tenga su propio nodo Interface Loopback (In) conectado. Si el preset también tiene un nodo Interface Loopback (In) conectado, se oyen los dos, así que el sonido se duplica si ambos llegan a las mismas salidas.
- Los presets de máster no tienen escenas.
- Los cambios sin guardar del máster se conservan al salir de Curve, y se respaldan, junto con los del preset (consulta [Referencia de ajustes](settings.md)). Cargar otro preset de máster los descarta.
