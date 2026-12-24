# Estéreo (Stereo)

## Widener

Convierte un sonido mono en estéreo, o ensancha uno estéreo, y hace que siga sonando bien cuando el estéreo se suma a mono, como en un teléfono, en el equipo mono de un club o con **Mono** en el [panel de la barra de menús](menu-bar-panel.md).

Elige un modelo con los botones de arriba; al cambiar, se hace un fundido de uno a otro.

- **Double** añade otra toma de la parte, como si la hubieras tocado o cantado de nuevo: su tiempo deriva y cambia con cada nota, y su afinación y su nivel se desvían un poco, como en una parte doblada de verdad, en lugar de una copia retardada que produce filtrado de peine y flams.
  - **Guitar** sigue cada ataque de púa, y **Vocal** cada sílaba, se desvía más y baja las eses del doble.
  - **Side** pone el sonido seco a la izquierda y el doble a la derecha, como dos tomas paneadas; **Center** mantiene el sonido seco en el centro con un doble a cada lado.
  - **Tightness** va de una toma suelta a una ajustada y ensayada, y **Level** fija el doble frente al sonido seco: los dobles de voz suelen ir de 6 a 10 dB por debajo.
  - **Mono Fold** fija lo que recibe la suma mono: al 0% las dos tomas se suman como tomas reales, y al 100% el doble solo está en la diferencia entre los lados, así que en mono oyes exactamente el sonido seco.
  - **Bass Mono** mantiene en el centro todo lo que hay por debajo; al mínimo está desactivado.
  - **Quality** ajusta cómo lleva el tiempo Double. **Live**, el predeterminado, no tiene latencia, así que el doble siempre llega un poco después que tú. **Studio** retrasa el sonido seco 30 ms (1440 muestras a 48 kHz), que Curve compensa, para que el doble pueda llegar antes o después, como una segunda toma real: para pistas de acompañamiento y grabación, no para tocar en directo. Al cambiar a Studio o desde él, o al hacerle bypass, hay un instante de silencio mientras cambia la latencia.
- **Micro-Pitch** es el doblador clásico de estudio: dos copias del sonido, una unos cents más aguda a la izquierda y otra unos cents más grave a la derecha, cada una un poco retrasada. **Detune** fija cuánto, hasta 50 cents, **Delay L** y **Delay R** cuánto se retrasa cada copia, de 6 a 50 ms, **Mix** el sonido seco frente a las copias, y **Bass Mono** mantiene en el centro todo lo que hay por debajo.
- **Spread** convierte en estéreo un sonido mono, como un sintetizador, un teclado o una guitarra, sin un retardo audible: añade una copia decorrelacionada a la diferencia entre los lados, que se cancela en mono, así que la suma mono es siempre exactamente el sonido seco. **Amount** fija la anchura, y nada por debajo de **Bass Mono** se ensancha. El ataque de cada nota se mantiene algo más estrecho, para que siga nítido y centrado.
- **Width** estrecha una entrada estéreo hasta mono (0%), la deja igual (100%) o la ensancha hasta el doble (200%). Solo cambia la diferencia entre los lados, así que la suma mono no cambia. Width necesita una entrada estéreo, que se configura con Configure Audio I/O. Con un sonido mono no hace nada, ni siquiera en una entrada estéreo, y la ventana lo indica.
  - **Guard**, activado por defecto, contiene la anchura por encima del 100% allí donde los lados empezarían a desfasarse entre sí, en graves, medios y agudos por separado, para que el sonido no se vuelva hueco.
  - **Bass Mono** pasa a mono todo lo que hay por debajo; al mínimo está desactivado.
- Con una entrada estéreo, Double y Micro-Pitch doblan lo que es común a ambos lados, su centro. Micro-Pitch y el Center de Double mantienen además el estéreo propio de la entrada; el Side de Double pone ese centro a la izquierda, como una toma mono. La salida es estéreo, con entrada mono o estéreo. Sin latencia, salvo en el Studio de Double.

## Stereo Utility

Intercambia izquierda y derecha, suma mono, solo izquierda o solo derecha, y anchura estéreo de 0 a 200%. Estéreo.

## Pan

Coloca una entrada mono en la salida estéreo, con una ley de panorama de 0, -3, -4,5 o -6 dB en el centro. Con una entrada estéreo, configurada con Configure Audio I/O, funciona como control de balance.
