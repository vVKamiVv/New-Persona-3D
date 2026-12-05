/* A timer the game advances once an update. */
#include "pace.h"

/* The timer (r0) adds its rate (+0x40, a float) to its time (+0x38) unless the rate is 0, then has its
   callback (+0x4C, called with +0x50 in r0, the new time in s2 and the limits at +0x44 and +0x48 in s0
   and s1) wrap or clamp it. The callback's s0 becomes the time, the old time goes to +0x3C, and the byte
   at +0x58 is set. At 60 Hz half the rate is added.
   This runs the function up to the callback with that change, then the game's own code from the call on,
   so the rest is the game's whichever way the callback comes back. */
RECOMP_OVERRIDE(0x0047CF5C) {
    if (!pace_sixty())
        TAIL_CALL(RECOMP_ORIGINAL(0x0047CF5C));
    uint32_t timer = ctx->r[0];
    float rate = pace_readf(ctx, timer + 0x40);
    if (rate == 0.0f)
        RETURN_TO(ctx->r[14]);
    /* push {r4, lr} */
    ctx->r[13] -= 8;
    mem_write32(ctx, ctx->r[13], ctx->r[4]);
    mem_write32(ctx, ctx->r[13] + 4, ctx->r[14]);
    ctx->r[4] = timer;
    pace_sets(ctx, 2, pace_readf(ctx, timer + 0x38) + rate / (float)pace_steps());
    pace_sets(ctx, 0, pace_readf(ctx, timer + 0x44));
    pace_sets(ctx, 1, pace_readf(ctx, timer + 0x48));
    uint32_t callback = mem_read32(ctx, timer + 0x4C);
    ctx->r[0] = mem_read32(ctx, timer + 0x50);
    ctx->r[1] = callback;
    /* blx r1, back to the game's code after it */
    ctx->r[14] = 0x0047CF94;
    return pace_jump(ctx, callback);
}
