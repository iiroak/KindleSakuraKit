# Eventos y energía

[sk_loop.h](../include/sk_loop.h) y [sk_power.h](../include/sk_power.h) proporcionan coordinación cooperativa sin sondeo continuo y una abstracción de hardware simulada para pruebas en Linux sin Kindle físico.

## Bucle de eventos (`sk_loop`)

- No crea hilos ni realiza llamadas al sistema; se integra con `epoll`, `poll`, `SDL_WaitEventTimeout` o `nanosleep`.
- `sk_loop_timeout(loop, input, now_ms)` devuelve `0` si hay tareas activas o temporizadores vencidos, el menor plazo restante entre los temporizadores y `sk_input_timeout`, o `UINT32_MAX` en reposo total.
- `sk_loop_step(loop, now_ms)` dispara temporizadores vencidos (reprogramando los periódicos) y ejecuta un paso de la primera tarea activa. Los callbacks pueden cancelar temporizadores o tareas con seguridad.

## Energía y recuperación (`sk_power`)

- Modela estados `SK_POWER_ACTIVE`, `SK_POWER_IDLE`, `SK_POWER_SUSPENDED` y `SK_POWER_FAULT`.
- `sk_power_suspend` guarda el ajuste de luz frontal (`level`, `warmth`), la apaga y llama a `on_suspend`. `sk_power_resume` la restaura y llama a `on_resume`.
- `sk_power_recover` devuelve el subsistema de `SK_POWER_FAULT` a `SK_POWER_ACTIVE`.
- `sk_power_sim_set_battery`, `sk_power_sim_set_thermal` y `sk_power_sim_inject_fault` permiten probar batería crítica, sobretemperatura y recuperación de fallos antes de disponer del adaptador físico.
- `sk_power_create_sysfs(root, cbs)` conecta con `sysfs` en Linux/Kindle (`NULL` usa `/sys/class`). Detecta `power_supply/bd71827_bat` (o la primera batería), `backlight/fp9967-bl0` / `fp9967-bl1` normalizando brillo `0..100`, y `thermal_zone0` / `thermal_zone1`. Las funciones `sk_power_sim_*` devuelven `SK_INVALID` en modo `sysfs`.
