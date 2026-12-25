# Interfaz E-Ink (`sk_ui`)

[sk_ui.h](../include/sk_ui.h) implementa un conjunto ligero de widgets para tinta electrónica en C11, sin asignaciones dinámicas y sin dependencias obligatorias de FreeType.

## Temas y tipografía

- Incluye tres temas predefinidos: `sk_theme_light()`, `sk_theme_high_contrast()` y `sk_theme_dark()`, con escala configurable (`100..200 %`).
- Incorpora una fuente bitmap ASCII 5×7 escalable de 475 bytes para arranques mínimos y diagnósticos.
- Opcionalmente admite `sk_theme.text_cb` para delegar el texto en `sakurakit_text` (UTF-8, kerning y ligaduras).

## Widgets y utilidades

- **Layouts adaptativos**: `sk_rect_inset`, `sk_rect_split_top`, `sk_rect_split_bottom`, `sk_rect_split_left`, `sk_rect_split_right` y `sk_rect_contains`.
- **Foco**: `sk_focus_init`, `sk_focus_next`, `sk_focus_prev` y `sk_focus_set`.
- **Controles**: `sk_ui_frame`, `sk_ui_divider`, `sk_ui_label`, `sk_ui_button`, `sk_ui_image`, `sk_ui_slider_draw`/`hit`, `sk_ui_dialog_draw`/`hit`, `sk_ui_menu_draw`/`hit` y teclado virtual `sk_ui_keyboard_draw`/`hit` (QWERTY y símbolos).
- Los dibujos utilizan `sk_fill_diff` para ensuciar únicamente el rectángulo que realmente cambia en la superficie E-Ink.
