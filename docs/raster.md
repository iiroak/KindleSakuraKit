# Dibujar una página Gray8

[sk_raster.h](../include/sk_raster.h) recibe una imagen ya decodificada, con un byte por píxel. El valor 0 es negro y 255 es blanco. El propietario de la imagen conserva su memoria y debe mantenerla accesible mientras dure la operación. Se permite relleno al final de las filas. La última fila puede terminar en su último píxel. La imagen de entrada y la superficie de salida deben ocupar regiones de memoria separadas.

## Ajustar una imagen a la pantalla

Esta función centra la imagen a escala y borra los márgenes de la página anterior. El programa decide cuándo llamar a `sk_present` para incluir el pie de página u otros elementos en el mismo refresco.

```c
#include "sk_raster.h"

int draw_page(sk_surface *screen, const sk_gray8 *page)
{
    sk_rect box;
    uint32_t w = sk_width(screen), h = sk_height(screen);
    int result = sk_raster_fit(page, NULL, 0, w, h, &box);
    if (result != SK_OK) return result;
    result = sk_fill(screen, 0, 0, w, h, 255);
    if (result != SK_OK) return result;
    return sk_raster_draw(screen, page, NULL, (int32_t)box.x, (int32_t)box.y,
                          box.width, box.height, 0, SK_BILINEAR);
}
```

- **Recorte y zoom.** Ambos métodos aceptan un `sk_rect` de origen en lugar de NULL. Debe tener dimensiones positivas y caber en la imagen original. Para ampliar una viñeta, recorta sus coordenadas y ajusta solo ese rectángulo. Desplazar el destino con valores negativos muestra la parte visible sin volver a calcular la escala.
- **Rotación.** Los ángulos aceptados son 0, 90, 180 y 270 grados en sentido horario, después de aplicar el recorte. Usa el mismo ángulo en el ajuste y el dibujo.
- **Proporciones.** `sk_raster_fit` conserva la relación de aspecto, redondea al píxel más cercano, con un mínimo de un píxel, y centra dentro de las dimensiones solicitadas. Admite ampliar imágenes pequeñas. `sk_raster_draw` utiliza exactamente el tamaño de destino proporcionado.
- **Filtro.** `SK_NEAREST` toma la muestra más cercana al centro del píxel. `SK_BILINEAR` mezcla las cuatro vecinas, limita las muestras al recorte y utiliza pesos enteros en pasos de 1/256. Ambos filtros pueden generar aliasing en reducciones grandes. Si el decodificador permite reducir antes, conviene comparar tiempos y detalle en cada tamaño.
- **Tramado.** Añade `| SK_DITHER16` al filtro para obtener 16 tonos de gris mediante una matriz ordenada Bayer de 4 × 4. El patrón queda anclado a las coordenadas de pantalla. Actívalo por separado del tramado del dispositivo para evitar aplicarlo dos veces.

## Recursos y errores

Sin giro, cambio de escala ni tramado, se copia directamente con `sk_blit`. Para las demás operaciones se precalculan hasta 128 columnas a la vez y se escribe cada tramo visible mediante `sk_blit`. La memoria auxiliar de esas dos tablas en una plataforma de 32 bits con `sizeof(size_t) == 4` y alineación natural es de 1664 bytes, más las variables locales y la pila de llamadas. No se reserva otra imagen completa. Solo se marca el área visible antes de la presentación.

El dibujo devuelve `SK_IDLE` si el destino tiene ancho o alto cero o queda fuera de la pantalla. Devuelve `SK_INVALID` si los datos, el ángulo, las opciones o el recorte son inválidos. Una escritura visible durante una presentación devuelve `SK_BUSY`. El ajuste exige dimensiones de destino positivas y deja intacto el parámetro de salida si falla.

Ejecuta `ctest --test-dir build -R raster --output-on-failure` después de compilar con pruebas activadas. El [conjunto de pruebas](../tests/raster.c) cubre los giros, las dimensiones extremas, el solapamiento, los dos filtros y los 256 valores de entrada del tramado.

## Escalado de grises y SVG

`sk_vector.h` forma parte del núcleo:

- `sk_scale_gray` reescala un mapa de grises a memoria propia: promedio por área al reducir y bilineal al ampliar.
- `sk_svg_render` dibuja un SVG (hasta 1 MiB y 2048 × 2048) en dos planos, gris y cobertura, conservando la proporción y centrado. Usa [nanosvg](../third_party/nanosvg/SOURCE) (licencia zlib).
