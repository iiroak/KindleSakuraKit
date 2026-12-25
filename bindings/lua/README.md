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
