# KindleSakuraKit

Biblioteca de tinta electrónica con una API en C para compartir entre aplicaciones. El primer objetivo es el Kindle Paperwhite de 12.ª generación en vertical. El núcleo funciona también en Linux sin dispositivo y sin KOReader.

Esta versión inicial incluye superficies grises, presentación por regiones, una política de limpieza, clientes de LuaJIT y Rust, y un adaptador experimental para el panel mediante FBInk. Falta implementar entrada táctil, tipografía, gestión de energía y widgets. SakuraReader sigue funcionando con su motor actual.

## Probar en Linux

Se necesita CMake 3.16 o posterior, un compilador C11, Rust con Cargo y LuaJIT. El núcleo C por separado solo necesita CMake y C11.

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

## Compilación ARMv7

```sh
rtk proxy ./scripts/build-arm.sh
rtk proxy ./scripts/test-arm.sh
```

La compilación requiere Git, Docker y acceso a la revisión fijada de [FBInk](https://github.com/NiLuJe/FBInk/tree/c5235d1ba7d6b939924cca2508ec91f2e15eec03). Se puede proporcionar un checkout limpio de esa revisión en FBINK_DIR. El script usa una imagen de compilación cruzada fijada por digest y ejecuta la compilación sin red. Solo necesita los archivos del perfil mínimo de FBInk para Kindle. El SDK queda en `build-arm/sdk`, con cabeceras, bibliotecas estáticas, licencias y la demo `bin/sk-grays`.

La segunda orden necesita haber ejecutado las pruebas de Linux y tener qemu-arm en el PATH o indicar su ruta con QEMU_ARM. Ejecuta el núcleo y el adaptador con llamadas de pantalla simuladas y compara byte a byte la lista de Rust generada en ambas arquitecturas. La compilación ARM usa musl y enlace estático. La biblioteca compartida para LuaJIT se ha probado en Linux x86-64. Para cargarla en el LuaJIT de un Kindle hará falta compilarla para la ABI y la libc de ese proceso.

## Estado del Paperwhite 12

El [adaptador](src/kindle.c) comprueba el modelo que identifica FBInk, MediaTek, el formato Y8 sin inversión, la resolución y el espacio para todas las filas. Rechaza otros modelos. Presenta solo el rectángulo pendiente, respeta el relleno de cada fila y espera a que termine la actualización. La API de [FBInk](https://github.com/NiLuJe/FBInk/blob/c5235d1ba7d6b939924cca2508ec91f2e15eec03/fbink.h) proporciona el acceso al panel. Solo puede existir una sesión de pantalla por proceso. Hay que cerrarla antes de rotar o suspender el equipo.

La demo [sk-grays](examples/kindle.c) requiere la opción explícita `--show-grays` para escribir 16 franjas en la pantalla. Es una prueba de laboratorio para un proceso con acceso exclusivo al panel. No gestiona el entorno de Amazon, la suspensión ni la restauración del contenido anterior. La compilación y las pruebas automáticas no transfieren archivos ni abren pantallas físicas.

Queda pendiente medir en un PW12 real la identificación del panel, la orientación, los tonos, los residuos, el tiempo hasta imagen legible y el consumo. La prueba en QEMU cubre ejecución ARM y lógica de presentación. La prioridad posterior es integrar una sola ruta de lectura de SakuraReader detrás de un selector reversible y comparar con el comportamiento actual. Los Kindle anteriores quedan fuera del soporte inicial.

## Licencia

GPL-3.0-only con atribución según el apartado 7(b). Véanse [LICENSE](LICENSE) y [NOTICE](NOTICE). La compilación opcional incorpora FBInk bajo GPL-3.0-or-later. Conservar la revisión de sus fuentes, sus licencias y los avisos correspondientes al distribuir el SDK.
