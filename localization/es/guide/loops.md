# Loops

Construye una parte en directo con Looper, o reproduce loops de tus propias carpetas con Loop Player.

## Looper

Hace loops con lo que entra, como un pedal de loop. Estéreo. Asigna sus pedales a pedales reales con [MIDI Learn](midi-control.md) para usarlo sin manos.

![Looper, con un loop listo para reproducir](images/looper@2x.png)

Su ventana está dispuesta como un pedal: una pantalla que muestra lo que hace Looper y el loop, con el punto donde suena; perillas; y una fila de pedales, que actúan al pisarlos, no al soltarlos.

- **El pedal principal** graba, cierra el loop y lo reproduce, superpone grabaciones sobre él y lo vuelve a reproducir, por turnos. Su nombre dice lo que hará a continuación, y su luz muestra lo que hace el loop: roja al grabar, amarilla al superponer, verde al reproducir, y parpadea mientras espera para grabar.
- Mientras graba o superpone, la pantalla muestra REC. Al superponer, también sombrea la parte del loop grabada encima hasta el momento.
- **Play Once** reproduce el loop una vez desde el principio y luego se detiene. Púlsalo de nuevo mientras suena para empezarlo otra vez, para tartamudeos y frases repetidas. Mientras graba, cierra el loop y lo reproduce una vez. Una superposición mientras suena hace que el loop vuelva a repetirse.
- **Stop** detiene el loop. Mientras graba, cierra el loop y lo reproduce, como el pedal principal. Asignado a un controlador, también vuelve a reproducir un loop detenido.
- **Undo** quita del loop la última superposición, y **Redo** la recupera. La pantalla dice cuál de las dos hizo, ya que el loop puede verse igual.
- **Clear** borra el loop.
- **On** enciende y apaga Looper, como el bypass de Curve. En bypass, cierra una toma o superposición en curso, detiene el loop y lo conserva, y deja pasar lo que entra. Sus demás pedales no hacen nada hasta que vuelva a estar encendido.
- **Loop Volume:** el volumen al que suena el loop.
- **Older Layers:** cuánto de lo que ya hay conserva cada superposición, desde el 100% hacia abajo. Los valores más bajos hacen que las capas antiguas se desvanezcan.
- **Reverse** y **Half Speed:** reproducen el loop al revés, o a media velocidad, una octava más grave. Con Half Speed activado mientras grabas el primer loop, graba a media velocidad: el loop puede durar el doble, suena como lo tocaste, y al desactivar Half Speed suena el doble de rápido, una octava más agudo. Como una cinta más lenta, y como en los pedales de loop, Half Speed no conserva la afinación.

Debajo del panel:

- **Start:** si la primera grabación empieza al momento (Immediately), tras una cuenta atrás de un compás al tempo y compás del preset (After a 1-Bar Count-in), o cuando entra sonido (When Sound Starts).
- **Sync to Tempo:** redondea el primer loop a un número entero de compases según el [tempo y el compás](editor.md) del preset.
- **Fade Out on Stop:** Stop hace un fundido de salida del loop en 3 segundos. Pulsa Stop otra vez para parar al momento.
- **Save as File...:** guarda el loop como archivo WAV de 24 bits. Los loops no se guardan con los presets.
- **Load File...:** carga un archivo de audio, por ejemplo un loop que guardaste, como el loop, en lugar del que hay. También puedes soltar el archivo sobre la ventana. Si ya hay un loop, pregunta antes. El loop cargado queda detenido, listo para reproducir. De un archivo más largo solo se cargan los primeros 60 segundos.

En una ventana más pequeña, Looper conserva la pantalla y los pedales, luego las perillas, y deja fuera lo que está debajo del panel.

Un loop puede durar hasta 60 segundos, o 120 segundos grabado a media velocidad.

## Loop Player

Reproduce loops de tus propias carpetas, como loops de batería y riffs, al compás del [tempo y el transporte](editor.md) del preset. Cambia el tempo de un loop sin cambiar su tono: los loops de batería se cortan en porciones y los tonales se estiran. Como Player, solo tiene salidas, así que conéctalo al nodo Audio Output junto con el resto de tu audio. Estéreo.

Para añadir loops, haz clic en **Folders** y luego en **Add Folder...**. Encuentra los archivos WAV y AIFF de la carpeta y de las carpetas que contiene, y nunca los modifica. **Rescan All** busca archivos nuevos, modificados o eliminados.

El tempo, la tonalidad y el tipo de un loop salen de los nombres de su archivo y sus carpetas, y después de la información guardada en el archivo. Lo que aún falte se deduce del sonido. Dos opciones de **Folders** añaden otras fuentes:

- **Use Logic Pro's loop analysis where it has one:** toma tempos, tonalidades y etiquetas de Logic Pro, para carpetas que también estén en su biblioteca de loops. Curve solo los lee.
- **Use the system's music analysis for tempos and keys names don't give:** comprueba los tempos y tonalidades deducidos del sonido. Es más lento y requiere macOS 27 o posterior.

Para elegir y reproducir loops:

- Busca por nombre, o usa los botones y menús para mostrar solo un tipo, tempo, tonalidad o pack (una carpeta dentro de la que añadiste). Haz clic en el título de una columna para ordenar por ella. **Loops** omite los archivos que Curve no puede identificar como loops, salvo que sus nombres o los propios archivos indiquen un tempo; **One-shots** muestra solo esos y **Loops and one-shots**, ambos.
- La segunda fila de botones muestra solo un género, que sale de los nombres del pack y las carpetas del loop. **No Genre** muestra los loops cuyos nombres no indican ninguno. Para asignar un género a todo un pack, haz clic derecho en uno de sus loops. **New Genre...**, en el mismo menú, añade uno propio, que puedes renombrar o eliminar haciendo clic derecho en él en la fila. En una ventana estrecha, desliza cualquiera de las filas hacia los lados para ver el resto.
- Haz clic en la estrella junto a un loop para añadirlo a tus favoritos. **★ Favorites** muestra solo esos.
- Haz clic en un loop para reproducirlo. Las flechas arriba y abajo eligen entonces los de encima y debajo, y los reproducen si hay un loop sonando. El botón redondo **Play**, o la barra espaciadora, reproduce o pausa el loop que se muestra a su lado, y lo reanuda desde el mismo punto. Si el transporte está en marcha, el loop vuelve a entrar a tiempo con él. El botón cuadrado para el loop y vuelve a su inicio.
- Con el transporte parado, un loop empieza al instante, al tempo del preset. Cuando el transporte arranca, el loop vuelve a empezar desde el compás 1, y cuando el transporte se para, el loop también.
- **Launch** define cuándo empieza el siguiente loop: en el siguiente compás (Bar), en el siguiente tiempo (Beat) o al instante (Immediately).
- **Slots** muestra ocho ranuras para tener loops preparados. Haz clic en una ranura vacía para guardar en ella el loop elegido, con el tono, la velocidad y la parte que hayas ajustado, o arrastra uno desde la lista. Haz clic en una ranura ocupada para reproducirla o pararla. Cada ranura tiene su propio volumen y sus propios ajustes. Haz clic derecho en una ranura para abrir su menú. Las flechas junto a las ranuras reproducen la anterior o la siguiente. Para reproducir ranuras con pads o pedales MIDI, haz clic en cada una durante [MIDI Learn](midi-control.md). **Empty** vacía todas las ranuras.

Los controles de la parte superior actúan sobre el loop que se muestra ahí, que es el que suena o el último que elegiste:

- Arrastra sobre la forma de onda para reproducir solo una parte del loop, de tiempo a tiempo. Arrastra la parte para moverla, o sus bordes para cambiar su tamaño. Haz doble clic para volver al loop entero. Para colocarla fuera de los tiempos, mantén pulsada la tecla Opción mientras arrastras, o apunta a la forma de onda y elige en **Snap** un paso más fino, u Off. Si Curve no conoce el tempo del loop, no hay tiempos a los que ajustarse: haz clic derecho en la forma de onda y elige **Set Length to Snap**.
- **Pitch** desplaza su tono hasta 12 semitonos hacia arriba o hacia abajo: haz clic en **−** o **+**, arrastra la barra o haz clic en el número para escribir otro. La barra más pequeña lo afina en cents. Haz doble clic en cualquiera de las dos para volver a 0.
- **Match Key** ajusta su tono a la canción. Elige la tonalidad de la canción, y los loops tonales pasan a esa tonalidad, moviéndose hasta seis semitonos. Un loop menor en una canción mayor pasa a la relativa menor. En un loop de batería es **Tune Kick**, que define la nota a la que se afinan los bombos. **Original** deja este loop en su propio tono, hagan lo que hagan los demás.
- **Sync** lo reproduce al tempo del preset. **½×** lo reproduce a medio tiempo, **2×** a doble tiempo y **1×** de forma normal. Si Curve no conoce el tempo del loop, pregunta cuánto dura.
- **Free** lo reproduce a cualquier velocidad, del 50 % al 200 %, sin cambiar su tono. Arrastra la barra, o haz clic en el número para escribir un tempo. Haz doble clic en ella, o clic en **1×**, para volver al tempo propio del loop.
- Si Curve ha leído mal el tempo de un loop, haz clic derecho en él en la lista y elige su duración en **Length**, o bien **Halve the Tempo** o **Double the Tempo**. Curve recuerda el cambio, y el archivo queda como estaba.

Las ranuras, sus ajustes y Launch se guardan con el preset.
