# EQ y dinámica

## Parametric EQ

Un acceso directo al EQ paramétrico multibanda AUNBandEQ de Apple, muy usado para calibración. Multicanal. El mismo menú puede [EQ y corrección para auriculares](eq-and-autoeq.md). Su ventana muestra el EQ como un gráfico cuyas bandas puedes arrastrar, sobre un espectro en tiempo real; consulta [EQ y corrección para auriculares](eq-and-autoeq.md).

## Graphic EQ

Un pedal de EQ gráfico de siete bandas, para guitarra o bajo. Elige **Guitar** o **Bass** con los botones de arriba; cada uno guarda sus propios ajustes, y al cambiar se hace un fundido cruzado de uno a otro. La curva sobre los deslizadores muestra lo que hace con cada frecuencia, mientras lo ajustas.

![Graphic EQ, ajustado para realzar los medios en un solo](images/graphic-eq@2x.png)

- **Guitar** (Boss GE-7) está modelado sobre el circuito de un pedal de EQ para guitarra, con bandas en 100, 200, 400 y 800 Hz y 1,6, 3,2 y 6,4 kHz. La banda de 6,4 kHz es un shelving: sube o baja todo lo que está por encima de unos 4 kHz.
- **Bass** (Boss GE-7B) está modelado sobre el circuito de la versión para bajo del mismo pedal, con bandas en 62, 125, 250 y 500 Hz y 1 y 2 kHz. La banda de 4 kHz es un shelving desde unos 4 kHz.
- Cada deslizador realza o atenúa su banda hasta 15 dB, y su número indica cuánto, en el centro de la banda; la banda más alta, un shelving, llega a unos 11 dB en Guitar y 12 dB en Bass. Como en el pedal, las bandas interactúan: cuanto más se mueve un deslizador, más estrecha es su banda, y las bandas vecinas se suman, así que dos deslizadores subidos juntos elevan las frecuencias entre ellos más que cada uno por separado. **Level** ajusta el nivel de salida, de -15 a +15 dB. Haz doble clic en un deslizador para centrarlo.
- Por ejemplo: sube 800 Hz y 1,6 kHz, y un poco Level, para un realce de medios que activar en los solos; antes de un drive, baja 100 y 200 Hz para unos graves más firmes; después de uno, baja 3,2 y 6,4 kHz para domar el zumbido áspero.
- El siseo y la saturación del pedal no están modelados: se mantiene limpio por mucho que muevas los deslizadores. Sin latencia. Multicanal.

## Exciter

Añade brillo y presencia como un excitador de estudio clásico. Toma los agudos por encima de **Tune**, genera armónicos a partir de ellos y mezcla solo esos armónicos con la señal seca. A diferencia de subir los agudos, añade armónicos nuevos por encima de las notas en lugar de subir lo que ya hay, así que una grabación apagada suena más clara sin volverse áspera tan pronto. Lo que se toca suave y lo que se toca fuerte reciben la misma proporción de armónicos, y el comienzo de cada nota recibe más, lo que resalta su ataque.

- **Tune** fija dónde empieza la banda, de 800 Hz a 10 kHz: más bajo da presencia a voces y guitarras, más alto añade aire.
- **Drive**, de -24 a +12 dB, ajusta con qué fuerza los agudos generan los armónicos, sea cual sea el nivel al que toques: bájalo para una excitación más leve y limpia, o súbelo para obtener más armónicos y más duros.
- **Harmonics** va de sutil y suave, sobre todo una octava arriba, a rico y rasposo.
- **Mix** ajusta cuánto se añade. La señal seca se mantiene siempre a su nivel completo, y un poco da mucho de sí: sube Mix hasta oír el efecto y luego bájalo un poco. El 100 % es más de lo que necesita la mayoría de los sonidos.
- **Solo** reproduce solo lo añadido, para oírlo aislado mientras ajustas los demás controles.
- No es un treble booster (el Boost de Drive), que realza y satura toda la señal, para una guitarra hacia un amplificador. El excitador deja la señal seca como está y le añade, así que sirve para voces, batería y mezclas tanto como para guitarras después del amplificador.
- 15 muestras de latencia: los armónicos se generan al doble de la frecuencia de muestreo, para que no se plieguen como tonos inarmónicos. Curve la compensa, y Bypass mantiene el mismo retardo para que el tiempo no se desplace. Multicanal, cada canal por separado.

## Noise Gate

Elimina el ruido entre notas, como el siseo y el zumbido de una guitarra mientras no tocas. Ponlo al principio de la cadena, justo después de la entrada de la interfaz, o más adelante en la cadena con **Sidechain** (abajo).

Elige un modelo con los botones de arriba; cambiar no interrumpe el sonido. El medidor bajo los botones de modelo muestra lo que oye la puerta frente al punto donde se abre (la línea brillante) y donde se cierra (la línea tenue), con la ganancia debajo. La luz de al lado está verde mientras la puerta está abierta, ámbar mientras desvanece una nota y roja cuando está cerrada.

- **Guitar** tiene dos perillas. **Threshold** fija dónde se abre, y **Decay** lo rápido que se cierra cuando dejas de tocar, como el tiempo que tarda en bajar 60 dB, de 30 ms a 1,5 s. Una nota que se apaga despacio se desvanece con ella, en los últimos dB por encima del ruido, en lugar de cortarse. Se abre en una fracción de milisegundo, así que el ataque de la púa pasa entero.
- **Studio** tiene todos los controles, para batería, voces y mezclas además de guitarra. Sus controles más finos, **Hysteresis**, **Knee**, **SC HPF**, **SC LPF** y **Lookahead Time**, se abren desde **Advanced**.
  - **Hysteresis** fija cuánto por debajo de **Threshold** se cierra, de 0 a 20 dB, para que no aletee con un sonido que ronda ese punto.
  - **Ratio** llega hasta ∞:1, una puerta; las relaciones más bajas bajan el sonido poco a poco por debajo del umbral, como un expansor, y siguen hacia abajo a un sonido que decae.
  - **Range** es lo máximo que baja, de 0 dB a Mute: de -10 a -20 dB suena natural en la batería.
  - **Knee** suaviza la transición en el umbral.
  - **Attack**, de 0,02 a 50 ms, fija lo rápido que se abre: más lento para los swells.
  - **Hold**, hasta 500 ms, la mantiene abierta después de que el sonido caiga por debajo del punto de cierre, y **Release**, de 5 ms a 4 s, fija lo rápido que se cierra después, como el tiempo que tarda en bajar 60 dB.
  - **SC HPF** y **SC LPF** filtran lo que escucha la puerta, a 24 dB/oct, por ejemplo para ignorar el zumbido o lo que se cuela del bombo en el micrófono de la caja, y **Sidechain Listen** reproduce lo que oye a través de ellos.
  - **Link**, activado por defecto, da a todos los canales un mismo detector, para que se abran y se cierren juntos.
- **Calibrate** fija el umbral por ti. Apaga las cuerdas con la mano y pulsa **Start**: escucha el ruido durante unos 4 segundos. Luego toca unas cuantas notas sueltas, tan suave como llegues a tocar. Se detiene solo después de cuatro notas, o pulsa **Done**. Muestra cuánto están tus notas más suaves por encima del ruido, el umbral que ha elegido y cuánto suena una nota así de suave antes de que la puerta la desvanezca. Pulsa **Apply** para usarlo. **Skip** lo fija solo a partir del ruido. Si tu forma más suave de tocar está demasiado cerca del ruido para que la puerta los distinga, te lo dice: sube el volumen de la guitarra o reduce el ruido en su origen. Calibra con el montaje con el que tocas, porque mide lo que oye la puerta. Si más adelante el ruido sube 6 dB por encima de lo medido, aparece un punto en el botón Calibrate.
- **Sidechain**: la puerta escucha sus pines de sidechain en lugar de su entrada. Para eliminar también el ruido que añade un drive o un simulador de amplificador, pon la puerta después de ellos y conecta también la entrada de la interfaz a los pines de sidechain. La puerta decide entonces a partir de la guitarra limpia, que distingue lo que tocas del ruido mucho mejor que una señal distorsionada, y elimina cualquier ruido que haya añadido la cadena. Curve alinea los pines de sidechain con la entrada de la puerta, sea cual sea la latencia de los plug-ins intermedios. Si no llega nada a los pines de sidechain, la puerta escucha su entrada en su lugar, y la ventana lo indica.
- **Lookahead**, desactivado por defecto, abre la puerta justo antes de cada nota, para que pase hasta su primer instante. Añade 5 ms de latencia (240 muestras a 48 kHz), que Curve compensa; en bypass no añade ninguna. En Studio, **Lookahead Time** fija con cuánta antelación se abre, hasta 5 ms; en Guitar son 2 ms.
- Cada modelo tiene un preset por defecto, **Guitar Default** y **Studio Default**, que devuelve sus controles a sus valores por defecto; haz doble clic en una perilla para restablecer solo esa. Sin Lookahead no hay latencia. Multicanal; los pines de sidechain son mono o estéreo.

## Compressor

Dos pedales compresores clásicos, un limitador de picos de estudio, un amplificador nivelador, dos compresores de válvulas y un limitador limpio (Limiter). Elige uno con los botones de arriba; al cambiar, se hace un fundido cruzado de uno a otro.

El medidor de abajo muestra cuánto se está bajando la ganancia o, con **Output** seleccionado encima, el nivel de salida, como lo muestra el Meter: RMS, pico real y una línea en el pico real retenido.

- **OTA** (MXR Dyna Comp) está modelado según un pedal compresor de los años 70, construido en torno a un chip OTA (amplificador operacional de transconductancia): un sustain aplastado y parejo, con un clic en el ataque de cada nota, porque la ganancia baja un instante después de que empieza la nota. **Sensitivity** ajusta cuánto suben las notas suaves, de unos 13 a 39 dB. **Output** ajusta el nivel. Después de cada nota, la ganancia tarda uno o dos segundos en volver a subir.
- **VCA** (Boss CS-3) está modelado según un pedal compresor de los años 80, construido en torno a un chip VCA (amplificador controlado por tensión): más suave, con mucho sustain. **Sustain** ajusta cuánto suben las notas suaves, de unos 7 a 46 dB. **Attack** ajusta lo rápido que vuelve a subir la ganancia entre notas, de alrededor de un segundo a una décima de segundo: más alto deja pasar más del ataque de cada nota, incluso al tocar rápido, y al máximo las notas graves ganan algo de aspereza porque la ganancia sigue cada ciclo. **Tone** recorta o realza los agudos hasta 10 dB. **Level** ajusta el nivel de salida.
- **FET** (UREI 1176) está modelado según el circuito de un limitador de picos de estudio de los años 70, cuya ganancia controla un FET (transistor de efecto de campo): muy rápido y con algo de mordiente, para voces, bajo y batería. No tiene umbral: **Input** ajusta cuánto comprime y **Output** el nivel posterior, que se queda por debajo de -1 dBFS con Output a 0 dB. Los valores por defecto quitan hasta unos 7 dB a una interpretación con picos de unos -12 dBFS; sube Input para comprimir más. **Attack**, de 20 a 800 µs, y **Release**, de 50 ms a 1,1 segundos, ajustan lo rápido que baja y se recupera la ganancia. Más bajo es más rápido, al revés que en las perillas del original. **Ratio** va de 4:1 a 20:1; **All** es el original con todos los botones de relación pulsados a la vez, para un sonido agresivo que bombea. Con Attack y Release al más rápido, las notas graves distorsionan, porque la ganancia sigue cada ciclo. Tras un pasaje fuerte y largo, los últimos dB tardan alrededor de un segundo en recuperarse, incluso con el Release más rápido.
- **Optical** (UREI LA-3A) está modelado según un amplificador nivelador de estado sólido, cuya ganancia la fija una célula óptica, un panel luminoso que ilumina una fotorresistencia: suave y uniforme, para voces, bajo y mezclas. **Peak Reduction** ajusta cuánto comprime, y **Gain** el nivel después. Con **Limit** desactivado, la relación es de unos 2,5:1; activado, de unos 4:1 en compresión profunda. Responde en alrededor de un milisegundo, se recupera a la mitad en unos 200 ms y luego lentamente, en unos segundos, o hasta 10 tras una compresión larga e intensa, como la célula.
- **Variable-Mu** (Gates Sta-Level) está modelado según un amplificador nivelador de válvulas de los años 50, con todo su circuito, desde el transformador de entrada hasta el de salida: suave y denso, para voces, bajo y mezclas. Su ganancia la fija una válvula que amplifica menos a medida que la señal carga los condensadores de tiempo. **Input** ajusta cuánto comprime, y **Output** el nivel después. **Recovery** ajusta lo rápido que vuelve la ganancia, desde alrededor de un segundo en Fast hasta varios en Slow. Con **Double** activado, vuelve antes tras picos breves, pero despacio tras pasajes largos y fuertes. **Balance** al 0 % tiene válvulas de salida perfectamente emparejadas; más alto las desempareja, lo que añade algo de calidez, sobre todo en los graves. Alrededor del 50 % es lo más parecido a las grabaciones de una unidad real con las que se comparó. La diferencia es sutil.
- **Tube Opto** (Tube-Tech CL 1B) está modelado según un compresor de válvulas, que tiene una célula óptica como la de Optical, pero con controles para los tiempos y un amplificador de válvulas detrás: limpio y uniforme, para voces, bajo e instrumentos acústicos. Un tono constante al nivel de **Threshold**, de -50 a 0 dBFS, se baja 1 dB, y lo que suena más fuerte, cada vez más. **Ratio** va de 2:1 a 10:1, y **Gain** ajusta el nivel después. **Timing** en Fixed actúa en pocos milisegundos y se recupera rápido; Manual sigue a **Attack** y **Release**, donde más alto es más lento; Both actúa como Fixed y se recupera según Release. Los ataques fuertes pueden pasar de la escala completa con Gain alto.
- **Limiter** es un limitador limpio con anticipación (lookahead): su salida no supera **Ceiling**, de -12 a 0 dBTP, medido como pico real (true peak), igual que lo mide el Meter. **Input** ajusta la ganancia de entrada, de -12 a +24 dB: más alto limita más y suena más fuerte. **Release** ajusta lo rápido que se recupera la ganancia tras picos breves, de 10 ms a 1 segundo. Tras una limitación larga se recupera hasta 5 veces más despacio, para que el material sostenido no bombee.
- OTA y VCA tienen **Drive**, de -24 a +12 dB, que ajusta con qué fuerza la señal ataca el pedal. Mantienen el nivel de salida más o menos igual, pero más Drive comprime antes y añade más de la aspereza del circuito.
- **Link**, activado por defecto, da a todos los canales un mismo detector, así que bajan juntos y la imagen estéreo se mantiene. Desactívalo para comprimir cada canal por separado.
- Cada modelo tiene un preset por defecto, **OTA Default**, **VCA Default**, **FET Default**, **Optical Default**, **Variable-Mu Default**, **Tube Opto Default** y **Limiter Default**, que devuelve sus controles a sus valores por defecto; haz doble clic en una perilla para restablecer solo esa.
- Con **Output**, **Level** o **Gain** al 50 %, la salida se mantiene por debajo de -1 dBFS ajustes lo que ajustes, incluso en los ataques más fuertes. Los valores por defecto quitan unos 10 dB a una interpretación con picos en torno a -12 dBFS; para tocar más suave, en torno a -24 dBFS, sube Sensitivity, Sustain o Peak Reduction a un 75 % aproximadamente. En Optical, más Peak Reduction también baja el nivel, como en el original: recupéralo con Gain, que redondea en lugar de pasar de la escala completa. Los valores por defecto del Limiter dejan esa interpretación intacta y solo atrapan los picos.
- Variable-Mu y Tube Opto calculan un circuito de válvulas completo para cada muestra, así que usan más procesador que los demás modelos.
- Casi sin latencia (4 muestras), salvo en el Limiter: 2 ms (96 muestras a 48 kHz), porque mira hacia adelante. Curve la compensa, y Bypass mantiene el mismo retardo, así que activar el bypass no desplaza el tiempo. Cambiar al Limiter o desde él sí lo desplaza, ligeramente. Multicanal.

## De-Esser

Suaviza los sonidos «s» y «sh» estridentes de una voz y deja el resto intacto. Los compara con lo fuerte que ha sonado la voz, así que funciona igual si se canta bajo o fuerte, y no hay ningún umbral que ajustar.

- **Split**, el valor por defecto, baja solo los agudos, así que la voz conserva su cuerpo. **Wide** baja todo el sonido durante ese momento, lo que puede resultar más natural en voz hablada.
- **Frequency** ajusta dónde empiezan los sonidos estridentes, de 2 a 12 kHz: más bajo para una voz grave, más alto para una aguda. Activa **Listen** para oír solo lo que quita: deberían ser las «s» y nada más. Si oyes palabras, sube Frequency o baja Sensitivity.
- **Sensitivity** ajusta lo suave que puede ser una «s» para que aún la detecte. Si las palabras normales pierden brillo, bájala.
- **Reduction** ajusta cuánto las baja como máximo, hasta 20 dB. Demasiado hace que la voz cecee.
- La barra de abajo muestra cuánto está bajando ahora.
- Ponlo después de un compresor, que realza las «s», y antes de un delay o una reverberación, que las repetirían. Sin latencia. Multicanal, todos los canales bajan juntos.

## Clipper

Recorta cada canal de forma dura en un techo de -50 a 0 dBFS, como protección frente a realces de EQ, con un indicador de clipping. Solo aporta protección cuando el techo está por debajo de 0 dBFS. Sin latencia. Multicanal.

## Volume

Un pedal de volumen y un crescendo automático. Elige un modelo con los botones de arriba. Multicanal, todos los canales al mismo nivel. Sin latencia, salvo en Swell con **Every Note**.

- **Curve** ajusta cómo el nivel sigue al pedal o al crescendo. **Linear** es uniforme, **Audio**, la opción predeterminada, es como la curva logarítmica de un pedal real, y **Steep** deja casi todo el volumen para el final. Un ampli o un drive distorsionado iguala el nivel, así que delante de él el sonido parece llegar pronto: prueba **Steep**, o pon Volume detrás.
- **Pedal** es un pedal de volumen.
  - **Position** va del talón al 0 % a la punta al 100 %. Con la curva Audio, a mitad de recorrido está 12 dB por debajo. Asígnale un pedal de expresión con [MIDI Learn](midi-control.md).
  - **Min Volume** ajusta el nivel en el talón: Off para silencio, o hasta 0 dB, para que el pedal pase de un nivel más bajo a uno más alto, por ejemplo de ritmo a solo.
- **Swell** hace entrar cada nota desde el silencio, para crescendos como de violín sin girar el control de volumen de la guitarra.
  - **Rise** ajusta cuánto tarda cada nota en crecer, de 50 ms a 4 segundos.
  - **Sensitivity** ajusta lo suave que puede ser una nota y aun así crecer; las más suaves quedan en silencio.
  - **Restart** ajusta qué inicia el siguiente crescendo. Con **After Pause**, la opción predeterminada, la nota se mantiene hasta que el sonido se detiene, así que volver a tocar suena a todo volumen. Con **Every Note**, una nueva nota reinicia el crescendo, incluso sobre una nota que aún suena, que baja 20 dB y vuelve a crecer, pero una nota en la primera mitad de **Rise**, o muy seguida de la anterior, como la siguiente cuerda de un acorde rasgueado, se suma al crescendo en curso. Una nota que se apaga se mantiene hasta que está 10 dB por debajo de **Sensitivity**, y entonces se desvanece, lista para la siguiente.
  - Pon Swell antes de un delay o una reverb para pads ambientales. Position sigue ajustando el nivel, así que un pedal de expresión sigue siendo el volumen general. Con **Every Note** el sonido se retrasa 10 ms, que Curve compensa, para poder bajar la nota anterior antes de que llegue la nueva. En bypass no hay retardo.
- La barra bajo los controles muestra la ganancia en cada momento.

Los nombres de productos y empresas de esta página son marcas de sus propietarios, que no están afiliados a Curve ni lo respaldan. Consulta [Nombres de productos](curve-plugins.md#nombres-de-productos).
