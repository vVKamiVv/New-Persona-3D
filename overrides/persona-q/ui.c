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
