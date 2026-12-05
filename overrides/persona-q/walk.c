/* The party's step through a labyrinth. */
#include "pace.h"

/* One update of a step: the walker (r0) moves its position (+0x3C8, x y z floats) a fixed amount along the
   direction the party faces, for 16 updates, or 6 when the byte at +0x1C3A is 1, counted at +0x3C0. Then it lands
   on the target (+0x3E0), the count goes back to 0 and it returns 1, else 0.
   The amount is 600 / (updates - 0.5) a frame; from update 15 on it is scaled by (16 - update), which the counts
   the game uses leave at 1. The direction comes from a table of signed bytes at 0x004FF96C, 18 per facing (the byte
   the word at 0x00501010 points to) and 3 per heading (+0x3B0): x, then z.
   At 60 Hz every update is half of one: half the amount, and the count runs to twice the updates. The count is not
   held to 30 Hz values like others here: 0x001B2738 and 0x001D8770 act once when it is exactly 1 (the step that
   sets the labyrinth's objects moving), and a held count would be 1 for two updates. Nothing reads it as a range. */
RECOMP_OVERRIDE(0x001BA7F0) {
    if (!pace_sixty())
        TAIL_CALL(RECOMP_ORIGINAL(0x001BA7F0));
    uint32_t walker = ctx->r[0];
    int halves = pace_steps();
    int updates = mem_read8(ctx, walker + 0x1C3A) == 1 ? 6 : 16;
    uint32_t facing = mem_read8(ctx, mem_read32(ctx, 0x00501010));
    uint32_t row = 0x004FF96C + facing * 18 + mem_read32(ctx, walker + 0x3B0) * 3;
    float x = (float)(int8_t)mem_read8(ctx, row), z = (float)(int8_t)mem_read8(ctx, row + 1);

    int32_t count = (int32_t)mem_read32(ctx, walker + 0x3C0);
    int32_t update = count / halves;
    float amount = 600.0f / ((float)updates - 0.5f);
    if (update >= 15)
        amount = amount / (16.0f - 15.0f) * (16.0f - (float)update);
    amount /= (float)halves;

    uint32_t at = walker + 0x3C8;
    pace_writef(ctx, at, pace_readf(ctx, at) + x * amount);
    pace_writef(ctx, at + 4, pace_readf(ctx, at + 4) + 0.0f * amount);
    pace_writef(ctx, at + 8, pace_readf(ctx, at + 8) + z * amount);

    count += 1;
    if (count < updates * halves) {
        mem_write32(ctx, walker + 0x3C0, (uint32_t)count);
        ctx->r[0] = 0;
    } else {
        for (uint32_t i = 0; i < 12; i += 4)
            mem_write32(ctx, at + i, mem_read32(ctx, walker + 0x3E0 + i));
        mem_write32(ctx, walker + 0x3C0, 0);
        ctx->r[0] = 1;
    }
    RETURN_TO(ctx->r[14]);
}

/* A turn of the party (r0, the walker). In state 0 (+0x3BC) each update counts at +0x3C0 and sets the facing
   angle (+0x32C, whole degrees) eased from +0x330 to +0x334 over 9 updates; state 1 waits 4 updates, then starts
   the second half of a U-turn or ends the turn. The game's first call (0x00305770) only works out an address it
   does not use.
   At 60 Hz the extra updates leave the count and state alone and set the angle half an update on, so the turn
   takes as long and moves every refresh. */
RECOMP_OVERRIDE(0x00303128) {
    if (!pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x00303128));
    uint32_t walker = ctx->r[0];
    if (mem_read32(ctx, walker + 0x3BC) == 0) {
        int32_t count = (int32_t)mem_read32(ctx, walker + 0x3C0);
        float from = (float)(int32_t)mem_read32(ctx, walker + 0x330);
        float to = (float)(int32_t)mem_read32(ctx, walker + 0x334);
        mem_write32(ctx, walker + 0x32C, (uint32_t)(int32_t)pace_eased(9, (float)count + 0.5f, from, to));
    }
    ctx->r[0] = 0;
    RETURN_TO(ctx->r[14]);
}

/* The walker's state machine (r0, state byte at +2). State 0x14, after a step, counts +0x3C0 to 2 before taking
   input again. At 60 Hz the extra updates take one off that count first (0 to -1), so the wait takes as long. */
RECOMP_OVERRIDE(0x001D78B4) {
    if (pace_extra(ctx) && mem_read8(ctx, ctx->r[0] + 2) == 0x14) {
        int32_t count = (int32_t)mem_read32(ctx, ctx->r[0] + 0x3C0);
        if (count >= 0)
            mem_write32(ctx, ctx->r[0] + 0x3C0, (uint32_t)(count - 1));
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x001D78B4));
}
