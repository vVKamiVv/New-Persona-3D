/* The party's step through a labyrinth. */
#include "pace.h"

/* One update of a step: the walker (r0) moves its position (+0x3C8, x y z floats) a fixed amount along the
   direction the party faces, for 16 updates, or 6 when the byte at +0x1C3A is 1, counted at +0x3C0. Then it lands
   on the target (+0x3E0), the count goes back to 0 and it returns 1, else 0.
   The amount is 600 / (updates - 0.5) a frame; from update 15 on it is scaled by (16 - update), which the counts
   the game uses leave at 1. The direction comes from a table of signed bytes at 0x004FF96C, 18 per facing (the byte
   the word at 0x00501010 points to) and 3 per heading (+0x3B0): x, then z.
   At 60 Hz every update is half of one: half the amount, and the count runs to twice the updates. The count is not
   held to 30 Hz values like others here: 0x001B2738 (sets the labyrinth's objects moving) and 0x001D8770
   (the sound of the step) act once when it is exactly 1, and a held count would be 1 for two updates. A damage
   floor hurts the party when it is exactly the byte HURTS_AT (0x001D8914), so that is in the count's units too.
   Nothing reads it as a range.
   HALVES says which of the two the count is in, for when 60 FPS is turned on or off, or a state saved at the other
   rate is loaded, in the middle of a step. */
#define HALVES 0x0065BFF8 /* unused by the game, like the option's word after it (frame.c) */
#define HURTS_AT 0x004FF5D8 /* 5, or 1 in the short step, set as a step starts (0x00305330) */

RECOMP_OVERRIDE(0x001BA7F0) {
    uint32_t walker = ctx->r[0], sixty = (uint32_t)pace_sixty();
    int halves = pace_steps();
    int updates = mem_read8(ctx, walker + 0x1C3A) == 1 ? 6 : 16;
    if (mem_read32(ctx, HALVES) != sixty) {
        /* down, but not from 1 to 0: the count would be 1 twice */
        uint32_t counted = mem_read32(ctx, walker + 0x3C0);
        mem_write32(ctx, walker + 0x3C0, sixty ? counted * 2 : counted > 1 ? counted / 2 : counted);
        mem_write32(ctx, HALVES, sixty);
    }
    mem_write8(ctx, HURTS_AT, (uint8_t)((updates == 6 ? 1 : 5) * halves));
    if (!sixty)
        TAIL_CALL(RECOMP_ORIGINAL(0x001BA7F0));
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
   angle (+0x32C, whole degrees) eased from +0x330 to +0x334 over 9 updates; state 1 takes one update, then starts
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

/* Going through a door or down stairs: the walker's mode (byte +4, set by 0x00305188, which zeroes +8..+0x10) is 7,
   whose update 0x001B180C (table 0x004FF7D0, run from 0x0044BEC8) counts updates at +0x10, then fades the screen out,
   sets the party's state to 6 once it is dark (0x00363564) and ends when the screen has faded back in. It counts in
   updates, so on the updates a 30 Hz game doesn't have it sits out. */
RECOMP_OVERRIDE(0x001B180C) {
    if (pace_extra(ctx)) {
        ctx->r[0] = 0;
        RETURN_TO(ctx->r[14]);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x001B180C));
}

/* the party's state 5 walks the walker ([0x004FF928]) 10 units an update along its facing once +8 has counted past
   30: x and z from the signed bytes at 0x00500E68 + 2 * (facing angle +0x32C / 90) (0x002FACC8), added by
   0x001A5AFC to +0x3C8 and +0x3D0 */
static struct {
    uint32_t walker, update, x, z, wrote_x, wrote_z;
} walked;

static uint32_t walk_update(Context *ctx) { return mem_read32(ctx, mem_read32(ctx, 0x005271C0) + 4); }

/* The party in a labyrinth (task "player model proc", block [r0 + 0x38], state halfword +0): loads and plays the
   members' motions and, through a door, waits (state 5 counts +8 to 31), walks (state 5 after) and ends (6, 7, 3,
   then 4). It only works its states, all in updates, so on the updates a 30 Hz game doesn't have it sits out; the
   walk in state 5 instead goes half its step then, and that half is put back at the next call (whatever the state
   is by then, unless the position changed since), so the party moves every refresh and is where it is at 30 Hz on
   each 30 Hz update. */
RECOMP_OVERRIDE(0x001B7B8C) {
    uint32_t update = walk_update(ctx);
    if (walked.walker && update != walked.update) {
        /* only onto the next update and the same walker (the party may have left the labyrinth in between) */
        if (update == walked.update + 1 && walked.walker == mem_read32(ctx, 0x004FF928) &&
            mem_read32(ctx, walked.walker + 0x3C8) == walked.wrote_x &&
            mem_read32(ctx, walked.walker + 0x3D0) == walked.wrote_z) {
            mem_write32(ctx, walked.walker + 0x3C8, walked.x);
            mem_write32(ctx, walked.walker + 0x3D0, walked.z);
        }
        walked.walker = 0;
    }
    if (!pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x001B7B8C));
    uint32_t party = mem_read32(ctx, ctx->r[0] + 0x38);
    uint32_t walker = mem_read32(ctx, 0x004FF928);
    if (!walked.walker && walker && party && (int16_t)mem_read16(ctx, party) == 5 &&
        (int16_t)mem_read16(ctx, party + 8) > 30) {
        int32_t quarter = (int32_t)mem_read32(ctx, walker + 0x32C) / 90;
        uint32_t row = 0x00500E68 + (uint32_t)(int16_t)quarter * 2;
        float x = (float)(int8_t)mem_read8(ctx, row), z = (float)(int8_t)mem_read8(ctx, row + 1);
        walked.walker = walker;
        walked.update = update;
        walked.x = mem_read32(ctx, walker + 0x3C8);
        walked.z = mem_read32(ctx, walker + 0x3D0);
        pace_writef(ctx, walker + 0x3C8, pace_readf(ctx, walker + 0x3C8) + x * 5.0f);
        pace_writef(ctx, walker + 0x3D0, pace_readf(ctx, walker + 0x3D0) + z * 5.0f);
        walked.wrote_x = mem_read32(ctx, walker + 0x3C8);
        walked.wrote_z = mem_read32(ctx, walker + 0x3D0);
    }
    ctx->r[0] = 0;
    RETURN_TO(ctx->r[14]);
}
