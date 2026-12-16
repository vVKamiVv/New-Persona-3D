/* Things on screen the game times in updates. */
#include "pace.h"

/* Draws a marker (the block at [r1 + 0x38]) that, in states 2 to 4 (its first byte), counts updates at +0x3C and
   flips the byte at +0x28 after 15, a blink. At 60 Hz the extra updates take one off the count first, so the
   game's own +1 leaves it where it was (0 goes to 0xFFFFFFFF, which +1 makes 0 again). Taking it back after the
   call would not do: the drawing hands over to the host often enough that code after a guest call is skipped.
   Only a count of 15 or less is taken from, so if the game skips the count (it does when 0x002CCE54 says so) it
   stops at 0xFFFFFFFF, which the game's next +1 makes 0. */
RECOMP_OVERRIDE(0x003BF870) {
    if (pace_extra(ctx)) {
        uint32_t marker = mem_read32(ctx, ctx->r[1] + 0x38);
        uint32_t count = mem_read32(ctx, marker + 0x3C);
        if ((uint8_t)(mem_read8(ctx, marker) - 2) <= 2 && count <= 15)
            mem_write32(ctx, marker + 0x3C, count - 1);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x003BF870));
}

/* The labyrinth's on-screen help (the block at [r0 + 0x38]): it counts updates without input at +0x14, which brings
   up the button hints, and in state 2 (u16 at +2) with bit 1 of the u16 at +0 counts the signed byte at +0x18 down
   to 0. At 60 Hz:
   - the countdown: the extra updates add one first, under the game's own test, so its -1 leaves it as it was;
   - the idle count is counted only on some paths (input sets it, other paths leave it), so the extra update's +1
     is taken back when the next update comes in, if the count is then one more than before it. */
static uint32_t idle_help, idle_before;
static int idle_pending;

RECOMP_OVERRIDE(0x0044D1F4) {
    uint32_t help = mem_read32(ctx, ctx->r[0] + 0x38);
    if (idle_pending && idle_help == help && mem_read32(ctx, help + 0x14) == idle_before + 1)
        mem_write32(ctx, help + 0x14, idle_before);
    idle_pending = 0;
    if (pace_extra(ctx)) {
        idle_help = help;
        idle_before = mem_read32(ctx, help + 0x14);
        idle_pending = 1;
        int8_t left = (int8_t)mem_read8(ctx, help + 0x18);
        if (mem_read16(ctx, help + 2) == 2 && (mem_read16(ctx, help) & 2) && left > 0 && left < 127)
            mem_write8(ctx, help + 0x18, (uint8_t)(left + 1));
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x0044D1F4));
}

/* A screen fade (task "fadeCalc", block [r0 + 0x38]): state +4 is 1 (start out), 2 (count +0x10 up by one an update
   to the length +0xC, then 3, held), 4 (start in) or 5 (count down to below 0, then 0, off); the on flag +0x14 is set
   while it runs. Every update ends by queueing its draw (0x00115D40, from 0x00110768), which reads the block when the
   frame is drawn and shades by count / length (type +8 picks the look).
   On the updates a 30 Hz game doesn't have the count and state stay, and the fade draws half a step on: count and
   length are doubled, plus or minus one, and put back at its next run, unless the game changed them since. */
static struct fade {
    uint32_t block, update;
    int32_t count, length, wrote_count, wrote_length;
} fades_saved[4];

static uint32_t fade_update(Context *ctx) { return mem_read32(ctx, mem_read32(ctx, 0x005271C0) + 4); }

RECOMP_OVERRIDE(0x001106C0) {
    uint32_t task = ctx->r[0], block = mem_read32(ctx, task + 0x38), update = fade_update(ctx);
    struct fade *slot = NULL;
    int stepped = 0; /* already half a step on this update */
    for (int i = 0; i < 4; i++) {
        struct fade *f = &fades_saved[i];
        if (f->block && update - f->update > 1)
            f->block = 0; /* its task ended before the next update */
        if (!f->block || f->block != block)
            continue;
        if (update == f->update) {
            stepped = 1;
            continue;
        }
        if ((int32_t)mem_read32(ctx, block + 0x10) == f->wrote_count &&
            (int32_t)mem_read32(ctx, block + 0xC) == f->wrote_length) {
            mem_write32(ctx, block + 0x10, (uint32_t)f->count);
            mem_write32(ctx, block + 0xC, (uint32_t)f->length);
        }
        f->block = 0;
    }
    if (!block || !pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x001106C0));
    uint32_t state = mem_read32(ctx, block + 4);
    int32_t count = (int32_t)mem_read32(ctx, block + 0x10), length = (int32_t)mem_read32(ctx, block + 0xC);
    int32_t half = length > 0x3FFFFFFF ? 0  /* doubled below */
                   : state == 2 && count >= 0 && count < length ? 1 : state == 5 && count > 0 && count <= length ? -1 : 0;
    for (int i = 0; half && !stepped && !slot && i < 4; i++)
        if (!fades_saved[i].block)
            slot = &fades_saved[i];
    if (slot) {
        *slot = (struct fade){block, update, count, length, count * 2 + half, length * 2};
        mem_write32(ctx, block + 0x10, (uint32_t)slot->wrote_count);
        mem_write32(ctx, block + 0xC, (uint32_t)slot->wrote_length);
    }
    /* the function's own push {r4, lr}, then its draw tail with r4 the task */
    ctx->r[13] -= 8;
    mem_write32(ctx, ctx->r[13], ctx->r[4]);
    mem_write32(ctx, ctx->r[13] + 4, ctx->r[14]);
    ctx->r[4] = task;
    return pace_jump(ctx, 0x00110768);
}
