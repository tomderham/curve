# Modulation y filtros

## BBD Modulation

Un flanger, un chorus estéreo, un delay analógico, un vibrato y un chorus de bajo, cada uno modelado a partir del circuito de un pedal BBD (bucket-brigade delay) clásico de los años 80. Elige un modelo con los botones de arriba.

![BBD Modulation, con su modelo Chorus](images/bbd-modulation@2x.png)

- **Flanger** (Boss BF-2) tiene los cuatro controles del pedal.
  - **Manual** ajusta el retardo, de 6,4 ms hasta 0,5 ms.
  - **Depth** ajusta cuánto lo barre el LFO; al 100 %, Manual no tiene efecto, como en el pedal.
  - **Rate** ajusta la velocidad del LFO, desde un barrido cada 14 segundos hasta 12 por segundo, y el barrido se estrecha a velocidades altas.
  - **Res** (resonancia) añade realimentación para un sonido metálico y resonante. Cerca del máximo puede oscilar por sí sola con retardos cortos, así que bájala si silba.
- **Chorus** (Boss CE-3) es un chorus estéreo.
  - **Rate** ajusta la velocidad del LFO, de un barrido cada 3 segundos a casi 4 por segundo, y **Depth**, cuánto barre el delay en torno a 5 ms.
  - **Mode** ajusta lo que dan las dos salidas del pedal, a izquierda y derecha: en **I**, señal seca más chorus a la izquierda y seca menos chorus a la derecha, para un chorus estéreo amplio que en mono sigue siendo un chorus normal; en **II**, solo el chorus a la izquierda, para vibrato, y la señal seca a la derecha. Los canales impares reciben la salida izquierda y los pares la derecha.
  - **Width**, un añadido de Curve, ajusta cuánto se separan la izquierda y la derecha: al 100 %, el valor predeterminado, son las dos salidas del pedal; bájalo para acercar la derecha a la salida izquierda, y al 0 % ambos lados reciben la salida izquierda, como suena el pedal en un solo amplificador.
- **Analog Delay** (Boss DM-2) da ecos cálidos, cada uno más oscuro que el anterior.
  - **Repeat Rate** ajusta el delay, de 300 ms hasta 20 ms, con la mayor parte del cambio cerca del tope de la perilla, como en el pedal.
  - **Echo** ajusta el nivel de los ecos, e **Intensity**, cuántas repeticiones hay. A partir de un 90 % aproximadamente, los ecos se acumulan y se desbocan por sí solos, así que baja Intensity si se dispara.
  - Como en el pedal, un compansor mantiene bajo el siseo del chip de retardo: solo lo oyes debajo de los ecos. Con retardos largos, el chip también añade un leve chisporroteo metálico por encima de los ecos, que el altavoz de un amplificador de guitarra normalmente ocultaría. **Smooth** lo elimina. El pedal no lo tiene, así que está desactivado por defecto.
- **Vibrato** (Boss VB-2) da solo la señal procesada: la afinación de todo el sonido oscila. **Rate** ajusta la velocidad, de 2 a 14 oscilaciones por segundo, y la oscilación se estrecha a velocidades altas, como en el pedal. **Depth** ajusta cuánto oscila la afinación; cerca del máximo se vuelve muy profunda. **Rise Time** ajusta cuánto tarda el vibrato en llegar a su plenitud cada vez que se activa el efecto, desde al instante hasta unos 3 segundos, como en el pedal.
- **Bass Chorus** (Boss CE-2B) está modelado a partir del circuito de un pedal de chorus para bajo BBD clásico de los años 80. Es mono: cada canal recibe el mismo chorus, por separado. **Rate** ajusta la velocidad, desde un barrido cada 3 segundos hasta unos 3,5 por segundo, y **Depth**, cuánto barre el LFO el retardo alrededor de 5 ms. **E.Level** ajusta el chorus frente a la señal seca, desde 16 dB por debajo hasta igualarla. Como en el pedal, cuanto más alto está E.Level, más graves deja fuera del chorus, para que la fundamental del bajo se mantenga estable: el chorus se adelgaza por debajo de unos 60 Hz en el mínimo y por debajo de unos 300 Hz en el máximo.
  - **Low Filter**, un añadido de Curve tomado de un pedal de chorus para bajo posterior (Boss CEB-3), deja fuera aún más graves. Arriba del todo, el valor predeterminado, es el sonido del propio pedal; bájalo para subir su frecuencia de corte, a unos 130 Hz en el centro y 1 kHz abajo del todo.
- Los cinco tienen **Drive**, que ajusta con qué fuerza la señal excita el circuito, para más o menos saturación, sin cambiar el nivel de salida. Más alto comprime y colorea más el sonido, como una guitarra con mucha señal en el pedal; en el chorus se nota más que en el flanger.
- **Noise** ajusta el siseo del chip de retardo, desde desactivado, por defecto, hasta 0 dB, el nivel del propio pedal.
- Sin latencia. Multicanal, con un solo LFO o reloj para todos los canales, para que la imagen estéreo no se mueva.

## Phaser

Tres phasers, cada uno modelado sobre el circuito de un pedal phaser clásico de los años setenta. Elige un modelo con los botones de arriba. Un phaser mezcla el sonido con una copia que pasa por una cadena de etapas pasatodo, lo que abre muescas en el espectro, y un LFO las desplaza arriba y abajo.

- **JFET** (MXR Phase 90) tiene cuatro etapas, barridas por transistores, para un barrido suave y vocal con dos muescas. **Speed** ajusta el LFO, desde un barrido cada 7 segundos hasta 8 por segundo, y el barrido se estrecha a velocidades altas, como en el pedal. **Feedback** realimenta la última etapa a la segunda, como en la versión posterior del pedal, para un barrido más fuerte y marcado.
- **Optical** (MXR Phase 100) tiene diez etapas, seis de ellas barridas por resistencias dependientes de la luz, para cinco muescas y un sonido rico y líquido. El barrido sube rápido y baja despacio, porque las resistencias tardan en recuperarse de la luz. **Speed** ajusta el LFO, desde un barrido cada 10 segundos hasta 10 por segundo. **Intensity** funciona como el selector del pedal: **1** un barrido estrecho, **2** uno amplio, **3** y **4** lo mismo con realimentación.
- **OTA** (Electro-Harmonix Small Stone) tiene cuatro etapas construidas con amplificadores de transconductancia, que añaden algo de aspereza a las señales fuertes. **Rate** ajusta el LFO, desde un barrido cada 11 segundos hasta 16 por segundo. **Color** realimenta la salida a la entrada, para un barrido profundo y resonante, al borde del silbido. Como en el pedal, también ensancha el barrido y hace el LFO un tercio más lento.
- Los tres tienen **Drive**, que ajusta cuánto excita la señal al circuito sin cambiar el nivel de salida. Más alto saca la aspereza de los transistores y amplificadores, sobre todo en JFET. El efecto suena más o menos al nivel de la señal seca.
- Sin latencia. Multicanal, con un solo LFO para todos los canales para que la imagen estéreo no se mueva.

## Tremolo

Tres trémolos, cada uno modelado sobre el circuito de un trémolo clásico: un pedal de los años noventa y dos amplificadores de los sesenta. Elige un modelo con los botones de arriba. Un trémolo sube y baja el nivel con un LFO.

- **VCA** (Boss TR-2) es el pedal, desde un latido suave hasta un corte seco.
  - **Rate** ajusta el LFO, desde aproximadamente una vez por segundo hasta 13 veces por segundo.
  - **Wave** ajusta su forma: abajo del todo, un triángulo, para un latido suave y regular; al subirlo, el triángulo se recorta hacia una onda cuadrada, que mantiene el nivel arriba la mayor parte de cada ciclo y corta un hueco breve en el sonido, como en el pedal.
  - **Depth** ajusta cuánto baja el nivel: con 0 % no hay trémolo, con 100 % las bajadas llegan casi al silencio. Como en el pedal, los graves más profundos, por debajo de unos 85 Hz, quedan algo más ligeros con el efecto activado.
- **Optical** (Fender Deluxe Reverb, AB763) es el trémolo de un amplificador de mediados de los sesenta: una lámpara de neón destella una vez por ciclo sobre una resistencia dependiente de la luz, que baja el nivel. El nivel cae rápido con cada destello y vuelve más despacio mientras la resistencia se recupera, para un latido profundo y pulsante. **Speed** ajusta el LFO, desde unas 4 hasta 12 veces por segundo. A velocidades altas la resistencia no llega a recuperarse del todo entre destellos, así que el trémolo se vuelve menos profundo, como en el amplificador. **Intensity** ajusta cuánto baja el nivel.
- **Harmonic** (Fender Concert, 6G12-A) es el trémolo armónico de un amplificador de principios de los sesenta: divide el sonido en graves y agudos, y sube unos mientras baja los otros, para un movimiento más suave y envolvente en lugar de un latido. **Speed** ajusta el LFO, desde unas 3 hasta 9 veces por segundo; la oscilación se estrecha a velocidades altas, como en el amplificador. **Intensity** ajusta cuánto suben y bajan las bandas; la mayor parte del cambio está en el último cuarto de la perilla. **Drive** ajusta cuánto excita la señal a la válvula, de −24 a +18 dB, sin cambiar el nivel: más alto añade calidez y compresión, y estrecha la oscilación. Como en el amplificador, los medios donde se cruzan las bandas, hacia 400 Hz, suenan más bajos que los graves y los agudos, incluso con Intensity a 0.
- En VCA y Optical, el nivel nunca supera el de la señal seca. Las bandas de Harmonic sí, en lo más alto de su oscilación, lo que compensa sus medios más débiles.
- **Sync**, un añadido de Curve, toma la velocidad del tempo del preset: la velocidad pasa a ser una figura, desde una redonda hasta una fusa, con figuras con puntillo y tresillos. Mientras el transporte está en marcha, el LFO sigue el pulso: en cada tiempo de la figura, el nivel de VCA y Optical está arriba del todo, y los agudos de Harmonic suenan más fuertes. Los osciladores de los amplificadores van libres, como en los amplificadores, así que Sync ajusta su velocidad y los lleva suavemente al pulso: si arrancan en el pulso, van a tempo desde el principio; si no, se asientan en pocos segundos. Una figura más rápida o más lenta de lo que da el circuito se queda en su velocidad máxima o mínima, y el indicador de arriba a la derecha de la imagen lo dice; entonces el LFO va libre.
- El indicador de arriba a la derecha de la imagen muestra la velocidad actual del LFO. Al activarlo, o al cambiar de modelo, el LFO empieza de nuevo, en lo alto de su ciclo.
- Sin latencia. Multicanal, con un solo LFO para todos los canales para que la imagen estéreo no se mueva. Harmonic es el que más CPU usa de los tres.

## Rotary

Un altavoz giratorio y su amplificador de válvulas, captados con dos micrófonos. Al girar, el sonido crece y decrece, oscila en afinación y se mueve de un lado a otro. Elige uno de los dos muebles con los botones de arriba.

- **Horn & Drum** es el mueble de un órgano, al estilo de un Leslie 122: los agudos, por encima de unos 800 Hz, salen de una bocina giratoria, y los graves de un tambor giratorio. Los dos giran a velocidades algo distintas, y el tambor, más pesado, tarda mucho más que la bocina en cambiar de velocidad.
- **Drum** es un mueble para guitarra, al estilo de un Fender Vibratone: un solo altavoz que suena dentro de un tambor giratorio, para un sonido más oscuro y sencillo.
- **Speaker**, en Drum, es el amplificador y el altavoz propios del mueble. Apágalo para usar en su lugar una IR de gabinete: solo quedan el tambor giratorio y las posiciones de los micrófonos, y Drive desaparece.
- El primer pedal alterna entre **Slow** y **Fast**, y los rotores se toman su tiempo en llegar. **Brake** los deja frenar hasta pararse. Asigna cualquiera de los dos a un pedal con [MIDI Learn](midi-control.md).
- Las perillas **Slow** y **Fast** retocan las dos velocidades; el 100 % es la propia del mueble, unas 40 y 400 vueltas por minuto. **Acceleration** ajusta lo rápido que los rotores cambian de velocidad: al 200 %, el doble de rápido.
- **Drive** ajusta cuánto se fuerza el amplificador, de limpio a rugiente.
- **Balance**, en Horn & Drum, favorece el tambor hacia la izquierda y la bocina hacia la derecha.
- **Distance** ajusta a qué distancia del mueble están los micrófonos: cerca suena más entrecortado, lejos más suave. **Width** ajusta cuánto se separan alrededor de él, para un estéreo más amplio; al 0 % están los dos en el mismo sitio y el sonido es mono.
- La imagen muestra el mueble desde arriba con los micrófonos, y a qué velocidad giran ahora los rotores.
- Sin latencia. Entrada mono o estéreo, salida estéreo. El mueble tiene un solo amplificador, así que un sonido estéreo se mezcla a mono al entrar.
- **Dónde ponerlo**: Rotary es un mueble completo, así que no necesita una IR de gabinete.
  - Para un órgano, un sintetizador o una voz, ponlo después del instrumento, con el delay y la reverb detrás.
  - Para una guitarra, pon Drum después del [Guitar Amp](amps-and-cabinets.md) o de un modelo de amplificador. Para el sonido de un altavoz concreto, o si un amplificador distorsionado suena áspero, apaga Speaker y añade un **IR Loader** con una IR de gabinete, antes o después de Rotary. Después, una IR estéreo sigue siendo estéreo.

## Envelope Filter

Tres auto-wahs y un pedal wah. Elige un modelo con los botones de arriba. Un auto-wah mueve un filtro resonante con lo que tocas: cada nota lo abre, y se cierra a medida que la nota se apaga.

- **Optical** (DOD 440) está modelado sobre el circuito de un pedal de filtro de envolvente clásico de los años setenta a los noventa. Lo que tocas, amplificado, enciende un LED, y una resistencia dependiente de la luz afina un pico resonante sobre el sonido seco, para un barrido suave y vocal.
  - **Input** ajusta lo caliente que entra tu señal al circuito: a través de una interfaz, una guitarra suele sonar mucho más baja que una pastilla en un pedal, así que súbelo si Level tiene que estar casi al máximo; el nivel de salida no cambia.
  - **Level** ajusta con qué fuerza hay que tocar para mover el filtro: el barrido empieza al pasar un umbral y se abre del todo unos 7 dB por encima, así que ajústalo para que las notas suaves apenas lo muevan y las fuertes lo abran del todo.
  - **Range** ajusta dónde empieza el barrido, de unos 40 Hz a 450 Hz; arriba llega a unos 4 kHz. El pico sube rápido y baja despacio, a medida que la resistencia se recupera de la luz.
- **Synth** (Mutronics Mutator) se inspira en un filtro de envolvente de estudio clásico de los años noventa: un paso bajo de 24 dB/oct, como en un sintetizador.
  - **Sensitivity** ajusta con qué fuerza lo que tocas mueve la envolvente.
  - **Attack** y **Release** frenan la velocidad a la que la envolvente puede subir, hasta 2 segundos, y bajar, hasta 5 segundos; en 0 sigue lo que tocas.
  - **Env Sweep** ajusta cuánto mueve la envolvente la frecuencia de corte, hasta 10 octavas hacia arriba o hacia abajo, y **Cut Off** dónde empieza.
  - **Resonance** engorda el filtro en ajustes bajos y le da un twang vocal más arriba; cerca del máximo oscila por sí solo, en la frecuencia de corte.
  - **Gate** convierte la envolvente en una puerta: del todo abierta mientras tocas más fuerte que el umbral de Sensitivity y cerrada por debajo, con la forma que le dan Attack y Release.
  - **VCA** hace que la envolvente fije también el nivel, de modo que las notas suaves suenan más suaves y el silencio entre notas sigue en silencio, como una puerta de ruido.
  - Synth tiene además un LFO: **Rate** de 0,1 a 100 veces por segundo, forma de triángulo, cuadrada o rampa, y **LFO Depth**, que empieza en 0, así que el LFO está apagado hasta que lo subas. **LFO to** lo envía al nivel (**VCA**), al filtro (**VCF**) o a ambos.
  - **Stereo Inverted** invierte el LFO en el canal derecho, para barridos estéreo y auto-panorámica.
  - Cada canal tiene su propia envolvente; **Linked** les da una sola, a partir de su mezcla.
  - **Sidechain** hace que la envolvente siga en cambio el segundo par de pines de entrada del nodo, por ejemplo un loop de batería que mueve un pad de sintetizador.
- **Trigger** (Lovetone Meatball) se inspira en un pedal de filtro disparado clásico de los años noventa. Cada nota más fuerte que **Sensitivity** dispara un barrido: sube a la velocidad que fija **Attack** mientras la nota mantiene el disparo, y vuelve a la velocidad que fija **Decay**, así que el barrido tiene la misma forma en cada nota, se apague como se apague. Un Attack lento con un Decay corto apenas lo mueve, como en el pedal.
  - **Intensity** ajusta hasta dónde llega el barrido y **Sweep** en qué sentido, **Up** o **Down**.
  - **Filter** elige un paso alto (**HP**, 12 dB por octava), paso banda (**BP**, 6 dB por octava a cada lado) o paso bajo (**LP**, 12 dB por octava), iluminado por un LED como en Optical, y **Range** lo sitúa, en cuatro pasos separados una octava.
  - **Color** añade resonancia, hasta justo antes de oscilar.
  - **Blend** lo mezcla con el sonido seco: el paso bajo y el paso alto salen invertidos respecto a él, así que en las posiciones intermedias anulan partes del sonido, para efectos parecidos a un phaser con un punto óptimo.
  - **Trigger** en **Off** da un filtro fijo que ajusta Intensity; **½** ignora los graves por debajo de 150 Hz, para que las notas agudas lo disparen con más facilidad.
  - **Supply**, **9 V** o **12 V**, ajusta el margen: a 9 V los ajustes altos de Color saturan antes.
- **Wah** (Dunlop Cry Baby) está modelado sobre el circuito de un pedal wah clásico, con su bobina, para el barrido vocal de siempre, de unos 450 Hz con el talón abajo a 1,6 kHz con la punta abajo.
- **Source**, debajo del panel, ajusta qué mueve el filtro.
  - **Envelope** es lo que tocas; con Wah, **Sensitivity**, **Attack** y **Release** ajustan cómo abre el wah.
  - **Pedal** te da **Position**, del talón abajo en 0 % a la punta abajo en 100 %: asígnale un pedal de expresión con [MIDI Learn](midi-control.md), y los modelos Optical, Synth y Trigger se convierten en filtros manuales, con Position en el lugar de la envolvente.
  - **LFO** barre el filtro con el LFO, de 0 hasta su Depth.
- El indicador de arriba a la derecha de la imagen muestra la frecuencia actual del filtro, y la luz de al lado se enciende mientras el disparo de Trigger, o la puerta de Synth, está abierto. Al activarlo, o al cambiar de modelo, el efecto empieza de nuevo.
- Sin latencia. Multicanal, con cada canal filtrado por separado. Optical y Wah son los que más CPU usan de los cuatro.

Los nombres de productos y empresas de esta página son marcas de sus propietarios, que no están afiliados a Curve ni lo respaldan. Consulta [Nombres de productos](curve-plugins.md#nombres-de-productos).
