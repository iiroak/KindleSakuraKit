# Gestos y espera sin sondeo

[sk_input.h](../include/sk_input.h) acepta contactos ya normalizados a píxeles de pantalla. El cliente adapta las coordenadas y la orientación de su dispositivo. Un mismo flujo admite hasta dos identificadores de contacto de 64 bits, incluido el cero. Cada contexto es independiente y se usa desde un único hilo.

## Uso

Crear un contexto con `sk_input_create(NULL)` y liberarlo con `sk_input_destroy(contexto)`. Hay una única reserva de memoria al crear el contexto. El reconocedor no abre dispositivos, no lee el reloj y no crea hilos.

Enviar cada cambio con `sk_input_feed`. Hay que pasar tiempo monotónico en milisegundos, en orden no decreciente. DOWN, MOVE y UP utilizan las coordenadas del contacto entre 0 y 65535, ambas incluidas. UP incluye la posición final aunque no haya habido un MOVE. TICK y CANCEL ignoran las coordenadas y el identificador.

- `SK_OK` indica un gesto disponible en el parámetro de salida.
- `SK_IDLE` significa que el evento fue aceptado y aún no hay nada que presentar.
- `SK_INVALID` indica un error, por ejemplo un tercer dedo, una fecha anterior o un identificador desconocido. Se conserva el estado previo. Para ignorar un tercer contacto, omitir también los eventos siguientes de ese dedo hasta su liberación.

Usar `sk_input_timeout(contexto, ahora)` para decidir cuánto tiempo puede dormir el bucle de eventos. El valor `UINT32_MAX` indica que no hay temporizador de entrada pendiente. Si hay otros temporizadores, elegir la espera menor. Al vencer el plazo, enviar `SK_INPUT_TICK` con la hora actual. TICK no requiere un ritmo de pantalla y un HOLD ya notificado no se repite. En una cola con marcas de tiempo propias hay que procesar primero los eventos anteriores al vencimiento para respetar la monotonía.

El siguiente fragmento reproduce una pulsación larga de 500 ms sin temporizadores del sistema. La aplicación debe comprobar el resultado de cada llamada.

```c
#include "sk_input.h"

int replay_hold(void)
{
    sk_input *s = sk_input_create(NULL);
    if (!s) return 0;
    sk_gesture g;
    int ok = sk_input_feed(s, SK_INPUT_DOWN, 42, 30, 70, 100, &g) == SK_IDLE
          && sk_input_timeout(s, 420) == 180
          && sk_input_feed(s, SK_INPUT_TICK, 0, 0, 0, 600, &g) == SK_OK
          && g.type == SK_GESTURE_HOLD
          && sk_input_feed(s, SK_INPUT_UP, 42, 30, 70, 710, &g) == SK_IDLE;
    sk_input_destroy(s);
    return ok;
}
```

## Política de reconocimiento

Los valores de `sk_input_config` se copian al crear el contexto. Se pueden ajustar según la densidad de píxeles y las preferencias de la aplicación.

| Parámetro | Predeterminado | Significado |
|---|---:|---|
| slop_px | 12 px | Radio inclusivo de tolerancia a pequeñas oscilaciones |
| hold_ms | 500 ms | Tiempo mínimo de una pulsación larga |
| swipe_px | 64 px | Distancia mínima al soltar para reconocer un deslizamiento |
| swipe_ms | 450 ms | Duración máxima de un deslizamiento |

Se mide la distancia euclídea desde el punto de inicio. Los desplazamientos `dx` e `dy` son acumulados desde ese punto. Para mover una imagen hay que sumar cada desplazamiento a la posición que tenía al comenzar el gesto. La aplicación puede reservar un refresco de calidad para el final del movimiento.

| Gesto | Cuándo se emite |
|---|---|
| TAP | Al soltar dentro de la tolerancia y antes del umbral de HOLD |
| HOLD | Una sola vez al alcanzar el plazo dentro de la tolerancia, también en MOVE o UP si faltó TICK. Consume el toque simple |
| PAN | Cuando se supera la tolerancia y en cada cambio posterior de posición. Volver al origen no restaura el TAP |
| SWIPE | Al soltar tras cumplir los umbrales de distancia y tiempo. Usar el eje de mayor desplazamiento para elegir la dirección |
| PAN_END | Al terminar un desplazamiento que no cumple las condiciones de SWIPE |
| PINCH | Al entrar un segundo contacto o cambiar la posición de uno de los dos |
| PINCH_END | Al levantar el primero de los dos dedos |
| CANCEL | Al cancelar un contacto activo por pérdida de foco, suspensión o interrupción del flujo |

SWIPE y PAN_END son excluyentes. El segundo contacto reemplaza el gesto de un dedo. En PINCH, `x` e `y` corresponden al punto medio y el origen se fija al llegar el segundo contacto. La escala `scale_milli` es la razón entre la distancia actual y la inicial en milésimas, redondeada hacia abajo y limitada a un mínimo de 1. Un valor de 1000 mantiene el tamaño original. Si ambos contactos empiezan en el mismo punto se adopta la primera distancia positiva como referencia. El cliente fija los límites de zoom apropiados para su memoria disponible.

Tras PINCH_END, el contacto restante queda silenciado hasta que se levante o llegue otro dedo. CANCEL descarta todos los contactos y el temporizador. Solo se debe leer `type` en un gesto CANCEL.

## Pruebas

[tests/input.c](../tests/input.c) reproduce trazas con horas explícitas. Cubre contactos coincidentes, cambio del orden de liberación, gestos consecutivos, plazos exactos, movimientos diagonales, cancelación, valores extremos y entradas erróneas. Los umbrales predeterminados son iniciales y quedan pendientes de calibración sobre el panel real.
