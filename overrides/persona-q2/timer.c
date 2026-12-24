/* The timer of a model's motion: its time at +0x38, the time before at +0x3C, its rate at +0x40, its limits at +0x44
   and +0x48 (all floats), a callback that wraps or clamps a time at +0x4C, and a byte at +0x58 set with every new
   time. */
#include "pace.h"

/* shows the timer at time in this extra update, brought into its limits (not one with neither of the two callbacks) */
static void timer_show(Context *ctx, uint32_t timer, float time) {
    float start = pace_readf(ctx, timer + 0x44), end = pace_readf(ctx, timer + 0x48), length = end - start;
    switch (mem_read32(ctx, timer + 0x4C)) {
    case 0x001F84F4: /* starts again at its end */
        time = length == 0.0f ? 0.0f : fmodf(time - start, length);
        time += time < 0.0f ? end : start;
        break;
    case 0x001E95AC: /* stops there */
        time = time > end ? end : time < start ? start : time;
        break;
    default:
        return;
    }
    if (mem_read32(ctx, SHOWN_COUNT) + 3 > SHOWN_MOST)
        return; /* all three or none */
    pace_show(ctx, timer + 0x3C, mem_read32(ctx, timer + 0x38));
    pace_showf(ctx, timer + 0x38, time);
    /* 1 now, and again once the time is back: the draw that shows it writes 0 there, what put_back takes as ours */
    mem_write8(ctx, timer + 0x58, 1);
    pace_show(ctx, timer + 0x58, mem_read32(ctx, timer + 0x58) & ~0xFFu);
    mem_write8(ctx, timer + 0x58, 1);
}

/* Adds the rate to the time, unless the rate is 0. The labyrinth's models do it as they are drawn, so in the extra
   updates too: half of it then. */
RECOMP_OVERRIDE(0x004A0D34) {
    if (!pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x004A0D34));
    float rate = pace_readf(ctx, ctx->r[0] + 0x40);
    if (rate != 0.0f)
        timer_show(ctx, ctx->r[0], pace_readf(ctx, ctx->r[0] + 0x38) + rate / 2.0f);
    RETURN_TO(ctx->r[14]);
}

/* Sets the time to s0. From 0x003A44D8 that is half a frame on in an extra update (labyrinth.c), but not past the
   end. */
RECOMP_OVERRIDE(0x001BDCA4) {
    if (pace_extra(ctx) && ctx->r[14] > 0x003A44D8 && ctx->r[14] < 0x003A4540) {
        float time = vfp_from_s(ctx->vfp[0]), end = pace_readf(ctx, ctx->r[0] + 0x48);
        timer_show(ctx, ctx->r[0], time > end ? end : time);
        RETURN_TO(ctx->r[14]);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x001BDCA4));
}
