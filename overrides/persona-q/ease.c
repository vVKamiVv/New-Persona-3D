/* Values the game eases toward a target over a number of updates. */
#include <math.h>
#include "pace.h"

/* r0 holds two eases: a count (+0), a length in updates (+4) and a target float (+0xC), then the same at +0x10.
   While the count is under the length, the value (read by 0x0033CDB8 and written by 0x0033CDAC; the second one by
   0x0033CDA0 and 0x0033CD94) moves f = (count + 1) / length of the way left to the target, and the count goes up.
   At 60 Hz every update moves 1 - sqrt(1 - f) of the way and only the updates of the 30 Hz game count, so two
   updates land where one 30 Hz update does and the count means what it did.
   The calls are made as the game makes them, its registers and stack the same, so if the host takes over during
   one the game's own code goes on from there: that update moves the 30 Hz way. */
RECOMP_OVERRIDE(0x00102A10) {
    if (!pace_sixty())
        TAIL_CALL(RECOMP_ORIGINAL(0x00102A10));
    static const uint32_t calls[2][4] = {
        /* read, back to, write, back to */
        {0x0033CDB8, 0x00102A28, 0x0033CDAC, 0x00102A58},
        {0x0033CDA0, 0x00102A68, 0x0033CD94, 0x00102A98},
    };
    int extra = pace_extra(ctx);
    /* push {r4, lr} */
    ctx->r[13] -= 8;
    mem_write32(ctx, ctx->r[13], ctx->r[4]);
    mem_write32(ctx, ctx->r[13] + 4, ctx->r[14]);
    uint32_t ease = ctx->r[4] = ctx->r[0];
    for (int i = 0; i < 2; i++) {
        uint32_t at = ease + 0x10 * i;
        uint32_t count = mem_read32(ctx, at), length = mem_read32(ctx, at + 4);
        if (count >= length)
            continue;
        if (pace_call(ctx, calls[i][0], calls[i][1]) == RECOMP_STOPPED)
            return RECOMP_STOPPED;
        float value = vfp_from_s(ctx->vfp[0]);
        float whole = (float)(count + 1) / (float)length;
        float part = whole >= 1.0f ? 1.0f : 1.0f - sqrtf(1.0f - whole);
        if (!extra)
            mem_write32(ctx, at, count + 1);
        pace_sets(ctx, 0, value + (pace_readf(ctx, at + 0xC) - value) * part);
        if (pace_call(ctx, calls[i][2], calls[i][3]) == RECOMP_STOPPED)
            return RECOMP_STOPPED;
    }
    /* pop {r4, pc} */
    uint32_t back = mem_read32(ctx, ctx->r[13] + 4);
    ctx->r[4] = mem_read32(ctx, ctx->r[13]);
    ctx->r[13] += 8;
    RETURN_TO(back);
}
