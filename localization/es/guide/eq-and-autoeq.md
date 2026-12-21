# EQ para auriculares y AutoEQ

Curve puede configurar un Parametric EQ a partir de un perfil de auriculares medido, para que puedas corregir la respuesta en frecuencia de tus auriculares en todo el audio de tu Mac.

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
