# SakuraBench

Este programa permite comparar cambios de dibujo y de la política de refresco sin abrir la pantalla del Kindle. Se compila con el núcleo C en Linux y en el perfil ARM. Por defecto crea un panel en memoria de 1272 × 1696, usa un intervalo de seis pasos y presenta 24 cuadros. La primera presentación cuenta como limpieza. El resultado es un objeto JSON en la salida estándar.

```sh
rtk proxy build/sakura-bench --scenario pages --frames 24 >build/pages.json
rtk proxy build/sakura-bench --scenario ui --frames 24 >build/ui.json
rtk proxy build/sakura-bench --scenario raster --frames 24 >build/raster.json
rtk proxy build/sakura-bench --width 600 --height 800 --ghost 15 --frames 2 --snapshot build/residuo.pgm
```

| Escenario | Qué dibuja | Qué permite comprobar |
|---|---|---|
| pages | 16 franjas de gris alternando el orden | Los ciclos de limpieza y cambios de página |
| ui | Un rectángulo de un cuarto del ancho por un cuarto del alto | El tamaño de la región tras la primera limpieza |
| raster | Imagen sintética de 96 × 128, con rotación, escalado bilineal y tramado | El coste del procesamiento de píxeles, excluyendo la decodificación |
| manga | Página sintética de manga de 400 × 534 con viñetas, tramas de semitonos y bocadillos | El escalado bilineal y tramado sobre contenido tipo manga |
| idle | Un único cuadro inicial seguido de esperas de 5 ms con `sk_input_timeout` sin sondeo | Consumo de CPU en reposo frente al tiempo de pared |

`--profile <id>` aplica resolución e intervalo desde `sk_device_find` (`pw12`, `pw11`, `basic11`, `scribe`, `small`). Las opciones `--width`, `--height` e `--interval` posteriores pueden sobrescribir sus valores. `--frames` acepta hasta 65535 iteraciones para pruebas prolongadas de fugas.

## Interpretar los resultados

- `backend` distingue el panel en memoria (`simulated`) del adaptador FBInk (`fbink`). QEMU simula la CPU y por sí mismo no simula un panel de tinta electrónica. Compara tiempos solo entre ejecuciones del mismo entorno, dispositivo y tipo de compilación.
- `sequence` registra los modos entregados al adaptador. F es limpieza, P es paso de página y U es actualización de interfaz. `submitted_pixels` suma el área solicitada por cuadro antes de la alineación física. Un píxel que recibe cuatro actualizaciones cuenta cuatro veces.
- `draw_ns`, `present_ns` y `frame_ns` contienen mediana, p95 y máximo en nanosegundos, usando rango más cercano, desde la primera presentación. Se usa el reloj monótono. La presentación simulada solo copia o mezcla píxeles. En el adaptador físico incluiría el envío y la espera del controlador. La estabilización visual requerirá observación del panel.
- `cpu_ns` mide CPU del proceso durante el bucle. `elapsed_ns` mide duración de pared del bucle. Excluyen la preparación, la captura a disco y el informe. `rss_start_kib` y `rss_end_kib` leen el RSS actual de `/proc/self/statm` al inicio y al final del bucle (0 si no está disponible) para vigilar fugas. `peak_rss_kib` es el máximo acumulado del proceso Linux al consultar el uso de recursos, incluido el arranque. Bajo QEMU puede reflejar memoria del emulador. `profile` registra el identificador aplicado o `null`.
- `--interval 0` desactiva limpiezas periódicas y conserva la inicial. `--ghost 0..100` representa el porcentaje del gris previo retenido en la región entregada al simulador en cada actualización sin limpieza. El valor predeterminado es cero. Es una aproximación visual independiente del tiempo, temperatura y controlador.

El comando de comparación exige la misma configuración, escenario y secuencia. La variación porcentual se calcula respecto del primer archivo. Si el valor inicial era cero se indica `null`. Con `--max-regression-pct <n>` el comando devuelve código 1 si `cpu_ns`, `peak_rss_kib`, `frame_ns.p95`, `draw_ns.p95` o `present_ns.p95` empeoran por encima de ese umbral.

```sh
rtk proxy build/sakura-bench --scenario pages --frames 24 >build/repeticion.json
rtk proxy python3 scripts/compare-bench.py build/pages.json build/repeticion.json --max-regression-pct 10
```

Para una medición repetible, alternar varias veces ambas compilaciones en el mismo equipo, con carga y temperatura similares. No extrapolar el tiempo de la máquina de desarrollo a un Kindle.

## Carta de referencia

Con `SK_TEXT=ON`, el ejecutable `sakura-chart` acepta una ruta de fuente y un destino PGM. Usa el propio motor de texto, la cuadrícula y el contador de refrescos. Incluye niveles de gris, líneas de uno a cuatro píxeles, caracteres claros y oscuros y una secuencia de trece presentaciones. Ver a escala 1:1 para revisar los detalles de un píxel.

```sh
rtk proxy build-desktop/sakura-chart /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf build-desktop/chart.pgm
rtk proxy build-desktop/sakura-emu --pgm build-desktop/chart.pgm --size 1272x1696
```

## Límite de las pruebas físicas

Solo la compilación con `SK_FBINK=ON` reconoce `--kindle`. Con esa opción explícita se escriben los patrones en el panel y se requieren 1272 × 1696 y control exclusivo de la pantalla. No se permiten capturas del simulador ni residuos sintéticos en ese modo. Las pruebas automáticas nunca pasan esa opción. Quedan pendientes la orientación, las formas de onda reales, residuos, consumo, reanudación y latencia desde el contacto hasta una imagen legible.
