# EQ y corrección para auriculares

Los auriculares rara vez suenan equilibrados, y sitúan el sonido dentro de tu cabeza. Curve puede corregir ambas cosas:

- **Parametric EQ** iguala la respuesta en frecuencia de tus auriculares a partir de un perfil medido.
- **Headphone Crossfeed** deja que cada oído oiga un poco del otro lado, como con altavoces.
- **Headphone Speaker Emulation** va más allá y coloca dos altavoces en una sala a tu alrededor.

Para usarlos con más de un preset, ponlos en [el máster](master.md). Para corregir también el sonido de tu Mac, consulta [Loopback y audio del sistema](loopback.md).

## Usar un perfil de auriculares de AutoEQ

Necesitas conexión a internet.

1. Haz clic con el botón derecho en el fondo del editor y selecciona Curve Plug-ins > Parametric EQ (import from AutoEQ...).
2. En el campo de búsqueda, escribe el modelo de tus auriculares, como HD 650 o AirPods.
3. Selecciona un resultado para ver su curva de respuesta y sus filtros.
4. Haz clic en Use this EQ. Curve crea un nodo Parametric EQ con esos ajustes.
5. [Conecta el nodo](editor.md) a tu cadena.
6. Selecciona Save As Preset... para conservarlo.

Si prefieres actualizar un nodo Parametric EQ existente, haz clic con el botón derecho en él y selecciona Import EQ from AutoEQ...

Si falta un modelo de auriculares, haz clic en Sync Index para comprobar si hay incorporaciones recientes a la base de datos de AutoEQ.

## Ajustar con precisión o buscar otros perfiles

- Para ajustar las curvas objetivo y la firma sonora, usa [autoeq.app](https://autoeq.app) y exporta la curva de EQ.
- Si tus auriculares no aparecen, también puedes probar [squig.link](https://squig.link), que tiene mediciones de auriculares e IEM aportadas por la comunidad.

## Importar un archivo de EQ

Curve importa curvas de EQ de AutoEQ, Squig.link y REW, en archivos `.txt`, `.csv`, `.tsv` o `.eq`.

- Para crear un nodo nuevo, haz clic con el botón derecho en el fondo del editor y selecciona Curve Plug-ins > Parametric EQ (import from file...), o arrastra el archivo a la ventana del editor.
- Para actualizar un nodo Parametric EQ existente, haz clic con el botón derecho en él y selecciona Import EQ from file... También puedes arrastrar el archivo a su ventana.

## Ajustar el EQ a mano

Haz doble clic en el nodo Parametric EQ para abrir su ventana. Muestra el EQ como un gráfico. Para ver en su lugar la ventana propia de Apple, haz clic derecho en el nodo y selecciona Plug-in Window Shows y luego Native UI.

- El gráfico muestra la respuesta del EQ, tal como la calcula el EQ de Apple, con un punto numerado por cada banda activada.
- Arrastra un punto para cambiar la frecuencia y la ganancia de su banda. Mantén pulsada Mayúsculas para cambios más finos.
- Desplázate o desliza hacia arriba sobre un punto para estrechar su banda, o hacia abajo para ensancharla. También puedes pellizcar.
- Haz doble clic en un lugar vacío para activar una banda allí. Haz doble clic en un punto para desactivar su banda.
- Haz clic derecho en un punto para cambiar el tipo de filtro de su banda.
- Detrás de la respuesta se ve en tiempo real el espectro del sonido que entra en el EQ, con su escala en dBFS a la derecha. Para ver el sonido que sale, ambos o ninguno, haz clic derecho en el gráfico y selecciona Spectrum y luego Output, Input and Output u Off. La elección se guarda con el preset.
- La lista bajo el gráfico muestra todas las bandas, con su ancho como Q y en octavas. Arrastra un valor hacia arriba o hacia abajo para cambiarlo, o haz doble clic en él para escribir uno nuevo.

Para volver a ver la ventana de Apple, haz clic en el botón verde de la barra de título de la ventana, o haz clic derecho en el gráfico y selecciona Show Native UI. Vuelve a hacer clic en el botón verde para volver al gráfico.

## Headphone Crossfeed

Con auriculares, cada oído oye solo su propio canal. El crossfeed deja que cada oído oiga también el otro canal, más bajo y un poco más tarde, como oiría el otro altavoz, para un estéreo más natural. Estéreo.

- **Classic** es un crossfeed con una mezcla fuerte de graves.
- **Natural** es como tener altavoces en un ángulo (**Angle**) a cada lado de ti (de 15 a 60 grados), con el retardo entre los oídos de una cabeza real, así que los sonidos se sitúan más hacia los lados. Un sonido en el centro sale exactamente como entró.
- **Amount** fija la cantidad de crossfeed.

Usa el botón de encendido de su ventana para comparar con y sin él.

## Headphone Speaker Emulation

Dos altavoces en una sala, con auriculares. Elige un modelo con los botones de arriba. En ambos modelos, **Ambience** ajusta el volumen de la sala frente a los altavoces (al mínimo, Off, queda solo el sonido directo de los altavoces). Estéreo.

![Headphone Speaker Emulation, con su modelo Natural](images/speaker-emulation@2x.png)

### Classic

El sonido de una sala de control: el Headphone Crossfeed, con algunas reflexiones tempranas y el sonido de la sala.

- **Size** hace que las reflexiones de la sala lleguen más tarde y que su sonido dure más, o al revés.
- **Damping** acorta el tiempo que resuenan los agudos, para una sala más seca y oscura.

### Natural

Una sala que tú configuras. Calcula las reflexiones de cada pared, del suelo y del techo, las resonancias graves de la sala y cuánto tiempo resuena, todo oído a través de una cabeza medida en una cámara anecoica. Empieza como una sala de control bien tratada: a partir de ahí, cambia el tamaño de la sala, baja Treatment para una sala que resuene más, o sube Reflections para oír sus paredes con más claridad.

La sala:

- **Width**, **Length** y **Height** ajustan su tamaño.
- **Treatment** ajusta cuánto absorben sus paredes, de desnudas a muy tratadas.
- **Finish** define de qué están hechos el tratamiento y el suelo. **Panels**, paneles porosos y moqueta, absorbe los agudos al menos tanto como los medios, así que el sonido se oscurece al apagarse. **Wood**, listones de madera y suelo de madera, absorbe los medios más que los agudos, para una sala más brillante.
- **Reflections** ajusta cuánto del sonido vuelve como reflexiones claras, en lugar de dispersarse en el sonido de la sala.
- **Console** añade una mesa de mezclas delante de ti, cuya superficie refleja parte del sonido de los altavoces hacia tus oídos y bloquea parte de lo que llega del suelo.
- **Room EQ** corrige los graves de la sala, como lo haría el ecualizador de una sala de control.

Los altavoces:

- **Monitors** define su tipo: **Mains**, empotrados en la pared frontal, o altavoces **Midfield**, **Coaxial** o **Nearfield** a la altura de los oídos. Mains dispersan menos el sonido que los demás y llegan más abajo en los graves.
- **Distance** y **Angle** definen dónde están. Cada tipo de altavoz empieza a la distancia desde la que se suele escuchar, hasta que ajustes Distance tú mismo. Si la sala es demasiado pequeña para un ajuste, Distance y Angle muestran lo que cabe, y en una sala más grande vuelve tu ajuste.
- **Hold Level** mantiene los altavoces igual de fuertes a cualquier Distance, así que al alejarlos lo que más sube es la sala. Desactivado, suenan más bajo al alejarse, como los altavoces reales.
- Con Mains, te sientas donde te sitúa Distance. Con los demás, te sientas al 38 % del largo de la sala desde la pared frontal, o más atrás si los altavoces lo necesitan.

Tu cabeza:

- **Head** y **Pinna** ajustan esa cabeza a la tuya: una cabeza más grande oye los altavoces más separados, y unas orejas más grandes bajan los picos y valles de los agudos.
- Al cargar uno de sus [presets](curve-plugins.md#presets-de-un-solo-plug-in), **Head** y **Pinna** se quedan como están, porque se ajustan a tu cabeza y no a la sala.

Después de un cambio, Natural muestra **Updating…** mientras calcula la nueva sala, lo que puede tardar unos segundos si es grande y desnuda. Hasta entonces oyes los ajustes anteriores.

### Cómo calcula Natural su sala

Natural no reproduce la grabación de una sala. La calcula a partir de tus ajustes, como cuatro respuestas al impulso, de cada altavoz a cada oído, y hace pasar tu sonido por ellas sin latencia. Supone que tu cabeza permanece en una posición fija y orientada siempre en la misma dirección. Se componen de estas partes:

- **El sonido directo** llega desde la dirección de cada altavoz, con las diferencias de tiempo, nivel y tono entre los oídos que tiene una cabeza artificial. Proceden de las mediciones SADIE II de la Universidad de York.
- **Las primeras reflexiones** se calculan con el método de las fuentes imagen: cada pared, el suelo y el techo actúan como un espejo acústico, así que una reflexión se oye como otro altavoz situado detrás. Natural encuentra todos los recorridos de hasta tres rebotes, unos 40 por altavoz. La longitud del recorrido determina cuánto tarda y cuánto se debilita, cada superficie que toca absorbe una parte y el aire quita algo de agudos. Los altavoces emiten menos agudos hacia los lados, así que un recorrido que sale en ángulo es más apagado. Cada reflexión llega después a los oídos desde su propia dirección, a través de la cabeza.
- **Las superficies** absorben una parte distinta en cada frecuencia, según mediciones publicadas, y según la teoría en los graves más profundos. Las paredes desnudas son de placa de yeso y el suelo desnudo de hormigón, o de parqué con Wood. Treatment cubre una parte cada vez mayor de cada superficie: con paneles de fibra mineral, una trampa de graves en la pared trasera y moqueta o, con Wood, listones en las paredes laterales.
- **La dispersión** es lo que una pared devuelve en todas direcciones, en lugar de como un espejo. Las superficies irregulares dispersan poco en los graves y más hacia arriba, y Natural sigue para ello una curva publicada. Reflections ajusta su intensidad: lo que dispersa una pared se resta de las reflexiones claras y pasa al sonido difuso.
- **El sonido difuso** es lo que queda cuando hay demasiadas reflexiones para distinguirlas y llegan de todas partes. Es ruido, moldeado en bandas de tercio de octava. Cada banda se apaga en el tiempo que da la fórmula de reverberación de Eyring para el tamaño, las superficies y el aire de la sala. Su nivel depende de la distancia a los altavoces, de cuánto abren su sonido y de cuánto absorbe la sala. Crece a medida que llegan las primeras reflexiones, y se parece en los dos oídos tanto como en una cabeza real: casi igual en los graves y distinto en los agudos.
- **Los graves de la sala** se calculan aparte, porque las notas graves hacen resonar una sala en frecuencias concretas, algo que el ruido no puede imitar. Por debajo de la frecuencia de Schroeder, unos 100 Hz en la sala con la que empieza Natural, sigue cada reflexión hasta que el sonido se apaga. Sumadas, forman las resonancias de la sala y los picos y valles en tu asiento. En la octava superior, esto se funde con las demás partes. Una sala grande y desnuda tiene millones de estas reflexiones, y por eso es la que más tarda en actualizarse.
- **La consola** es demasiado pequeña para reflejar ondas largas, así que refleja los medios y los agudos, pero pocos graves. Del mismo modo, te tapa los medios y agudos de las reflexiones que pasarían a través de ella.

La sala es siempre una caja rectangular, vacía salvo por la consola.
