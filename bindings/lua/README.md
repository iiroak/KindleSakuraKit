# Cliente de KindleSakuraKit para LuaJIT

El módulo carga `libsakurakit.so` y comprueba la ABI 1. Solo necesita LuaJIT con FFI y la biblioteca de KindleSakuraKit. Desde la raíz del proyecto, con la biblioteca compilada en `build/`, puedes probarlo con el ejecutable del proyecto vecino.

```sh
export LUA_PATH='bindings/lua/?.lua;;'
export LD_LIBRARY_PATH="$PWD/build"
rtk proxy ../SakuraReader/runtime/emu/luajit bindings/lua/test.lua
rtk proxy ../SakuraReader/runtime/emu/luajit bindings/lua/demo.lua build/lua.pgm
```

La demo genera una página de 600 × 800 píxeles en gris y comprueba las 13 presentaciones. La secuencia esperada es `FPPPPPFPPPPPF`, con limpieza en las páginas 1, 7 y 13.

## Ejemplo de uso

```lua
local sk = require("sakurakit")
local screen = sk.new(600, 800, 6)
screen:fill(20, 20, 560, 2, 0)
screen:present(sk.UI, function(pixels, stride, area, mode)
    print(area.x, area.y, area.width, area.height, mode)
    -- Aquí el adaptador de pantalla leería los píxeles correspondientes.
    return true
end)
screen:close()
```

- `sk.new(width, height, interval)` crea una superficie blanca. Un intervalo cero desactiva las limpiezas periódicas.
- `screen:size()` devuelve ancho y alto. `screen:close()` libera la memoria de inmediato. El recolector también la libera si omites el cierre.
- `screen:fill(x, y, w, h, gray)` usa 0 para negro y 255 para blanco.
- `screen:blit(x, y, w, h, data, stride)` acepta una cadena binaria o un arreglo creado con `ffi.new("uint8_t[?]", n)`. El paso de fila se mide en bytes y su valor predeterminado es el ancho.
- `screen:present(intent, submit)` admite `sk.UI`, `sk.PAGE` o `sk.CLEAN`. El modo recibido en `submit` ya incluye las decisiones de limpieza. El puntero de lectura parte de (0, 0) y solo vale durante la llamada. Para leer un píxel usa `pixels[y * stride + x]`.
- La función de presentación debe devolver `true` tras enviar la imagen. Si rechaza la imagen o lanza un error, `present` propaga el fallo y conserva la actualización pendiente. Usa `pcall` para gestionar el reintento. Evita llamar a métodos de la misma superficie durante la presentación.
- Las operaciones de dibujo y presentación devuelven `sk.OK` o `sk.IDLE`. Los errores se comunican mediante excepciones Lua. Una presentación sin cambios omite el envío salvo que se solicite `sk.CLEAN`.

## Pantalla simulada y gestos

```lua
local sk = require("sakurakit")
local screen = sk.new(600, 800, 6)
local panel = sk.panel(600, 800, 15)
local input = sk.input()
panel:present(screen, sk.PAGE)
input:feed(sk.DOWN, 1, 30, 40, 0)
local g = input:feed(sk.UP, 1, 30, 40, 50)
if g and g.type == sk.TAP then
    screen:fill(g.x, g.y, 20, 20, 0)
    panel:present(screen, sk.UI)
end
assert(panel:last().mode == sk.UI)
assert(panel:pixels():byte(40 * 600 + 30 + 1) == 38)
input:close()
panel:close()
screen:close()
```

- `sk.panel(width, height, ghost)` reserva un byte por píxel. El porcentaje de gris anterior que se conserva va de 0 a 100 y vale 0 por defecto. Se cambia con `panel:set_ghosting(percent)`. Las limpiezas eliminan el residuo simulado.
- `panel:present(screen, intent)` presenta una superficie del mismo tamaño y devuelve `sk.OK` o `sk.IDLE`. `panel:last()` devuelve `nil` antes de la primera actualización y una tabla con `area` y `mode` después.
- `panel:pixels()` copia el búfer visible a una cadena binaria de Lua. Para guardar sin esa copia usa `panel:save(path)`, que escribe PGM binario.
- `sk.input()` usa los valores predeterminados. Para personalizar los cuatro umbrales usa `sk.input({slop_px = 12, hold_ms = 500, swipe_px = 64, swipe_ms = 450})`.
- `input:feed(action, id, x, y, ms)` procesa `sk.DOWN`, `sk.MOVE` y `sk.UP` con hasta dos contactos. Usa milisegundos monótonos. Los identificadores y los tiempos se aceptan como enteros Lua de 0 a 2⁵³ − 1 o como `uint64_t` de FFI.
- `input:timeout(ms)` indica cuántos milisegundos esperar hasta `input:tick(ms)` o devuelve `nil` cuando se puede dormir hasta el próximo evento externo. Usa `input:cancel(ms)` al perder el foco.
- `feed`, `tick` y `cancel` devuelven `nil` mientras no haya gesto. Un gesto incluye `type`, `x`, `y`, `dx`, `dy` y `scale_milli`. Consulta el [contrato de entrada](../../docs/input.md) para los detalles.

## Escalar y rotar

`screen:draw_gray(bytes, width, height, options)` dibuja una cadena o matriz FFI de bytes grises. El tamaño de cada fila se puede indicar con `stride`. Admite `degrees` (0, 90, 180 o 270), `bilinear`, `dither` y los rectángulos `crop` y `dest` con campos `x`, `y`, `width` y `height`. Si se omite el destino, ajusta y centra la imagen. La aplicación pinta los márgenes y decide cuándo presentar.

## Módulos adicionales (P1–P4)

- **Superficie diferencial y reutilización**: `screen:fill_diff`, `screen:blit_diff`, `screen:reset(gray)` y `screen:progress(rect, prev, value, total, fg, bg)`.
- **Perfiles de dispositivo**: `sk.devices()` y `sk.device(id)`.
- **Presupuesto de memoria**: `sk.budget(limit_bytes)` con `:reserve`, `:release`, `:stats_total`, `:stats_module` y `:close`.
- **Precarga**: `sk.prefetch(capacity)` con `:enqueue`, `:next`, `:cancel`, `:cancel_all`, `:is_cancelled`, `:plan` y `:close`.
- **Energía**: `sk.power_sim()` y `sk.power_sysfs(root)` con `:state`, `:battery`, `:thermal`, `:frontlight_get`, `:frontlight_set`, `:suspend`, `:resume`, `:recover` y `:close`.
- **Cuadrículas y UI E-Ink**: `sk.grid_range`, `sk.grid_cell`, `sk.grid_hit` y la tabla `sk.ui` (`theme_light`, `theme_high_contrast`, `theme_dark`, `frame`, `label`, `button`, `slider_draw`/`slider_hit`, `dialog_draw`/`dialog_hit`, `keyboard_draw`/`keyboard_hit`).
