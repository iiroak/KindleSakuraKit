// SPDX-License-Identifier: GPL-3.0-only
#include "sk_loop.h"

#undef NDEBUG
#include <assert.h>
#include <stdio.h>

typedef struct {
    sk_loop *loop;
    uint64_t self_id;
    int fired;
} timer_ctx;

static void one_shot(void *user, uint64_t now_ms)
{
    (void)now_ms;
    timer_ctx *ctx = user;
    ++ctx->fired;
}

static void repeating_cancel_self(void *user, uint64_t now_ms)
{
    (void)now_ms;
    timer_ctx *ctx = user;
    ++ctx->fired;
    if (ctx->fired == 2)
        assert(sk_loop_timer_cancel(ctx->loop, ctx->self_id) == SK_OK);
}

static int multi_step_task(void *user, uint64_t now_ms)
{
    (void)now_ms;
    int *left = user;
    --(*left);
    return *left > 0 ? SK_IDLE : SK_OK;
}

int main(void)
{
    assert(sk_loop_create(0, 0) == NULL);
    assert(sk_loop_create(1025, 0) == NULL);
    sk_loop *loop = sk_loop_create(4, 2);
    sk_input *inp = sk_input_create(NULL);
    assert(loop && inp);

    /* Completely idle -> UINT32_MAX (no polling). */
    assert(sk_loop_timeout(loop, inp, 100) == UINT32_MAX);
    assert(sk_loop_step(loop, 100) == SK_IDLE);

    timer_ctx once = {.loop = loop};
    timer_ctx rep = {.loop = loop};
    assert(sk_loop_timer_add(loop, 100, 50, 0, one_shot, &once) != 0);
    rep.self_id = sk_loop_timer_add(loop, 100, 30, 30, repeating_cancel_self, &rep);
    assert(rep.self_id != 0);

    /* Nearest deadline is 30ms; with input hold active at 500ms, still 30ms. */
    sk_gesture g;
    assert(sk_input_feed(inp, SK_INPUT_DOWN, 1, 10, 10, 100, &g) == SK_IDLE);
    assert(sk_loop_timeout(loop, inp, 100) == 30);

    assert(sk_loop_step(loop, 129) == SK_IDLE);
    assert(sk_loop_step(loop, 130) == SK_OK && rep.fired == 1 && once.fired == 0);
    assert(sk_loop_timeout(loop, inp, 130) == 20);
    assert(sk_loop_step(loop, 150) == SK_OK && once.fired == 1 && rep.fired == 1);
    assert(sk_loop_step(loop, 160) == SK_OK && rep.fired == 2); /* self-cancels */
    assert(sk_loop_step(loop, 200) == SK_IDLE && rep.fired == 2);

    /* Remaining timeout comes purely from sk_input (hold at 600ms). */
    assert(sk_loop_timeout(loop, inp, 200) == 400);
    assert(sk_input_feed(inp, SK_INPUT_CANCEL, 0, 0, 0, 200, &g) == SK_OK);
    assert(sk_loop_timeout(loop, inp, 200) == UINT32_MAX);

    /* Cooperative multi-step task forces timeout 0 until completion. */
    int steps = 3;
    uint64_t tid = sk_loop_task_add(loop, multi_step_task, &steps);
    assert(tid != 0);
    assert(sk_loop_timeout(loop, inp, 200) == 0);
    assert(sk_loop_step(loop, 200) == SK_OK && steps == 2);
    assert(sk_loop_timeout(loop, inp, 200) == 0);
    assert(sk_loop_step(loop, 200) == SK_OK && steps == 1);
    assert(sk_loop_step(loop, 200) == SK_OK && steps == 0);
    assert(sk_loop_timeout(loop, inp, 200) == UINT32_MAX);

    sk_input_destroy(inp);
    sk_loop_destroy(loop);
    puts("loop tests passed");
    return 0;
}
