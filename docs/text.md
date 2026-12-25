# Texto en escala de grises

El módulo opcional `sakurakit_text` dibuja sobre una superficie existente. Se activa con `SK_TEXT` y requiere las cabeceras de FreeType y HarfBuzz con integración de FreeType, localizables con pkg-config. En Ubuntu se pueden usar los paquetes `libfreetype-dev`, `libharfbuzz-dev` y, para las pruebas, `fonts-dejavu-core`. El programa elige su fuente. El repositorio no incluye archivos tipográficos.

```sh
rtk proxy cmake -S . -B build-text -DSK_TEXT=ON \
  -DSK_TEXT_TEST_FONT=/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf
rtk proxy cmake --build build-text --target test-text
rtk proxy ctest --test-dir build-text -R '^text$' --output-on-failure
```

## Contrato

- Abrir un `sk_font` por tamaño y reutilizarlo en un único hilo. `sk_text_open` toma la primera cara escalable de una fuente con mapa Unicode y admite alturas de 1 a 256 píxeles. Devuelve NULL si falla. Al terminar, liberar el recurso con `sk_text_close`.
- La entrada es una cadena UTF-8 terminada en cero, de una sola línea de hasta 4096 bytes y 8192 glifos. Se rechazan secuencias mal formadas, controles C0/C1 y separadores de línea y párrafo. HarfBuzz identifica la dirección y la escritura. Dividir previamente las líneas que mezclen direcciones, escrituras o fuentes. Si falta un carácter se usa el glifo de sustitución de la fuente.
- `sk_text_measure` informa del avance, que incluye espacios, y del rectángulo que contiene los mapas de bits. Las coordenadas `left` y `top` son desplazamientos con signo relativos al origen y a la línea base. El eje Y crece hacia abajo. Para centrar la caja en X se puede usar `((int32_t)sk_width(s) - (int32_t)m.width) / 2 - m.left`. Medir también rasteriza los glifos. Conviene guardar las medidas si se reutiliza la etiqueta.
- `sk_text_draw` aplica la cobertura como alfa sobre el gris ya dibujado. Solo marca los segmentos modificados de cada fila, con un búfer auxiliar de 256 bytes además de los recursos internos de las bibliotecas. Se limita cada mapa de glifo a 2048 píxeles por eje. El resultado es `SK_OK` si se modificaron píxeles o `SK_IDLE` si todos quedaron fuera o sin cambios. Los errores se indican con códigos negativos. Un fallo del rasterizador en mitad del dibujo puede dejar la línea parcialmente dibujada. La aplicación decide cuándo llamar a `sk_present`.

## Referencias verificadas

Se probó con FreeType 2.13.2 y HarfBuzz 8.3.0. La integración usa [hb-ft](https://github.com/harfbuzz/harfbuzz/blob/8.3.0/src/hb-ft.h), la [lectura UTF-8 y las propiedades del segmento](https://github.com/harfbuzz/harfbuzz/blob/8.3.0/src/hb-buffer.cc) y [hb_shape_full](https://github.com/harfbuzz/harfbuzz/blob/8.3.0/src/hb-shape.h). FreeType aporta [configuración del tamaño y rasterización](https://github.com/freetype/freetype/blob/VER-2-13-2/include/freetype/freetype.h) y define el [paso de fila de FT_Bitmap](https://github.com/freetype/freetype/blob/VER-2-13-2/include/freetype/ftimage.h#L210-L218).

## Fuentes de reserva y alto de línea

`sk_text_has(font, codepoint)` indica si la fuente tiene el carácter, para elegir otra cuando falta. `sk_text_line(font, &ascender, &height)` devuelve, en píxeles, la distancia del borde superior de la línea a su base y entre bases consecutivas.
