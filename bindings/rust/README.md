# KindleSakuraKit para Rust

El paquete enlaza la biblioteca estática de KindleSakuraKit ABI 1. Solo necesita la biblioteca estándar de Rust. Compila primero el núcleo C de la raíz del proyecto. Si usas otro directorio de compilación, señala con `SK_LIB_DIR` la ruta absoluta a la carpeta que contiene `libsakurakit.a` para el destino elegido.

Desde la raíz del proyecto, ejecuta las pruebas y exporta una lista de lectura en formato PGM.

```sh
rtk cargo test --offline --manifest-path bindings/rust/Cargo.toml --target-dir build/cargo
rtk cargo run --offline --manifest-path bindings/rust/Cargo.toml --target-dir build/cargo --example list -- build/list.pgm
```

`Surface` administra la memoria de la imagen en gris de 8 bits. Suelta el recurso nativo al salir del ámbito. Cada llamada a `present` entrega como máximo un `Frame` con los píxeles de toda la superficie, la región que se debe actualizar y el modo que eligió el núcleo. La función de presentación dispone de esos píxeles solo durante la llamada.

Si la función devuelve un error de E/S, el núcleo conserva los cambios para reintentarlos. `Ok(false)` indica que la pantalla no necesitaba actualización. El ejemplo escribe un archivo local y funciona sin Kindle.
