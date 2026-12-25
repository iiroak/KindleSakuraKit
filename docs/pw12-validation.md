# Validación física en Kindle Paperwhite 12

Pruebas ejecutadas en hardware real el 2026-12-25 sin modificar `SakuraReader` ni `KindleScreenControl`.

## Entorno del dispositivo

| Propiedad | Valor observado |
|---|---|
| Modelo FBInk | `PaperWhite 6` (`is_mtk = true`, `FBINK_PXFMT_Y8`, `bpp = 8`, sin inversión ni color) |
| Firmware | `Kindle 5.20.2.0.1 (~~otaVersion~~)` |
| Kernel | `Linux kindle 5.15.41-lab126 #1 SMP PREEMPT armv7l GNU/Linux` |
| CPU | `ARMv7 Processor rev 4 (v7l)`, 2 núcleos |
| Memoria total (`ksc doctor`) | `956.9 MB` (el perfil `pw12` conserva `512` MiB como cota conservadora para apps) |
| Resolución | `1272 × 1696`, rotación `0` |
| Acceso de prueba | Binarios estáticos ARMv7 (musl) en `/tmp/ksk-test` (eliminados al finalizar) |

## Suites unitarias y demos en CPU ARM real

Ejecutadas en el PW12 sin tocar `/dev/fb0`:
- **11/11 suites unitarias en verde**: `core`, `panel`, `input`, `raster`, `layout`, `device`, `mem`, `prefetch`, `loop`, `power`, `ui`.
- Posteriormente se añadieron y pasaron en el PW12 **`test-power`** (con árbol `sysfs` temporal) y **`test-touch`** (protocolo Linux MT Type B).
- **4/4 demos en verde** (`468.8 KiB` PGM cada una): `sk-demo-viewer`, `sk-demo-tasks`, `sk-demo-library`, `sk-demo-diag`.

## Benchmarks reales en PW12 (`1272 × 1696`, intervalo `6`)

### Modo simulado (`--profile pw12`, 24 cuadros)

| Escenario | `draw_ns` p50 | `present_ns` p50 | `frame_ns` p50 / p95 | `cpu_ns` / `elapsed_ns` | `peak_rss_kib` |
|---|---:|---:|---:|---:|---:|
| `pages` | 0.67 ms | 1.31 ms | 1.98 / 2.40 ms | 49.9 / 50.4 ms | 4,360 |
| `ui` | 0.04 ms | 0.17 ms | 0.21 / 0.30 ms | 7.5 / 7.5 ms | 4,360 |
| `raster` | 73.12 ms | 2.45 ms | 75.60 / 76.05 ms | 1,810.6 / 1,815.3 ms | 4,360 |
| `manga` | 76.92 ms | 2.49 ms | 79.38 / 80.30 ms | 1,901.2 / 1,906.7 ms | 4,572 |
| `idle` | 0.00 ms | 0.00 ms | 5.48 / 5.72 ms | 4.8 / 127.8 ms | 4,360 |

`ui` envió `5,258,448` píxeles en 24 cuadros frente a `51,775,488` en `pages` (~10× menos tráfico).

### Panel E-Ink real (`--kindle` vía FBInk, 12 cuadros)

| Escenario | Secuencia | `draw_ns` p50 | `present_ns` p50 / p95 | `frame_ns` p50 / p95 | `cpu_ns` / `elapsed_ns` | `peak_rss_kib` |
|---|---|---:|---:|---:|---:|---:|
| `pages` | `FPPPPPFPPPPP` | 1.69 ms | 206.4 / 468.6 ms | 208.6 / 469.8 ms | 46.0 / 2,855.9 ms | 6,468 |
| `ui` | `FUUUUUUUUUUU` | 0.14 ms | 134.4 / 255.4 ms | 134.6 / 255.6 ms | 15.4 / 1,695.5 ms | 6,468 |
| `manga` | `FPPPPPFPPPPP` | 93.71 ms | 207.5 / 255.6 ms | 303.3 / 348.5 ms | 1,145.4 / 3,708.4 ms | 6,680 |

Observaciones:
- La espera síncrona en `fbink_wait_for_complete` apenas consume CPU (`1.6 %` en `pages`, `0.9 %` en `ui`).
- En `rss_start_kib` → `rss_end_kib` (`2,244` → `6,468` KiB) se refleja el mapeo del framebuffer físico (`/dev/fb0`).

## Validación visual con `ksc snap --preset full`

- **`sk-grays --show-grays`**: `EXIT=0` al primer intento. Captura nativa `1272 × 1696`, modo `L`, con exactamente 16 franjas horizontales de `106 px` de alto y valores exactos `0, 17, 34, 51, 68, 85, 102, 119, 136, 153, 170, 187, 204, 221, 238, 255`. Orientación vertical correcta, sin inversión de grises ni desalineación de stride.
- **`sakura-bench --kindle --scenario manga`**: captura nítida con semitonos, bordes de viñetas, canaletas blancas, bocadillo y barra superior derecha de cambio de página.

## Rutas `sysfs` observadas (para futuro backend físico de `sk_power`)

- **Batería**: `/sys/class/power_supply/bd71827_bat` (`status=Discharging`, `capacity=65`, `voltage_now=3899000`, `current_now=-39294`, `temp=280`, `present=1`). Otros nodos: `bd71827_ac` (`Mains`), `max20342_moisture` (`USB_WET`).
- **Luz frontal**:
  - `/sys/class/backlight/fp9967-bl0` (`max_brightness=2047`, lectura `889`).
  - `/sys/class/backlight/fp9967-bl1` (`max_brightness=2047`, lectura `1118`).
- **Sensores térmicos**: `/sys/class/thermal/thermal_zone0` (`soc_max`, `27400`), `thermal_zone1` (`bd71827_bat`, `28000`), `thermal_zone4` (`mtktsAP`, `27000`), `thermal_zone7` (`virtual_sensor1`, `25000`). `mtktspcb1..3` reportan `0` y `Wireless` vacío.

## Sonda física de energía y tacto (`sk-pw12-probe`)

- **`sk_power_create_sysfs(NULL, NULL)`**: `power_ok: true`
  - Batería: `65 %`, `charging: 0`, `present: 1`, `critical: 0` (`bd71827_bat`).
  - Térmico: `panel_millic: 27200` (27.2 °C), `battery_millic: 28100` (28.1 °C).
  - Luz frontal: `level: 43 %` (`889/2047`), `warmth: 55 %` (`1118/2047`).
- **`sk_touch_open(NULL, 1272, 1696)`**: autodetectó `/dev/input/event1` (`pt_mt`, `ABS_MT_SLOT`, `ABS_MT_TRACKING_ID`, `ABS_MT_POSITION_X`/`Y`, rango exacto `0..1271 × 0..1695`).
- **Tres bugs reales detectados y corregidos en hardware**:
  1. **ABI de `input_event` en ARMv7 musl (Y2038)**: `musl` define `struct input_event` de 24 bytes (`time_t` de 64 bits), mientras el kernel `5.15.41-lab126` (`armv7l`) escribe eventos de 16 bytes. Corregido en `src/touch.c` con `sk_kinput_event` y `_Static_assert`.
  2. **Supresión de ejes duplicados en Linux MT Type B**: tras un toque previo en `y=848`, el kernel omitió `ABS_MT_POSITION_Y` en el siguiente gesto y `sk_touch` mantenía `raw_y=0`. Tras el fix de ABI, `SWIPE left` (`1017,848 → 254,848`) se reconoció con **`dx=-763` exacto al píxel y `elapsed_ms=253`** (`duration_ms=250`), pero `y=0`. Se añadió inicialización de ejes con `EVIOCGABS` y `EVIOCGMTSLOTS` en `src/touch.c` (`sk_touch_open`).
  3. **Pérdida de eventos en `sk_touch_poll()` tras `return SK_OK`**: cuando un único `read()` entregaba varios paquetes (p. ej. `PAN` + `UP`), retornar de inmediato descartaba los eventos restantes del arreglo local `evs[16]`. Corregido almacenando el búfer pendiente dentro de `sk_touch` y validado con `test_poll_pipe()` (`TAP`, `SWIPE` con `ABS_MT_POSITION_Y` omitido y `HOLD` por temporizador).
- **Re-verificación en vivo tras los 3 fixes (`sk-pw12-probe --ready`)**:
  - `TAP` en `(0.50, 0.72)`: `status: 0`, `type: "TAP"`, `x: 636, y: 1220, dx: 0, dy: 0, elapsed_ms: 239` (exacto).
  - `SWIPE left` #1 (`--final`): `status: 0`, `type: "SWIPE"`, `x: 254, y: 848, dx: -763, dy: 0, elapsed_ms: 459` (exacto).
  - `SWIPE left` #2 consecutivo (`--final`, `y=848` sin cambios): `status: 0`, `type: "SWIPE"`, `x: 254, y: 848, dx: -763, dy: 0, elapsed_ms: 409` (**`y=848` conservado**, sin caer a `0`).
  - Lecturas `sysfs` en la misma sesión: batería `65 %` (`charging: 0`, `present: 1`, `critical: 0`), térmico `panel_millic: 29800–30700` (`battery_millic: 28500`), luz frontal `level: 43 %`, `warmth: 55 %`.
- **Verificación de `ksc snap` actualizado**: tras el fix en `KindleScreenControl`, tanto `--preset agent` como `--preset fast` reportan correctamente `screen_width: 1272, screen_height: 1696`.

## Validación en vivo del lector autónomo (`sk-pw12-reader`)

Ejecutado en el PW12 (`examples/pw12_reader.c`, binario estático ARMv7 musl) combinando FBInk, `sk_touch`, `sk_power` (`sysfs`), caché LRU `sk_cache`, `sk_prefetch`, `sk_raster`, `sk_ui` y barra de progreso diferencial:

- **Inspección visual con `ksc snap --preset agent`** (3 páginas verificadas visualmente):
  - **Página 1/8**: cabecera `EXIT` + `SAKURAKIT | BAT 65% | FL 43%` (valores reales de `sysfs`), viñeta superior de semitono con bocadillo, dos viñetas inferiores y pie `PAGE 1 / 8` con barra de progreso en 1/8.
  - **Página 2/8** (tras `ksc act tap 0.80 0.50 --norm`): cambio limpio de contenido, proporciones de viñetas y radio del círculo, `PAGE 2 / 8` y barra en 2/8.
  - **Página 3/8** (tras `ksc act swipe left`): cambio limpio de contenido y semitono, `PAGE 3 / 8` y barra en 3/8.
- **Flujo completo automatizado (`Page 1 → tap → Page 2 → swipe left → Page 3 → tap EXIT`, `--max-seconds 25 --max-events 4`)**:
  - Salida limpia en **`5 s`** con `EXIT=0` (antes del timeout de 25 s) al pulsar `EXIT` en `(0.06, 0.03)`.
  - JSON exacto: `{"ok":true,"pages_shown":3,"final_page":3,"gestures":3,"cache_hits":2,"cache_misses":4,"cache_evictions":0,"clean_refreshes":1,"page_refreshes":2,"ui_refreshes":0}`.
  - La captura final tras restaurar Home (`lipc-set-prop com.lab126.appmgrd start app://com.lab126.booklet.home`) confirmó la pantalla `Inicio` intacta y `/tmp/ksk-test` eliminado.

## SDK estático ARMv7 con imágenes y tipografía (`SK_IMAGE` + `SK_TEXT`)

Compilado de forma reproducible sin red en Docker (`messense/rust-musl-cross`) mediante `scripts/build-arm-media.sh` (tarballs upstream fijados con SHA-256: `zlib 1.3.1`, `libpng 1.6.44`, `libjpeg-turbo 3.0.4` con SIMD, `libwebp 1.4.0`, `freetype 2.13.3` y amalgamación de `harfbuzz 10.1.0`) y verificado bajo QEMU con `scripts/test-arm-media.sh` (`test-text`, `sakura-chart` y la suite completa `tests/image.py`).

### Tamaños de artefactos ARMv7 musl (strip)

| Artefacto | Tamaño | Notas |
|---|---:|---|
| `sakura-page` (`--kindle`) | `537.8 KiB` | ELF ARMv7 estático (`SK_IMAGE` + FBInk + núcleo) |
| `sakura-chart` (`--kindle`) | `1.2 MiB` | ELF ARMv7 estático (`SK_TEXT` + FBInk + núcleo) |
| `libsakurakit.a` / `libsakurakit_image.a` / `libsakurakit_text.a` | `68.4` / `4.3` / `6.6 KiB` | Bibliotecas propias |
| `libz.a` / `libpng16.a` / `libsharpyuv.a` | `104.8` / `277.6` / `25.1 KiB` | Dependencias estáticas |
| `libturbojpeg.a` / `libwebp.a` | `798.5` / `574.6 KiB` | Códecs de imagen estáticos |
| `libfreetype.a` / `libharfbuzz.a` | `903.7 KiB` / `1.7 MiB` | Tipografía estática (`-fno-exceptions -fno-rtti`) |

### Validación en vivo en PW12 (`DejaVuSans.ttf` e imágenes sintéticas)

- **`test-text /tmp/ksk-media/DejaVuSans.ttf`**: `TEXT_OK` en CPU ARMv7 real.
- **`sakura-chart /tmp/ksk-media/DejaVuSans.ttf --kindle`**: `{"ok":true,"width":1272,"height":1696,"draw_ms":19.01,"present_ms":258.58}`. Captura `ksc snap --preset agent` nítida: UTF-8 (`×`, `Á é ñ 0 8`), 16 niveles `00..15`, tramas `1..4 px` y diagrama de cadencia de limpieza `1..13`.
- **`sakura-page --kindle --dither`** (panel `1272 × 1696`):

| Imagen de entrada | `decoded` | `decode_ms` | `draw_ms` | `present_ms` |
|---|---|---:|---:|---:|
| `manga_1x.png` (`1272 × 1696`) | `[1272, 1696]` | `24.59` | `90.58` | `256.10` |
| `manga_1x.webp` (`1272 × 1696`) | `[1272, 1696]` | `106.04` | `89.39` | `255.30` |
| `manga_2x.jpg` (`2544 × 3392`) | `[1272, 1696]` | `66.06` | `89.48` | `255.44` |

En `manga_2x.jpg`, TurboJPEG redujo directamente a `1272 × 1696` (factor 1/2 en decodificación) y la captura `ksc snap --preset agent` confirmó nitidez de trama halftone, líneas cinéticas, bocadillo, marcos concéntricos y rampa de 16 grises tramada.

## Prueba de reposo, suspensión `sysfs` y soak prolongado (`sk-pw12-soak`)

Herramienta `tools/pw12_soak.c` (`build-arm/sdk/bin/sk-pw12-soak`, **`117.3 KiB`** ELF ARMv7 musl estático).

### 1. Reposo sin sondeo continuo (`sk_loop` + `sk_touch_poll`, 20 s)
- `wall_ms: 20003.41`, `cpu_ms: 1.21`, **`cpu_pct: 0.006 %`**, `heartbeats: 9` (temporizador de `2000 ms`).
- Batería (`bd71827_bat`): `64 %` → `64 %`, voltaje `3.865 V` → `3.893 V`, corriente `-165.5 mA` → `-17.0 mA`.
- Térmico: panel `28.5 °C` → `27.6 °C`, batería `28.8 °C` → `28.8 °C`.

### 2. Suspensión y reanudación física de luz frontal (`fp9967-bl0` / `fp9967-bl1`)
- `sk_power_suspend()` → `sk_power_resume()` (sin suspender el kernel para preservar Wi-Fi/SSH): **`ok: true`**.
- Niveles leídos de `sysfs`: original **`[43, 55]`** → suspendido **`[0, 0]`** → reanudado **`[43, 55]`** (exacto).
- Idempotencia verificada (`suspend_idem: true`, `resume_idem: true` devolviendo `SK_IDLE`).

### 3. Soak E-Ink y ausencia de fugas (24 y 48 páginas, intervalo `6`, caché LRU de 4 ranuras)

| Páginas | `wall_ms` | `cpu_ms` (`cpu_pct`) | `clean` / `page` | `hits` / `misses` / `evictions` | `rss_before` → `rss_after` KiB (`delta`) |
|---:|---:|---:|---:|---:|---:|
| `24` | `7,093.75` | `1,971.28` (`27.79 %`) | `4` / `20` | `24` / `24` / `20` | `6,472` → `7,324` (`+852`) |
| `48` | `14,157.47` | `3,901.57` (`27.56 %`) | `8` / `40` | `48` / `48` / `44` | `6,472` → `7,324` (`+852`) |

- El incremento exacto de `+852 KiB` corresponde a las 4 ranuras de la caché LRU (`4 × 400 × 534 = 854,400 B`). Al duplicar la sesión de 24 a 48 páginas, el RSS final se mantuvo idéntico en **`7,324 KiB`** (`0 KiB` de fuga).
- Captura `ksc snap --preset agent` de la página 24/24 nítida (`SOAK | BAT 64% | 31C`, barra de progreso completa).

## Notas de convivencia y pendientes

- Escribir directamente en `/dev/fb0` mientras Xorg/`KPPMainApp` sigue activo funciona, pero deja restos en regiones que Xorg no repinta hasta que se actualiza la ventana (observado en la franja superior de reloj tras restaurar Home). Una app real debe tomar acceso exclusivo al panel o coordinar el repintado al salir.
- Al enviar gestos de prueba automatizados con `ksc`, verificar primero mediante `ksc snap` que overlays como Jobman estén cerrados (un `swipe left` en `y=848` con la pantalla de SSH de Jobman abierta pulsa el conmutador y cambia a USB SSH).
- Pendiente: integración opcional `platform/sakurakit` en `SakuraReader` (en desarrollo en rama local `feat/platform-sakurakit`) y pruebas de suspensión profunda del kernel / descarga prolongada de batería sin SSH.
