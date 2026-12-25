# KindleSakuraKit para Rust

El paquete enlaza la biblioteca estática de KindleSakuraKit ABI 1. Solo necesita la biblioteca estándar de Rust. Compila primero el núcleo C de la raíz del proyecto. Si usas otro directorio de compilación, señala con `SK_LIB_DIR` la ruta absoluta a la carpeta que contiene `libsakurakit.a` para el destino elegido.

Desde la raíz del proyecto, ejecuta las pruebas y exporta una lista de lectura en formato PGM.

```sh
rtk cargo test --offline --manifest-path bindings/rust/Cargo.toml --target-dir build/cargo
rtk cargo run --offline --manifest-path bindings/rust/Cargo.toml --target-dir build/cargo --example list -- build/list.pgm
```

`Surface` administra la memoria de la imagen en gris de 8 bits. Suelta el recurso nativo al salir del ámbito. Cada llamada a `present` entrega como máximo un `Frame` con los píxeles de toda la superficie, la región que se debe actualizar y el modo que eligió el núcleo. La función de presentación dispone de esos píxeles solo durante la llamada.

Si la función devuelve un error de E/S, el núcleo conserva los cambios para reintentarlos. `Ok(false)` indica que la pantalla no necesitaba actualización. El ejemplo escribe un archivo local y funciona sin Kindle.

## Pantalla simulada y gestos

El siguiente ejemplo procesa un toque y dibuja una marca. `Panel::present` permite reutilizar el contador de limpieza del núcleo sin implementar un callback en Rust.

```rust
use sakurakit::{Action, GestureKind, Input, Mode, Panel, Surface};

fn main() -> std::io::Result<()> {
    let mut screen = Surface::new(600, 800, 6)?;
    let mut panel = Panel::new(600, 800, 15)?;
    let mut input = Input::new()?;
    panel.present(&mut screen, Mode::Page)?;
    input.feed(Action::Down, 1, 30, 40, 0)?;
    if let Some(g) = input.feed(Action::Up, 1, 30, 40, 50)? {
        if g.kind == GestureKind::Tap {
            screen.fill(g.x, g.y, 20, 20, 0)?;
            panel.present(&mut screen, Mode::Ui)?;
        }
    }
    assert_eq!(panel.last()?.unwrap().mode, Mode::Ui);
    assert_eq!(panel.pixels()[40 * 600 + 30], 38);
    Ok(())
}
```

- `Panel::new(width, height, ghost_percent)` crea una segunda superficie de un byte por píxel. `set_ghosting` ajusta el porcentaje de gris anterior conservado, de 0 a 100. Las limpiezas eliminan el residuo simulado.
- `pixels()` presta una vista inmutable de la imagen visible. `save(path)` la exporta en PGM binario. `last()?` devuelve `None` antes de la primera actualización y después contiene un `Update` con `area` y `mode`.
- `Input::new()` usa los umbrales predeterminados. `Input::with_config(InputConfig { hold_ms: 600, ..Default::default() })` cambia la espera de pulsación larga.
- `feed(action, id, x, y, ms)` admite dos contactos y usa milisegundos monótonos. Devuelve `Ok(None)` mientras no haya gesto. `timeout(ms)` da el tiempo de espera hasta la próxima llamada a `tick(ms)`, o `None` si se puede esperar un evento externo. Invoca `cancel(ms)` al perder el foco.
- Cada gesto lleva `kind`, posición, desplazamiento total y `scale_milli` para zoom. Consulta el [contrato de entrada](../../docs/input.md) para ver la secuencia de eventos.

## Escalar y rotar

`Gray8` toma prestada una porción de bytes y conserva el ancho, el alto y el paso en bytes. `Transform` permite elegir un recorte, giro horario, interpolación bilineal y tramado. `Gray8::fit` devuelve un rectángulo centrado para una ventana y `Gray8::draw` aplica la transformación en el destino. El búfer de origen permanece en el cliente.

## Módulos adicionales (P1–P4)

- **Superficie**: `Surface::reset`, `Surface::fill_diff` y `Surface::blit_diff`.
- **Perfiles de dispositivo**: `devices()` y `find_device(id)`.
- **Memoria**: `Budget` (`reserve`, `release`, `stats_total`, `stats_module`).
- **Precarga**: `Prefetch` (`enqueue`, `next`, `cancel`, `cancel_all`, `is_cancelled`, `plan`).
- **Energía**: `Power::simulated()` y `Power::sysfs(root)` (`state`, `battery`, `thermal`, `frontlight`, `set_frontlight`, `suspend`, `resume`, `recover`).
- **Entrada táctil `evdev`**: `Touch::open`, `Touch::virtual_device`, `set_transform`, `feed_raw` y `poll`.
