# Imágenes de manga

`SK_IMAGE=ON` activa la biblioteca `sakurakit_image` y la utilidad `sakura-page`. Con los paquetes de desarrollo disponibles por pkg-config, se compila así.

```sh
rtk proxy cmake -S . -B build-images -DSK_IMAGE=ON
rtk proxy cmake --build build-images -j2
rtk proxy ctest --test-dir build-images --output-on-failure
rtk proxy build-images/sakura-page pagina.jpg build-images/pagina.pgm --width 1272 --height 1696 --budget-mib 16 --dither
```

La utilidad escribe una imagen PGM y muestra en JSON las dimensiones decodificadas y el rectángulo final. Se puede abrir en [el emulador](emulator.md) mediante `--pgm`. Admite giro horario mediante `--rotate 90`, `180` o `270` y muestreo de vecino más próximo con `--nearest`. Por defecto usa interpolación bilineal y conserva 256 grises. `--dither` aplica tramado ordenado a 16 niveles.

## Contrato y consumo

1. Pasar los bytes de la imagen a [sk_image_decode](../include/sk_image.h) junto con el tamaño de la ventana y un presupuesto de salida en bytes. Para giros de 90 o 270 grados intercambiar las dimensiones de la ventana.
2. Obtener la vista prestada con `sk_image_view`. Elegir la región de origen y dibujarla con [sk_raster_fit y sk_raster_draw](raster.md). El cliente decide cuándo refrescar el destino.
3. Liberar con `sk_image_destroy`. La vista caduca al liberar la imagen. Se puede liberar antes de presentar la superficie dibujada.

La API reconoce el contenido por su firma. Admite entradas de hasta 32 MiB, lados de hasta 65535 píxeles y hasta 48 × 1024² píxeles de origen. El búfer de salida del decodificador tiene un techo de 48 MiB. La utilidad solicita 16 MiB por defecto. Estos límites no incluyen los bytes de entrada, superficies de destino, memoria interna de los códecs ni el resto de la aplicación. Un presupuesto insuficiente devuelve error.

| Códec | Tratamiento |
|---|---|
| JPEG | Decodificación a gris con reducción nativa 1, ½, ¼ o ⅛. Se elige la mayor reducción que cubre el ajuste proporcional. CMYK e YCCK se convierten con las tintas invertidas, como las guarda Adobe. Se rechazan las advertencias del decodificador, salvo las que no afectan a la imagen (bytes sobrantes entre marcadores, versión JFIF o Adobe desconocida). |
| PNG | Decodificación en gris de tamaño original, componiendo transparencias sobre blanco. El presupuesto debe admitir la imagen entera. |
| WebP | Imágenes estáticas o el primer cuadro de una animación, reducción de resolución y búfer temporal externo (`MODE_RGB` de 3 bytes/px sin alfa, `MODE_RGBA` de 4 bytes/px con alfa). Composición sobre blanco cuando procede y compactación en el mismo bloque. |
| GIF | Primer cuadro a tamaño original sobre blanco, con o sin entrelazado. |

El presupuesto de una vista previa puede sacrificar detalle para el zoom. Conservar el archivo original y pedir otra decodificación con una ventana mayor al ampliar. La utilidad no aplica EXIF automáticamente.

Pruebas con [TurboJPEG 2.1.5](https://github.com/libjpeg-turbo/libjpeg-turbo/blob/2.1.5/turbojpeg.h#L1145-L1211), [libpng 1.6.43](https://github.com/pnggroup/libpng/blob/v1.6.43/png.h#L2748-L2780) y [libwebp 1.3.2](https://github.com/webmproject/libwebp/blob/v1.3.2/src/webp/decode.h#L391-L454). Los archivos de prueba se generan localmente con Pillow.
