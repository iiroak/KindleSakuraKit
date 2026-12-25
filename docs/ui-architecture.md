# Evaluación de UI: `sk_ui` propio frente a LVGL

Este documento compara mantener el sistema de interfaz propio (`sk_ui`) frente a integrar LVGL como dependencia principal de KindleSakuraKit.

## Mediciones reales de `sk_ui`

| Métrica | Linux x86-64 (`Release`) | ARMv7 musl (`MinSizeRel`) |
|---|---:|---:|
| `ui.c.o` (`text` + `data` + `bss`) | 13,265 + 1,488 + 0 = **14,753 B** | *Pendiente de rellenar tras `build-arm.sh`* |
| `libsakurakit.a` completa (11 módulos) | **64.7 KiB** en disco | *Pendiente de rellenar tras `build-arm.sh`* |
| Asignaciones heap por dibujo de widget | **0** | **0** |
| Dependencias obligatorias | Ninguna (C11 puro) | Ninguna (C11 puro) |

## Comparativa técnica

| Criterio | `sk_ui` propio | LVGL (referencia típica) |
|---|---|---|
| Tamaño binario | ~14.4 KiB (`ui.c.o`), ~65 KiB toda la librería | Cientos de KiB solo en núcleo + widgets básicos |
| RAM en reposo / BSS | 0 B BSS, sin árbol de objetos en heap por widget | Decenas de KiB en pool/buffers + objetos por widget |
| Modelo de refresco E-Ink | Nativo con `sk_fill_diff` y política unificada `SK_UI` / `SK_PAGE` / `SK_CLEAN` | Diseñado para refresco continuo RGB/animaciones; requiere adaptador |
| ABI C estable (LuaJIT / Rust) | Funciones planas sin estado opaco complejo | Superficie de API amplia y en evolución frecuente |
| Tipografía | Fuente bitmap 5×7 incorporada + callback opcional `sk_text` | Fuentes generadas propias o FreeType integrado |
| Widgets avanzados (tablas complejas, animaciones) | Minimalista; se añaden bajo demanda | Amplia biblioteca ya hecha |

## Decisión

**Adoptar `sk_ui` propio como capa de interfaz predeterminada** para KindleSakuraKit y sus aplicaciones E-Ink:
1. Prioriza RAM mínima (dispositivos de 512 MiB), cero sondeo continuo y control exacto del rectángulo sucio por cada píxel modificado.
2. Evita arrastrar una dependencia grande cuyo modelo de renderizado (animaciones, color, árbol persistente) contradice las restricciones de tinta electrónica.
3. Mantiene la ABI C trivial para LuaJIT (FFI) y Rust.
4. Deja abierta la puerta a un backend opcional separado si alguna aplicación futura requiriese controles específicos de LVGL, sin acoplar el núcleo.
