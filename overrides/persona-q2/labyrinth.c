/* What the labyrinth's task DgDrawCalc (0x0027DDC0) moves: the camera, the map's parts and the objects. */
#include "pace.h"

/* checks on where the party is, and fades counted in updates */
RECOMP_OVERRIDE(0x003E2D10) { ONLY_OWN(0x003E2D10); }
RECOMP_OVERRIDE(0x003C70E8) { ONLY_OWN(0x003C70E8); }
RECOMP_OVERRIDE(0x0030CC4C) { ONLY_OWN(0x0030CC4C); }
RECOMP_OVERRIDE(0x0038C698) { ONLY_OWN(0x0038C698); }
RECOMP_OVERRIDE(0x0036F05C) { ONLY_OWN(0x0036F05C); }
RECOMP_OVERRIDE(0x0027A95C) { ONLY_OWN(0x0027A95C); }
RECOMP_OVERRIDE(0x00277A4C) { ONLY_OWN(0x00277A4C); }
/* the map's parts fading in and out, and starting the motion queued after their last */
RECOMP_OVERRIDE(0x002F1140) { ONLY_OWN(0x002F1140); }

/* The camera, the first thing DgDrawCalc calls. After it, each of the map's parts (walker + 0x22114: the parts at +4,
   0x30 bytes each, and how many at +8) with a 0 at +0x24 counts its motion's frame at +0x2C up to its length and shows
   it: held in an extra update, which shows half a frame on (0x003A44D8). */
RECOMP_OVERRIDE(0x00238C14) {
    if (pace_extra(ctx) && pace_first(ctx, PARTS_SET)) {
        uint32_t list = ctx->r[0] + 0x18E0 + 0x20834, parts = mem_read32(ctx, list + 4);
        for (int32_t i = 0; i < (int32_t)mem_read32(ctx, list + 8) && i < LIST_MAX; i++) {
            uint32_t part = parts + (uint32_t)i * 0x30;
            if (mem_read8(ctx, part + 0x24) == 0)
                pace_hold(ctx, part + 0x2C);
        }
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x00238C14));
}

/* The camera's two halves. Looking around with the Circle Pad (0x002AE324) moves the look, two floats of the walker at
   +0x9D0, towards the pad by at most so much an update, and notes the first one at +0x9DC. In an extra update the pad
   is the last update's, so it moves as the next will: the picture (0x0025F314) gets half of that. */
RECOMP_OVERRIDE(0x002AE324) {
    if (pace_extra(ctx)) {
        mem_write32(ctx, LOOK_WAS, mem_read32(ctx, ctx->r[0] + 0x9D0));
        mem_write32(ctx, LOOK_WAS + 4, mem_read32(ctx, ctx->r[0] + 0x9D4));
        mem_write32(ctx, LOOK_WAS + 8, mem_read32(ctx, ctx->r[0] + 0x9DC));
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x002AE324));
}

RECOMP_OVERRIDE(0x0025F314) {
    if (ctx->r[14] == 0x00238C3C && pace_extra(ctx) && pace_first(ctx, LOOK_SET)) {
        for (uint32_t i = 0; i < 8; i += 4) {
            uint32_t address = ctx->r[0] + 0x9D0 + i;
            float next = pace_readf(ctx, address);
            mem_write32(ctx, address, mem_read32(ctx, LOOK_WAS + i));
            pace_showf(ctx, address, (pace_readf(ctx, address) + next) / 2.0f);
        }
        mem_write32(ctx, ctx->r[0] + 0x9DC, mem_read32(ctx, LOOK_WAS + 8));
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x0025F314));
}

/* Things that move about on their own (FOEs and the like): [r0 + 4] of them, 0x17C bytes each from [r0 + 0x7C]. Each
   one in use (0x0014C814) runs its behaviour (0x002F1A10), then counts its motion's frame ([+0x150] + 0x24), +0x41 (a
   signed byte) up to 40, and +0x48 when its flags (+0x18) have 0x10, a move: it turns over the first 4 counts and
   slides a tile over the next ones, and at a count of exactly 4 the slide starts.
   An extra update holds those counts and the eases below go half a count on. An object about to start its slide again
   sits it out: its bit in SITTING, by its place in the list, tells 0x0014C814. */
RECOMP_OVERRIDE(0x002CD2BC) {
    if (pace_extra(ctx) && pace_first(ctx, OBJECTS_SET)) {
        uint32_t list = ctx->r[0], objects = mem_read32(ctx, list + 0x7C);
        for (uint32_t word = SITTING; word < SHOWN_COUNT; word += 4)
            mem_write32(ctx, word, 0);
        for (int32_t i = 0; i < (int32_t)mem_read32(ctx, list + 4) && i < LIST_MAX; i++) {
            uint32_t object = objects + (uint32_t)i * 0x17C, flags = mem_read32(ctx, object + 0x18);
            uint32_t motion = mem_read32(ctx, object + 0x150);
            if (!(flags & 1))
                continue;
            if ((flags & 0x10) && mem_read32(ctx, object + 0x48) == 5 && i < SITTING_MOST) {
                uint32_t word = SITTING + (uint32_t)i / 32 * 4;
                mem_write32(ctx, word, mem_read32(ctx, word) | 1u << i % 32);
                continue;
            }
            if (motion && mem_read32(ctx, motion))
                pace_hold(ctx, motion + 0x24);
            if (flags & 0x10)
                pace_hold(ctx, object + 0x48);
            int8_t shown = (int8_t)mem_read8(ctx, object + 0x41);
            if (shown < 40)
                mem_write8(ctx, object + 0x41, (uint8_t)(shown - 1));
        }
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x002CD2BC));
}

/* is the object (r1) in use, asked by the loop above */
RECOMP_OVERRIDE(0x0014C814) {
    if (ctx->r[14] == 0x002CD300 && pace_extra(ctx)) {
        uint32_t i = (ctx->r[1] - mem_read32(ctx, ctx->r[0] + 0x7C)) / 0x17C;
        if (i < SITTING_MOST && (mem_read32(ctx, SITTING + i / 32 * 4) >> i % 32 & 1))
            return sit_out(ctx);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x0014C814));
}

/* has the object's motion ended: not in an extra update, whose motions are half a frame on */
RECOMP_OVERRIDE(0x003A91AC) { ONLY_OWN(0x003A91AC); }

/* from s0 to s1 by r1 of r0 steps */
RECOMP_OVERRIDE(0x00164CFC) {
    uint32_t back = ctx->r[14];
    /* the slide's three axes in 0x002F1A10 */
    if (!pace_extra(ctx) || back < 0x002F1C1C || back > 0x002F1D1C)
        TAIL_CALL(RECOMP_ORIGINAL(0x00164CFC));
    int32_t steps = (int32_t)ctx->r[0];
    float step = (float)(int32_t)ctx->r[1] + 0.5f, from = vfp_from_s(ctx->vfp[0]), to = vfp_from_s(ctx->vfp[1]);
    if (steps > 0 && step < (float)steps)
        to = step <= 0.0f ? from : from + (to - from) * (step / (float)steps);
    pace_sets(ctx, 0, to);
    RETURN_TO(back);
}

/* the angle r1 of r0 steps from s0 to s1 the shorter way */
RECOMP_OVERRIDE(0x00341A00) {
    /* the turn before a slide in 0x002F1A10 */
    if (!pace_extra(ctx) || ctx->r[14] != 0x002F1B30)
        TAIL_CALL(RECOMP_ORIGINAL(0x00341A00));
    float step = (float)(int32_t)ctx->r[1] + 0.5f;
    pace_sets(ctx, 0, pace_eased((int32_t)ctx->r[0], step, vfp_from_s(ctx->vfp[0]), vfp_from_s(ctx->vfp[1])));
    RETURN_TO(ctx->r[14]);
}

/* Shows a model's motions (up to three timers) at the frame in s0. The counts above are held in an extra update: half a
   frame on. */
RECOMP_OVERRIDE(0x003A44D8) {
    if (pace_extra(ctx) && (ctx->r[14] == 0x0027DECC || ctx->r[14] == 0x002CD310))
        pace_sets(ctx, 0, floorf(vfp_from_s(ctx->vfp[0])) + 0.5f); /* floor: this can be entered twice */
    TAIL_CALL(RECOMP_ORIGINAL(0x003A44D8));
}
