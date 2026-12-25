# Entrada táctil `evdev` (`sk_touch`)

[sk_touch.h](../include/sk_touch.h) traduce eventos Linux Multi-Touch Type B (`/dev/input/event*`) a llamadas normalizadas de `sk_input` con espera sin sondeo (`poll()`).

## Uso

- `sk_touch_open(NULL, width, height)` autodetecta `/dev/input/event0..15` buscando `ABS_MT_POSITION_X`/`ABS_MT_POSITION_Y` y priorizando `INPUT_PROP_DIRECT` y el controlador `pt_mt` del Paperwhite 12.
- `sk_touch_create_virtual(&info)` permite alimentar eventos sintéticos con `sk_touch_feed_raw` sin requerir hardware.
- `sk_touch_set_transform(t, swap_xy, flip_x, flip_y)` adapta ejes según la rotación del panel.
- `sk_touch_poll(t, input, timeout_ms, &out)` espera con `poll()` usando el menor plazo entre `timeout_ms` y `sk_input_timeout`, con 0 % de CPU en reposo. Un `SYN_DROPPED` se convierte en `SK_GESTURE_CANCEL`.
