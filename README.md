# KindleSakuraKit

Biblioteca de tinta electrónica con una API en C para compartir entre aplicaciones. El primer objetivo es el Kindle Paperwhite de 12.ª generación en vertical. El núcleo funciona también en Linux sin dispositivo y sin KOReader.

El núcleo incluye superficies grises, presentación por regiones, una política de limpieza, transformación de imágenes, gestos, controles básicos y un panel en memoria. La biblioteca C proporciona clientes de LuaJIT y Rust. El adaptador FBInk para el panel real sigue en pruebas. SakuraReader conserva su motor actual.

| Necesidad | Módulo |
|---|---|
| Repetir una medición, guardar una captura y comparar JSON | [SakuraBench](docs/bench.md) |
| Usar el ratón o probar eventos sin escritorio | [Emulador SDL3](docs/emulator.md) |
| Detectar toques, pulsaciones, arrastre, deslizamiento y pellizco | [Gestos](docs/input.md) |
| Centrar, recortar, ampliar, rotar y tramar píxeles grises | [Raster](docs/raster.md) |
| Decodificar JPEG, PNG y WebP | [Imágenes](docs/image.md) |
| Medir y dibujar texto UTF-8 | [Tipografía](docs/text.md) |
| Calcular celdas visibles, detectar toques en listas y actualizar barras de progreso | [Disposición y progreso](include/sk_layout.h) |
| Seleccionar perfiles de resolución, DPI y memoria objetivo | [Perfiles de dispositivos](include/sk_device.h) |
| Acotar memoria por módulo y cachear recursos con política LRU | [Memoria y caché](docs/memory.md) |
| Planificar precarga de páginas con cancelación por generación | [Precarga](include/sk_prefetch.h) |
| Coordinar temporizadores y tareas cooperativas sin sondeo continuo | [Bucle de eventos](docs/power.md) |
| Simular o leer batería, luz frontal, temperatura, suspensión y recuperación | [Energía](docs/power.md) |
| Leer pantallas táctiles Linux/Kindle (`evdev` MT Type B) sin sondeo continuo | [Entrada táctil](docs/touch.md) |
| Dibujar temas, layouts, foco, botones, sliders, diálogos, menús y teclado virtual | [Interfaz E-Ink](docs/ui.md) y [evaluación frente a LVGL](docs/ui-architecture.md) |
| Ejecutar aplicaciones de demostración independientes | [Visor](examples/demo_viewer.c), [tareas](examples/demo_tasks.c), [biblioteca](examples/demo_library.c) y [diagnóstico](examples/demo_diag.c) |

## Probar en Linux

Para la suite básica se necesita CMake 3.16 o posterior, un compilador C11, Python 3, Rust con Cargo y LuaJIT. Sin pruebas ni clientes, el núcleo C solo requiere CMake y C11.

```sh
rtk proxy ./scripts/test.sh
```

El script compila y prueba el núcleo y ambos clientes. Busca LuaJIT en el PATH y, como segunda opción, en el emulador de un checkout vecino de SakuraReader. Se puede indicar el ejecutable con la variable LUAJIT. Los ejemplos exportan una [lista de lectura en Rust](bindings/rust/README.md) y una [página sintética en LuaJIT](bindings/lua/README.md) a `build/list.pgm` y `build/lua.pgm`.

Para usar solo C, compilar las versiones estática y compartida con los siguientes comandos.

```sh
rtk proxy cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
rtk proxy cmake --build build -j2
rtk proxy ctest --test-dir build --output-on-failure
```

## Pruebas opcionales de escritorio

El emulador, la decodificación y las fuentes se activan con `SK_SDL`, `SK_IMAGE` y `SK_TEXT`. Los tres son opcionales. La suite de escritorio requiere Python con Pillow, pkg-config, SDL 3.2 o superior, TurboJPEG, libpng, libwebp, FreeType, HarfBuzz y DejaVu Sans. Si están disponibles los paquetes de desarrollo, ejecutar lo siguiente.

```sh
rtk proxy ./scripts/test-desktop.sh
```

La opción `--ubuntu-local` sirve en una estación Ubuntu 24.04 x86-64 con índices de APT actualizados, Python con Pillow y una biblioteca SDL 3.4.0 local. Usa la biblioteca indicada por `SK_SDL_LIBRARY` o busca la del emulador vecino. Descarga las cabeceras de SDL y los paquetes de desarrollo en un directorio temporal, ejecuta las pruebas y elimina ese entorno sin instalar paquetes. En este modo se conservan los resultados en `build/diagnostics/`. Allí se encuentran la carta, las capturas del emulador y tres informes JSON.

```sh
rtk proxy ./scripts/test-desktop.sh --ubuntu-local
```

## Cómo funciona

El nombre de la biblioteca y de los módulos de LuaJIT y Rust es `sakurakit`. La [API C](include/sakurakit.h) usa objetos opacos y tipos de tamaño explícito. Cualquier lenguaje que pueda invocar la ABI de C puede implementar su propio cliente. La primera versión se ha probado con LuaJIT por FFI y Rust mediante enlace estático.

1. Crear una superficie con `sk_create(ancho, alto, intervalo)`. Un píxel ocupa un byte. El negro vale 0 y el blanco 255. Una superficie de 1272 × 1696 reserva 2 157 312 bytes para los píxeles, unos 2,06 MiB. El límite de 16 MiB se aplica a cada superficie individual.
2. Dibujar con `sk_fill` y `sk_blit`. La aplicación proporciona píxeles ya decodificados. Las escrituras se recortan a la pantalla. Se acumula el rectángulo que contiene todas las escrituras desde la última presentación, sin comparar píxeles.
3. Llamar una vez por cuadro a `sk_present`. El adaptador recibe el búfer completo, su paso en bytes, el rectángulo y el modo. Debe consumir los datos de forma síncrona y devolver cero si la presentación fue aceptada. Las llamadas sin cambios devuelven SK_IDLE salvo al solicitar una limpieza explícita.
4. Liberar con `sk_destroy`. Una superficie pertenece a un hilo. Los punteros entregados al callback solo se usan durante la llamada. El adaptador debe evitar la reentrada.

| Intención | Política | Modo solicitado en PW12 |
|---|---|---|
| SK_UI | Presentar la zona escrita sin contar una página | AUTO |
| SK_PAGE | Contar un paso de página aceptado | REAGL |
| SK_CLEAN | Limpiar toda la pantalla y reiniciar el contador | GC16 con destello |

La primera presentación siempre limpia. Un intervalo de seis en lectura continua produce limpiezas en las presentaciones 1, 7 y 13. Cero desactiva las limpiezas periódicas. El adaptador recibe la decisión final y no debe agregar un segundo contador. Si falla el envío o la espera, la superficie conserva la región y el contador para reintentar. Un fallo de espera puede ocurrir después de que el hardware haya recibido la orden.

### Listas grandes y barras de progreso

`sk_grid` describe una lista de altura fija o una cuadrícula mediante su área, número de columnas, altura de fila, número de elementos y desplazamiento vertical. Iterar desde el primer índice hasta el límite exclusivo de `sk_grid_range`. Solo se dibujan las celdas visibles de `sk_grid_cell`, incluidas las filas parciales. `sk_grid_hit` resuelve el índice de un toque sin reservar memoria por elemento. `sk_progress` dibuja únicamente el tramo que cambia entre dos valores. Inicializar la pista con el color de fondo.

## Compilación ARMv7

```sh
rtk proxy ./scripts/build-arm.sh
rtk proxy ./scripts/test-arm.sh
```

La compilación requiere Git, Docker y acceso a la revisión fijada de [FBInk](https://github.com/NiLuJe/FBInk/tree/c5235d1ba7d6b939924cca2508ec91f2e15eec03). Se puede proporcionar un checkout limpio de esa revisión en FBINK_DIR. El script usa una imagen de compilación cruzada fijada por digest y ejecuta la compilación sin red. Solo necesita los archivos del perfil mínimo de FBInk para Kindle. El SDK queda en `build-arm/sdk`, con cabeceras, bibliotecas estáticas, licencias y la demo `bin/sk-grays`.

La segunda orden requiere las pruebas de Linux y qemu-arm en el PATH o la variable QEMU_ARM. Ejecuta el núcleo, simulador de panel, gestos, raster, disposición, perfiles, memoria, precarga, bucle de eventos, energía, interfaz E-Ink, adaptador simulado, SakuraBench y la lista de Rust. Compara la lista de Rust byte a byte con el resultado de Linux. La compilación ARM del SDK usa musl y enlace estático, con las herramientas de diagnóstico `sk-grays`, `sakura-bench` y las cuatro demos (`sk-demo-viewer`, `sk-demo-tasks`, `sk-demo-library`, `sk-demo-diag`).

Para empaquetar también los módulos opcionales `SK_IMAGE` (TurboJPEG, libpng, libwebp) y `SK_TEXT` (FreeType, HarfBuzz) con enlace estático ARMv7 musl y salida `--kindle` en `sakura-page` y `sakura-chart`:

```sh
rtk proxy ./scripts/build-arm-media.sh
rtk proxy ./scripts/test-arm-media.sh
```

`build-arm-media.sh` descarga seis tarballs fijados por SHA-256 (`zlib 1.3.1`, `libpng 1.6.44`, `libjpeg-turbo 3.0.4`, `libwebp 1.4.0`, `freetype 2.13.3` y `harfbuzz 10.1.0`), los compila sin red en Docker y deja el SDK completo en `build-arm-media/sdk` (reutiliza las bibliotecas ya compiladas salvo con `--rebuild-deps`). `test-arm-media.sh` valida `test-text`, `sakura-chart` y `tests/image.py` bajo `qemu-arm`.

### LuaJIT en ARM

Para probar un LuaJIT ARM de glibc se proporciona otra configuración de compilación. Se ha verificado con QEMU y un entorno ARM Linux de desarrollo. Usa un compilador GCC para ARM hard-float y una raíz ARM con `lib/ld-linux-armhf.so.3`. Indicar mediante CC el compilador si difiere de arm-linux-gnueabihf-gcc. Ejecutar antes la suite básica para producir `build/lua.pgm`.

```sh
rtk proxy env ARM_LUAJIT=/ruta/al/luajit-arm QEMU_LD_PREFIX=/ruta/raiz-arm \
    ./scripts/test-arm-lua.sh
```

El script acepta opciones adicionales de CMake como `-DCMAKE_SYSROOT=/ruta/sysroot`. Compila la biblioteca compartida, ejecuta las pruebas de LuaJIT y compara el PGM de ARM con el de Linux. La ejecución emulada no garantiza que la biblioteca del firmware acepte las mismas versiones de símbolos.

## Estado del Paperwhite 12

El [adaptador](src/kindle.c) comprueba el modelo que identifica FBInk, MediaTek, el formato Y8 sin inversión, la resolución y el espacio para todas las filas. Rechaza otros modelos. Presenta solo el rectángulo pendiente, respeta el relleno de cada fila y espera a que termine la actualización. La API de [FBInk](https://github.com/NiLuJe/FBInk/blob/c5235d1ba7d6b939924cca2508ec91f2e15eec03/fbink.h) proporciona el acceso al panel. Solo puede existir una sesión de pantalla por proceso. Hay que cerrarla antes de rotar o suspender el equipo.

La demo [sk-grays](examples/kindle.c) requiere la opción explícita `--show-grays` para escribir 16 franjas en la pantalla. Es una prueba de laboratorio para un proceso con acceso exclusivo al panel. No gestiona el entorno de Amazon, la suspensión ni la restauración del contenido anterior. La compilación y las pruebas automáticas no transfieren archivos ni abren pantallas físicas.

Queda pendiente medir en un PW12 real la suspensión/reanudación, calibración táctil, residuos en sesiones largas y consumo energético. Los resultados de la primera validación física (11 suites unitarias, 4 demos, `sk-grays` con 16 niveles exactos, `sakura-bench --kindle` y rutas `sysfs`) están en [docs/pw12-validation.md](docs/pw12-validation.md). La prioridad posterior es integrar una sola ruta de lectura de SakuraReader detrás de un selector reversible y comparar con el comportamiento actual. Los Kindle anteriores quedan fuera del soporte inicial.

## Licencia

GPL-3.0-only con atribución según el apartado 7(b). Véanse [LICENSE](LICENSE) y [NOTICE](NOTICE). La compilación opcional incorpora FBInk bajo GPL-3.0-or-later. Conservar la revisión de sus fuentes, sus licencias y los avisos correspondientes al distribuir el SDK.
