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
- **Dos bugs reales detectados y corregidos en hardware**:
  1. **ABI de `input_event` en ARMv7 musl (Y2038)**: `musl` define `struct input_event` de 24 bytes (`time_t` de 64 bits), mientras el kernel `5.15.41-lab126` (`armv7l`) escribe eventos de 16 bytes. Corregido en `src/touch.c` con `sk_kinput_event` y `_Static_assert`.
  2. **Supresión de ejes duplicados en Linux MT Type B**: tras un toque previo en `y=848`, el kernel omitió `ABS_MT_POSITION_Y` en el siguiente gesto y `sk_touch` mantenía `raw_y=0`. Tras el fix de ABI, `SWIPE left` (`1017,848 → 254,848`) se reconoció con **`dx=-763` exacto al píxel y `elapsed_ms=253`** (`duration_ms=250`), pero `y=0`. Se añadió inicialización de ejes con `EVIOCGABS` y `EVIOCGMTSLOTS` en `sk_touch_open`.
  3. **Pérdida de eventos en `sk_touch_poll()` tras `return SK_OK`**: cuando un único `read()` entregaba varios paquetes (p. ej. `PAN` + `UP`), retornar de inmediato descartaba los eventos restantes del arreglo local `evs[16]`. Corregido almacenando el búfer pendiente dentro de `sk_touch` y validado con `test_poll_pipe()` (`TAP`, `SWIPE` con `ABS_MT_POSITION_Y` omitido y `HOLD` por temporizador).
- **Verificación de `ksc snap` actualizado**: tras el fix en `KindleScreenControl`, tanto `--preset agent` como `--preset fast` reportan correctamente `screen_width: 1272, screen_height: 1696`.

## Notas de convivencia y pendientes

- Escribir directamente en `/dev/fb0` mientras Xorg/`KPPMainApp` sigue activo funciona, pero deja restos en regiones que Xorg no repinta hasta que se actualiza la ventana (observado en la franja superior de reloj tras restaurar Home). Una app real debe tomar acceso exclusivo al panel o coordinar el repintado al salir.
- Pendiente: re-verificar `sk-pw12-probe` (coordenada `y` tras `EVIOCGABS`/`EVIOCGMTSLOTS`) y ejecutar en vivo `sk-pw12-reader` (`examples/pw12_reader.c`, ya compilado para ARMv7 musl) una vez que se desactive USB SSH en Jobman y se reactive Wi-Fi SSH; pruebas de suspensión/reanudación física, consumo energético prolongado en batería, compilación ARM opcional de `SK_IMAGE`/`SK_TEXT` e integración opcional `platform/sakurakit` en `SakuraReader`.
