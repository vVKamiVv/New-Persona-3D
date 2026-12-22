/* The swirl a battle starts with, at 60 Hz (task shdEncountFade, 0x002447A0; it queues the draw 0x002447D8 each
   update).

   The draw moves the swirl's state (+4) on, then its shapes (a list at [+0x28] + 0x10) and the seven corners of the
   wipe that opens on the battle (at [+0x2C]), each by a count of its own that it adds one to, and draws them. On the
   updates a 30 Hz game doesn't have, it only draws: it starts after the switch over the state, the counts end where
   they were, and the shapes and corners are worked out half a count further. */
#include "pace.h"

RECOMP_OVERRIDE(0x002447D8) {
    if (!pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x002447D8));
    pace_prologue(ctx, 5, 1, 0x14);
    ctx->r[4] = ctx->r[0];
    pace_sets(ctx, 16, 0.0f);
    return pace_jump(ctx, 0x00244A3C);
}

/* takes one off the count at address, which the original adds back. Once an update: an override can run twice for one
   call (see 0x00338840 in menus.c). */
static void hold_count(Context *ctx, uint32_t address) {
    static uint32_t held, held_update;
    uint32_t update = mem_read32(ctx, mem_read32(ctx, 0x005271C0) + 4);
    if (!pace_extra(ctx) || (held == address && held_update == update))
        return;
    held = address;
    held_update = update;
    mem_write32(ctx, address, mem_read32(ctx, address) - 1);
}

/* a shape (r0): its count is +0x30, its size and angle (+0x28, +0x2C) come from curves by the count */
RECOMP_OVERRIDE(0x003D0610) {
    hold_count(ctx, ctx->r[0] + 0x30);
    TAIL_CALL(RECOMP_ORIGINAL(0x003D0610));
}

/* the value of a curve (r0, r1 keys) at s0; the shapes' two calls have the count in r5 */
RECOMP_OVERRIDE(0x002B73E4) {
    if ((ctx->r[14] == 0x003D0650 || ctx->r[14] == 0x003D0668) && pace_extra(ctx))
        pace_sets(ctx, 0, (float)(int32_t)ctx->r[5] + 0.5f);
    TAIL_CALL(RECOMP_ORIGINAL(0x002B73E4));
}

/* a corner (r0): its count is +0x1C, from the delay +0x18 (a float) on it moves for +0x20 counts */
RECOMP_OVERRIDE(0x0041B5F4) {
    hold_count(ctx, ctx->r[0] + 0x1C);
    TAIL_CALL(RECOMP_ORIGINAL(0x0041B5F4));
}

/* r0 = r1 - r2, two floats each; the corner (r4) calls it with how far it is, 0 to 1, in s16 */
RECOMP_OVERRIDE(0x001A5A18) {
    if (ctx->r[14] == 0x0041B66C && pace_extra(ctx)) {
        uint32_t corner = ctx->r[4];
        float moved = (float)mem_read32(ctx, corner + 0x1C) + 0.5f - pace_readf(ctx, corner + 0x18);
        float part = moved / (float)mem_read32(ctx, corner + 0x20);
        pace_sets(ctx, 16, part < 1.0f ? part : 1.0f);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x001A5A18));
}
