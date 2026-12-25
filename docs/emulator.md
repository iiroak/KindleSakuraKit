# Emulador de pantalla de KindleSakuraKit

`sakura-emu` muestra las superficies de KindleSakuraKit con SDL3. La primera vista es una carta de prueba con tres páginas para comprobar contraste, tramas y escalado. También abre una página gris en formato PGM. La ventana se ajusta al tamaño del escritorio manteniendo la proporción. Las capturas siempre conservan la resolución lógica completa.

## Compilar y abrir

Con el paquete de desarrollo SDL3 instalado, desde la raíz del proyecto ejecuta lo siguiente en una sesión con escritorio.

```sh
rtk proxy cmake -S . -B build-sdl -DSK_SDL=ON
rtk proxy cmake --build build-sdl --target sakura-emu -j2
rtk proxy build-sdl/sakura-emu --size 1272x1696 --ghost 15 --interval 6
```

Si SDL3 no dispone de configuración CMake, pasa al configurar `-DSK_SDL_INCLUDE_DIR=/ruta/include` con el directorio que contiene `SDL3/SDL.h` y `-DSK_SDL_LIBRARY=/ruta/libSDL3.so.0` con la biblioteca correspondiente. La integración se ha probado con SDL 3.4.0. Por defecto, el SDK y los paquetes ARM prescinden del emulador.

## Trabajo sin escritorio

```sh
rtk proxy ctest --test-dir build-sdl -R sdl --output-on-failure
rtk proxy env SDL_VIDEO_DRIVER=offscreen SDL_RENDER_DRIVER=software build-sdl/sakura-emu --snapshot build-sdl/inicial.pgm
rtk proxy env SDL_VIDEO_DRIVER=offscreen SDL_RENDER_DRIVER=software build-sdl/sakura-emu --self-test --ghost 20 --capture build-sdl/final.pgm
```

La opción `--snapshot` guarda la primera presentación y termina. `--capture` guarda al finalizar la sesión. Sin una de las opciones `--self-test` o `--snapshot`, el emulador espera entradas. Para lanzar una prueba sin pantalla se emplea el controlador `offscreen` con renderizado por software. La autoprueba genera sus propios eventos y no requiere cambiar permisos.

`--self-test` simula el paso de página con el ratón, comprueba la región del marcador, amplía con dos contactos, desplaza la página y prueba giro y tramado. Por último solicita una limpieza y verifica que los píxeles del panel simulado coinciden con la superficie. CTest comprueba además que el emulador reproduce una página PGM a su resolución original byte por byte y rechaza una página truncada y un tamaño inválido.

## Abrir una imagen propia

Después de ejecutar `./scripts/test.sh`, puedes usar la imagen de prueba de Rust con la siguiente orden.

```sh
rtk proxy env SDL_VIDEO_DRIVER=offscreen SDL_RENDER_DRIVER=software build-sdl/sakura-emu --size 600x800 --pgm build/list.pgm --snapshot build-sdl/copia.pgm
rtk proxy cmp build/list.pgm build-sdl/copia.pgm
```

`--pgm` acepta una sola [imagen PGM binaria P5](https://netpbm.sourceforge.net/doc/pgm.html), máximo de gris 255, hasta 16 MiB de píxeles, hasta 65535 píxeles por lado y cabecera de unos 4 KiB como máximo. Tras el valor 255 se consume un solo carácter de espacio en blanco. El primer píxel puede valer 10, 32 o 35. La página se centra y encaja en la pantalla sin barras de diagnóstico superpuestas. Se deshabilitan la navegación entre páginas y el marcador. Usa una ruta de salida distinta de la entrada.

## Controles

| Acción | Control |
|---|---|
| Página anterior o siguiente | Flechas izquierda y derecha, espacio para avanzar, toque en la mitad correspondiente o deslizamiento horizontal sin ampliación |
| Zoom entre 100 y 400 % | `+`, `-` o distancia entre dos dedos. `0` restablece la vista |
| Desplazamiento | Arrastre con el ratón o un dedo durante el zoom |
| Girar 90 grados | `R` |
| Alternar tramado de 16 tonos | `D` |
| Alternar marcador con un refresco localizado | `M` |
| Limpieza completa | Intro o mantener pulsado |
| Mostrar/ocultar bordes de región y modo | `O` (o `--overlay`) |
| Guardar en la ruta de captura o en `sakura-emu.pgm` | `S` |
| Salir | Escape o cerrar la ventana |

`--profile <id>` aplica la resolución e intervalo de un perfil de `sk_device_find` (`pw12`, `pw11`, `basic11`, `scribe`, `small`). `--size` acepta de 128 a 4096 píxeles por lado. El valor predeterminado es 1272 × 1696. `--interval` acepta de 0 a 10000 pasos de página y por defecto vale 6. Cero desactiva la limpieza periódica. `--ghost` conserva en las zonas actualizadas del 0 al 100 % del gris anterior hasta la próxima limpieza. Su valor inicial es cero. Esta mezcla sirve para visualizar residuos artificiales. La duración y los residuos reales del panel requieren pruebas físicas.

## Superposición de regiones y reproducción determinista

- `--overlay` (o la tecla `O`) dibuja un borde de 2 px sobre la textura de SDL3 alrededor de la última región entregada: rojo para `CLEAN`, azul para `PAGE` y verde para `UI`. No modifica `sk_surface` ni `sk_panel`, por lo que `--capture` y `--snapshot` conservan los píxeles exactos del panel.
- `--replay <archivo>` ejecuta una secuencia determinista en modo oculto usando las marcas de tiempo explícitas del archivo (sin depender de `SDL_GetTicks`) y guarda el resultado final si se indica `--capture`. Se admiten comentarios `#`, líneas vacías y las órdenes `DOWN <id> <x> <y> <ms>`, `MOVE <id> <x> <y> <ms>`, `UP <id> <x> <y> <ms>`, `TICK <ms>`, `CANCEL <ms>` y `KEY <LEFT|RIGHT|SPACE|RETURN|PLUS|MINUS|0|R|D|M|O>`. Cualquier línea inválida o archivo inexistente termina con código distinto de cero.

La integración sigue las API de [presentación lógica](https://wiki.libsdl.org/SDL3/SDL_SetRenderLogicalPresentation), [conversión de coordenadas de ratón y dedos en SDL 3.4.0](https://github.com/libsdl-org/SDL/blob/release-3.4.0/src/render/SDL_render.c#L2861-L2897), [escritura de regiones en la textura](https://wiki.libsdl.org/SDL3/SDL_LockTexture) y [espera de eventos con plazo](https://wiki.libsdl.org/SDL3/SDL_WaitEventTimeout). La espera usa el tiempo que falta para reconocer una pulsación larga. Si no hay temporizador, se bloquea hasta la siguiente entrada.
