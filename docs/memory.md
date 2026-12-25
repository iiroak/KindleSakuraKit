# Presupuesto de memoria y caché LRU

[sk_mem.h](../include/sk_mem.h) ofrece contabilidad centralizada de memoria y una caché LRU acotada por bytes y número de entradas, sin asignaciones dinámicas en cada inserción o consulta.

## Presupuesto por módulo

- `sk_budget_create(limit_bytes)` fija el techo global compartido entre `SK_MOD_SURFACE`, `SK_MOD_IMAGE`, `SK_MOD_TEXT`, `SK_MOD_CACHE`, `SK_MOD_UI` y `SK_MOD_OTHER`.
- `sk_budget_reserve` comprueba desbordamientos y devuelve `SK_NOMEM` si la reserva superaría el límite global, incrementando el contador de denegaciones.
- `sk_budget_release` devuelve `SK_INVALID` si se intenta liberar más bytes de los reservados en ese módulo.
- `sk_budget_stats_total` y `sk_budget_stats_module` exponen `limit`, `used`, `peak`, `allocs`, `releases` y `denials`.

## Caché LRU por bytes

- `sk_cache_create(max_bytes, max_entries, on_evict, user)` reserva una sola tabla fija de nodos (`1..65536`).
- `sk_cache_put` rechaza con `SK_INVALID` elementos mayores que `max_bytes`, reemplaza claves existentes liberando el valor previo con `on_evict` y expulsa los menos recientes hasta respetar ambos límites.
- `sk_cache_get` promueve el elemento encontrado al frente (MRU) y actualiza `hits`/`misses`.
- `sk_cache_remove`, `sk_cache_clear` y `sk_cache_destroy` invocan `on_evict` de forma determinista para evitar fugas.

## Pruebas

`tests/mem.c` verifica reservas, denegaciones, picos por módulo, desbordamientos, expulsiones LRU por bytes y por entradas, reemplazos y limpieza completa.
