/* The results screen after a battle at 60 Hz.

   Its tasks count everything in updates: BTL_RESULT_PROCESS (0x001BE05C, block [task + 0x38], phase +0) runs the
   screen and takes the presses, result_bg (0x001A98EC, block [0x001A9A28]) the background, result_spr (0x001AF1B0)
   and result_voice (0x001C37A8) wait for loads and pick the voice, and a rslt_gauge per member (0x001C33F4, block
   [task + 0x38]) fills the EXP bars. Most also queue their draws, which read the blocks when the frame is drawn.

   On the updates a 30 Hz game doesn't have, no count or phase moves: each task goes straight to where it queues its
   draw, with what moves put halfway to where the next 30 Hz update takes it. Those values are put back before any of
   these tasks runs again, so the 30 Hz updates go on unchanged. */
#include <math.h>
#include "pace.h"

static struct half {
    uint32_t address, before, wrote;
    int byte;
} halves[96];
static unsigned half_count;
static uint32_t half_update;

static uint32_t update_count(Context *ctx) { return mem_read32(ctx, mem_read32(ctx, 0x005271C0) + 4); }

static uint32_t half_read(Context *ctx, const struct half *half) {
    return half->byte ? mem_read8(ctx, half->address) : mem_read32(ctx, half->address);
}

static void half_write(Context *ctx, const struct half *half, uint32_t value) {
    if (half->byte)
        mem_write8(ctx, half->address, (uint8_t)value);
    else
        mem_write32(ctx, half->address, value);
}

/* writes value for this extra update's draw */
static void halfway(Context *ctx, uint32_t address, uint32_t value, int byte) {
    if (half_count == sizeof halves / sizeof halves[0])
        return; /* stays on its 30 Hz step */
    struct half *half = &halves[half_count++];
    *half = (struct half){address, 0, value, byte};
    half->before = half_read(ctx, half);
    half_write(ctx, half, value);
    half_update = update_count(ctx);
}

static void halfway_f(Context *ctx, uint32_t address, float value) {
    uint32_t bits;
    memcpy(&bits, &value, 4);
    halfway(ctx, address, bits, 0);
}

/* puts back what the last extra update wrote, unless it has changed since */
static void put_back(Context *ctx) {
    uint32_t since = update_count(ctx) - half_update;
    if (!since)
        return;
    while (half_count) {
        const struct half *half = &halves[--half_count];
        if (since == 1 && half_read(ctx, half) == half->wrote)
            half_write(ctx, half, half->before);
    }
}

/* the game's ease 0x0032BCD0 from 0 to length, type 1, at half a count past count */
static float eased(int32_t count, int32_t length) {
    float at = ((float)count + 0.5f) / (float)length;
    return at <= 0.0f ? 0.0f : at >= 1.0f ? 1.0f : sinf(1.57079633f * at);
}

/* a function's own prologue: push {r4 .. r<last>, lr}, vpush {d8 ..} (doubles of them), sub sp, sp, #room */
static void prologue(Context *ctx, int last, int doubles, uint32_t room) {
    ctx->r[13] -= 4;
    mem_write32(ctx, ctx->r[13], ctx->r[14]);
    for (int i = last; i >= 4; i--) {
        ctx->r[13] -= 4;
        mem_write32(ctx, ctx->r[13], ctx->r[i]);
    }
    for (int i = 15 + 2 * doubles; i >= 16; i--) {
        uint32_t bits;
        memcpy(&bits, &ctx->vfp[i], 4);
        ctx->r[13] -= 4;
        mem_write32(ctx, ctx->r[13], bits);
    }
    ctx->r[13] -= room;
}

/* BTL_RESULT_PROCESS. The members' models slide in in phase 8 (once byte +0x1D08 is 5) and out in phase 12, to
   +0x1D0C by the count +0x1D0A over 5 updates (the screen shows them an update late, so a refresh sooner than at 30).
   In phases 10 and 11 the draw 0x003534CC also steps the sparkles (3, or 5 when +0x1D10 is 0x20; 20 bytes each from
   +0x1CA4): the wait +0x10 goes down, then the angle +0xC goes up by the byte +0xE after it is drawn, and at 400 a
   new one is picked. The extra update sets each up so that the draw shows it half a step back and leaves wait and
   angle as they were. */
RECOMP_OVERRIDE(0x001BE05C) {
    put_back(ctx);
    if (!pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x001BE05C));
    uint32_t task = ctx->r[0], block = mem_read32(ctx, task + 0x38), phase = mem_read32(ctx, block);
    int32_t count = (int16_t)mem_read16(ctx, block + 0x1D0A);
    if (phase == 8 && mem_read8(ctx, block + 0x1D08) >= 5) /* the count has gone up since it was used */
        halfway_f(ctx, block + 0x1D0C, 50.0f - 50.0f * eased(count - 1, 5));
    else if (phase == 12) /* and here down */
        halfway_f(ctx, block + 0x1D0C, 50.0f - 50.0f * eased(count, 5));
    uint32_t kind = mem_read16(ctx, block + 0x1D10);
    for (uint32_t i = 0; (phase == 10 || phase == 11) && kind && i < (kind == 0x20 ? 5u : 3u); i++) {
        uint32_t sparkle = block + 0x1CA4 + 20 * i;
        int8_t wait = (int8_t)mem_read8(ctx, sparkle + 0x10);
        uint8_t step = mem_read8(ctx, sparkle + 0xE);
        if (wait > 0) {
            mem_write8(ctx, sparkle + 0x10, (uint8_t)(wait + 1));
        } else {
            mem_write16(ctx, sparkle + 0xC, (uint16_t)(mem_read16(ctx, sparkle + 0xC) - step / 2));
            halfway(ctx, sparkle + 0xE, step / 2, 1);
        }
    }
    prologue(ctx, 10, 0, 0x10);
    ctx->r[4] = block;
    ctx->r[8] = task;
    return pace_jump(ctx, 0x001BEF0C); /* its draws, from phase 4 */
}

/* The list of what was won slides in in phase 20: its draw 0x003534CC (r6 the block) eases by the count +0x1CA0 over
   5 updates. The extra update's draw asks for half a count more. */
RECOMP_OVERRIDE(0x0032BCD0) {
    if (ctx->r[14] == 0x00353774 && pace_extra(ctx) && mem_read32(ctx, ctx->r[6]) == 20) {
        ctx->r[0] = 2 * ctx->r[0] + 1;
        ctx->r[2] *= 2;
    }
    /* any draw of the town's menus that eases by it (menus.c) */
    float count = (float)(int32_t)ctx->r[0], half = pace_menu_count(ctx, count);
    if (half != count) {
        ctx->r[0] = (uint32_t)(int32_t)(2.0f * half);
        ctx->r[1] *= 2;
        ctx->r[2] *= 2;
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x0032BCD0));
}

/* result_bg: loads in states 0 and 1; state 2 runs the three below. */
RECOMP_OVERRIDE(0x001A98EC) {
    put_back(ctx);
    uint32_t block = mem_read32(ctx, 0x001A9A28);
    block = block ? mem_read32(ctx, block) : 0;
    if (pace_extra(ctx) && (!block || mem_read32(ctx, block) != 2)) {
        ctx->r[0] = 0;
        RETURN_TO(ctx->r[14]);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x001A98EC));
}

/* The background's four shapes (0x1C bytes each from +0x24: count +0x10, move +0x14, scale +0x18), phase +0x20: 3 eases
   them in over the lengths in 0x004FC388 (+8 of 16 bytes), 6 moves them on over 4 updates more, growing by the
   move, 7 the first one over 6, growing by half of it. */
RECOMP_OVERRIDE(0x001B81E0) {
    if (!pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x001B81E0));
    uint32_t block = ctx->r[0];
    uint16_t phase = mem_read16(ctx, block + 0x20);
    for (uint32_t i = 0; i < (phase == 3 || phase == 6 ? 4u : phase == 7 ? 1u : 0u); i++) {
        uint32_t shape = block + 0x24 + 0x1C * i;
        int32_t length = phase == 7 ? 6 : (int32_t)mem_read32(ctx, 0x004FC388 + 16 * i + 8) + (phase == 6 ? 4 : 0);
        float move = eased((int32_t)mem_read32(ctx, shape + 0x10), length);
        halfway_f(ctx, shape + 0x14, move);
        if (phase != 3)
            halfway_f(ctx, shape + 0x18, 1.0f + move * (phase == 7 ? 0.5f : 1.0f));
    }
    prologue(ctx, 9, 3, 0xC);
    ctx->r[4] = block;
    return pace_jump(ctx, 0x001B8444); /* its draw */
}

/* The eight dots that drop in and bounce as the items show (12 bytes each from +0x98: height, speed +4, landed +8,
   done +9, wait +0xA; placed by 0x004FC3D8, 24 bytes each: height +4, scale +0xC), state +0x94: 2 drops them, 4 lets
   them fall out. */
RECOMP_OVERRIDE(0x001D4A10) {
    if (!pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x001D4A10));
    uint32_t block = ctx->r[0];
    uint16_t state = mem_read16(ctx, block + 0x94);
    for (uint32_t i = 0; (state == 2 || state == 4) && i < 8; i++) {
        uint32_t dot = block + 0x98 + 12 * i, place = 0x004FC3D8 + 24 * i;
        if ((int16_t)mem_read16(ctx, dot + 0xA) > 0 || (state == 2 && mem_read8(ctx, dot + 9)))
            continue;
        float height = pace_readf(ctx, dot), speed = pace_readf(ctx, dot + 4), next;
        if (state == 4) {
            next = height + speed + 10.0f;
        } else if (!mem_read8(ctx, dot + 8)) {
            next = height + speed + 4.0f;
        } else { /* back up to its place */
            float rest = pace_readf(ctx, place + 4) - pace_readf(ctx, place + 0xC) * 44.5f;
            next = fmaxf(height - (speed - 4.0f), rest);
        }
        halfway_f(ctx, dot, (height + next) / 2.0f);
    }
    prologue(ctx, 6, 0, 0);
    ctx->r[4] = block;
    return pace_jump(ctx, 0x001D4C08); /* its draw */
}

/* Seven more pieces (24 bytes each from +0xFC: move +0x10, count +0x14, int16), state +0xF8: 2 eases them in
   over 10 updates, 4 on over 6. */
RECOMP_OVERRIDE(0x001D4C68) {
    if (!pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x001D4C68));
    uint32_t block = ctx->r[0];
    uint16_t state = mem_read16(ctx, block + 0xF8);
    for (uint32_t i = 0; (state == 2 || state == 4) && i < 7; i++) {
        uint32_t piece = block + 0xFC + 24 * i;
        halfway_f(ctx, piece + 0x10, eased((int16_t)mem_read16(ctx, piece + 0x14), state == 2 ? 10 : 6));
    }
    prologue(ctx, 8, 1, 0);
    ctx->r[4] = block;
    return pace_jump(ctx, 0x001D4D9C); /* its draw */
}

RECOMP_OVERRIDE(0x001AF1B0) {
    if (pace_extra(ctx)) {
        ctx->r[0] = 0;
        RETURN_TO(ctx->r[14]);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x001AF1B0));
}

RECOMP_OVERRIDE(0x001C37A8) {
    if (pace_extra(ctx)) {
        ctx->r[0] = 0;
        RETURN_TO(ctx->r[14]);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x001C37A8));
}

/* rslt_gauge, state +4: after a wait +0x10 it slides in (2) or out (6) over 5 updates by the count +0x2C (x +0x28,
   alpha +0x30). In 4 it fills two bars, the member's (0) and the sub-persona's (1, when +0x24 is set), 0x34 bytes
   apart: the EXP given +0x60 goes up to +8 (4 apart) and the bar +0x3C to its end +0x34 by the step +0x4C; past the
   end is a level up, which counts +0x54 down from 20 with its mark's alpha +0x64 fading 25 an update for the last 10
   while it rises (+0x58) by 1. Bits 8 and 0x10 of +0 say a bar is done, 4 that the player skips it. */
RECOMP_OVERRIDE(0x001C33F4) {
    put_back(ctx);
    if (!pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x001C33F4));
    uint32_t block = mem_read32(ctx, ctx->r[0] + 0x38), flags = mem_read32(ctx, block);
    uint8_t state = mem_read8(ctx, block + 4);
    int32_t count = (int32_t)mem_read32(ctx, block + 0x2C);
    if ((state == 2 || state == 6) && (int32_t)mem_read32(ctx, block + 0x10) <= 0 && count >= (state == 2 ? 1 : 0)) {
        /* the count has moved on since it was used */
        float shown = eased(state == 2 ? count - 1 : count, 5);
        halfway_f(ctx, block + 0x28, state == 2 ? 10.0f * shown - 10.0f : 10.0f - 10.0f * shown);
        halfway(ctx, block + 0x30, (uint32_t)(shown * 255.0f), 1);
    }
    for (uint32_t i = 0; state == 4 && !(flags & 4) && i < 2; i++) {
        uint32_t bar = block + 0x34 * i;
        if ((flags & (i ? 0x10 : 8)) || (i && !mem_read32(ctx, block + 0x24)))
            continue;
        int32_t mark = (int32_t)mem_read32(ctx, bar + 0x54);
        if (mark >= 10)
            continue;
        if (mark >= 0) {
            halfway(ctx, bar + 0x64, mem_read8(ctx, bar + 0x64) - 12u, 1);
            halfway_f(ctx, bar + 0x58, pace_readf(ctx, bar + 0x58) - 0.5f);
        } else if ((int32_t)mem_read32(ctx, bar + 0x60) < (int32_t)mem_read32(ctx, block + 8 + 4 * i)) {
            int32_t at = (int32_t)mem_read32(ctx, bar + 0x3C), end = (int32_t)mem_read32(ctx, bar + 0x34);
            int32_t next = at + (int32_t)mem_read32(ctx, bar + 0x4C) / 2;
            halfway(ctx, bar + 0x3C, (uint32_t)(next < end ? next : end), 0);
        }
    }
    prologue(ctx, 6, 2, 0);
    ctx->r[4] = block;
    return pace_jump(ctx, 0x001C3660); /* its draw, in states 2 to 6 */
}
