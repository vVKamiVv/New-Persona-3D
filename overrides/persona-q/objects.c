/* Things that move about a labyrinth on their own (FOEs and the like). */
#include "pace.h"

/* Updates the labyrinth's objects: [r0 + 4] of them, 0x144 bytes each from [r0 + 0xD0]. Each one in use (bit 0 of
   its flags at +0x18, which 0x0032B744 tests) runs its behaviour, then counts +0x39 (a signed byte) up to 40, and
   +0x40 when its flags have 0x10, a move: one behaviour (0x0024B168) turns the object over the first 4 counts and
   slides it a tile over the next ones, its pose worked out from the count each update; at a count of exactly 4,
   unless the flags have 0x20, it starts the slide (a motion and more).
   At 60 Hz the extra updates take one off both counts first, so the game's +1 leaves them as they were and every
   check on them keeps its 30 Hz timing; the eases below place the object half a count on. That would show the
   behaviour a count of 4 twice, so on the extra update just after (count 5) the object sits the update out
   instead (see 0x0032B744 below): it holds still for that half. A count below 0 is not taken from. */
static int sits_out(Context *ctx, uint32_t object) {
    uint32_t flags = mem_read32(ctx, object + 0x18);
    return (flags & 0x10) && !(flags & 0x20) && mem_read32(ctx, object + 0x40) == 5;
}

/* the objects sitting out this extra update, picked before the counts change, and the update count they're for */
static uint32_t sitting[64], sitting_count, sitting_update;

static uint32_t update_count(Context *ctx) { return mem_read32(ctx, mem_read32(ctx, 0x005271C0) + 4); }

RECOMP_OVERRIDE(0x00223A90) {
    if (pace_extra(ctx)) {
        uint32_t list = ctx->r[0], objects = mem_read32(ctx, list + 0xD0);
        sitting_count = 0;
        sitting_update = update_count(ctx);
        for (int32_t i = 0; i < (int32_t)mem_read32(ctx, list + 4); i++) {
            uint32_t object = objects + (uint32_t)i * 0x144, flags = mem_read32(ctx, object + 0x18);
            if (!(flags & 1))
                continue;
            if (sits_out(ctx, object)) {
                if (sitting_count < 64)
                    sitting[sitting_count++] = object;
                continue;
            }
            int32_t count = (int32_t)mem_read32(ctx, object + 0x40);
            if ((flags & 0x10) && count >= 0)
                mem_write32(ctx, object + 0x40, (uint32_t)(count - 1));
            int8_t shown = (int8_t)mem_read8(ctx, object + 0x39);
            if (shown >= 0 && shown < 40)
                mem_write8(ctx, object + 0x39, (uint8_t)(shown - 1));
        }
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x00223A90));
}

/* is the object (r1) in use: bit 0 of its flags. For the loop above, on an extra update, also no for an object
   that has just started a slide. */
RECOMP_OVERRIDE(0x0032B744) {
    uint32_t object = ctx->r[1];
    ctx->r[0] = mem_read32(ctx, object + 0x18) & 1;
    if (ctx->r[0] && ctx->r[14] == 0x00223AD0 && pace_extra(ctx) && sitting_update == update_count(ctx)) {
        for (uint32_t i = 0; i < sitting_count; i++)
            if (sitting[i] == object)
                ctx->r[0] = 0;
    }
    RETURN_TO(ctx->r[14]);
}

/* from s0 to s1 by r1 of r0 steps: from at 0 or less, to at r0 or more (or r0 0 or less) */
RECOMP_OVERRIDE(0x00323788) {
    uint32_t back = ctx->r[14];
    /* the slide's three axes in 0x0024B168 */
    if (!pace_extra(ctx) || (back != 0x0024B46C && back != 0x0024B4A0 && back != 0x0024B4D4))
        TAIL_CALL(RECOMP_ORIGINAL(0x00323788));
    int32_t steps = (int32_t)ctx->r[0];
    float step = (float)(int32_t)ctx->r[1] + 0.5f, from = vfp_from_s(ctx->vfp[0]), to = vfp_from_s(ctx->vfp[1]);
    float value = to;
    if (steps > 0 && step <= 0.0f)
        value = from;
    else if (steps > 0 && step < (float)steps)
        value = from + (to - from) * (step / (float)steps);
    pace_sets(ctx, 0, value);
    RETURN_TO(back);
}

/* the angle r1 of r0 steps from s0 to s1 the shorter way, see pace_eased */
RECOMP_OVERRIDE(0x002EF174) {
    uint32_t back = ctx->r[14];
    /* the turn before a slide in 0x0024B168 */
    if (!pace_extra(ctx) || back != 0x0024B244)
        TAIL_CALL(RECOMP_ORIGINAL(0x002EF174));
    float step = (float)(int32_t)ctx->r[1] + 0.5f;
    pace_sets(ctx, 0, pace_eased((int32_t)ctx->r[0], step, vfp_from_s(ctx->vfp[0]), vfp_from_s(ctx->vfp[1])));
    RETURN_TO(back);
}
