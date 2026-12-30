/* Things on screen the game times in updates. */
#include "pace.h"

/* Draws a marker (the block at [r1 + 0x38]) that, in states 2 to 4 (its first byte), counts updates at +0x3C and
   flips the byte at +0x28 every 16th, a blink. At 60 Hz the extra updates take one off the count first, so the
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
   frame is drawn and goes by count / length (type +8 picks the look: 1 shades, the others move a shape).
   On the updates a 30 Hz game doesn't have the count and state stay, and the fade draws half a step on: count and
   length are doubled, plus or minus one, and put back at its next run, unless the game changed them since. The
   wipes (types 4 and 5, 0x00136EF0 and 0x00134DA0) don't draw a doubled count as half a step on (it showed another
   point of the wipe, a flicker), so they stay on their step. */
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
    uint32_t type = mem_read32(ctx, block + 8);
    int32_t half = length > 0x3FFFFFFF || type == 4 || type == 5 ? 0  /* doubled below */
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

/* The labyrinth's "A Check!" prompt (task "Abtn_calc_proc", block [0x004FF928] + 0x1C): byte +0 is 2 while it pops
   in (count +4 one up an update; below 4 the scale +8 is 0x0032BCD0(count, 0, 4, 1), at 4 the state goes to 1 and
   the scale stays), 1 while up, 3 while it goes (count one down an update; below 0 it is off). Going out after A
   (byte +3 set) the scale is 2 - 0x0032BCD0(count, 0, 3, 1) (1 at a count of 3), else the pop-in's ease. Every
   update queues its draw (0x002464F4).
   At 60 it steps on the update its state starts on (the walker sets it, and A, on any update) and every second
   update after, as at 30; on the updates between, the count and state stay and the scale is set half a step on (the
   same ease at twice the count plus or minus one over twice the length), or stays when the next step writes none.
   The ease is called in the function's own frame and returns to the game's own store of the scale and its draw. */
static uint32_t prompt_block, prompt_update; /* the prompt and the update it last stepped on */
static uint8_t prompt_state, prompt_grows;   /* its state and +3 then */

RECOMP_OVERRIDE(0x001C5C7C) {
    uint32_t walker = mem_read32(ctx, 0x004FF928), prompt = walker + 0x1C, update = fade_update(ctx);
    uint8_t state = walker ? mem_read8(ctx, prompt) : 0, grows = walker ? mem_read8(ctx, prompt + 3) : 0;
    if (state != 2 && state != 3)
        TAIL_CALL(RECOMP_ORIGINAL(0x001C5C7C)); /* steps nothing */
    int32_t count = (int32_t)mem_read32(ctx, prompt + 4);
    /* a step: also on an update held at 30 (it takes two refreshes, as at 30), and a pop-in started again */
    if (!pace_sixty() || prompt != prompt_block || state != prompt_state || grows != prompt_grows ||
        update != prompt_update + 1 || (state == 2 && count == 0)) {
        prompt_block = prompt, prompt_update = update, prompt_state = state, prompt_grows = grows;
        TAIL_CALL(RECOMP_ORIGINAL(0x001C5C7C));
    }
    uint32_t at = 0, length = 8, back = 0x001C5CE0; /* vstr s0, [r4, #8], then the draw */
    if (state == 2 && count >= 1 && count <= 2) {
        at = 2 * (uint32_t)count + 1;
    } else if (state == 3 && count >= 1 && count <= 3) {
        at = 2 * (uint32_t)count - 1;
        if (grows)
            length = 6, back = 0x001C5D3C; /* s0 = 2 * s16 - s0, stored */
        else
            back = 0x001C5D9C; /* stored */
    }
    /* push {r4, r5, r6, lr}; vpush {d8}: s16, s17, r4, r5, r6, lr from sp up */
    uint32_t words[6] = {0, 0, ctx->r[4], ctx->r[5], ctx->r[6], ctx->r[14]};
    memcpy(words, &ctx->vfp[16], 8);
    ctx->r[13] -= 0x18;
    for (int i = 0; i < 6; i++)
        mem_write32(ctx, ctx->r[13] + 4u * (uint32_t)i, words[i]);
    ctx->r[4] = prompt;
    if (!at) { /* the scale as it is */
        ctx->vfp[0] = mem_read32(ctx, prompt + 8);
        return pace_jump(ctx, 0x001C5CE0);
    }
    pace_sets(ctx, 16, 1.0f);
    ctx->r[0] = at, ctx->r[1] = 0, ctx->r[2] = length, ctx->r[3] = 1;
    ctx->r[14] = back;
    return pace_jump(ctx, 0x0032BCD0);
}

/* Going after A, at a count of 3, the prompt lights up: its draw picks another way of mixing colours (0x0033CCB4 from
   0x002465D0) and the usual one again after it (from 0x002465C0). On the update after that step the count is the same,
   and this leaves both out, so it is lit for one refresh, against two at 30. Known fault: 0x0033CCB4 was taken for a
   sound that would start twice; without this override the light should last as long as at 30 (not tested). */
RECOMP_OVERRIDE(0x0033CCB4) {
    if ((ctx->r[14] == 0x002465C4 || ctx->r[14] == 0x002465D4) && fade_update(ctx) == prompt_update + 1 &&
        prompt_state == 3 && prompt_grows)
        RETURN_TO(ctx->r[14]);
    TAIL_CALL(RECOMP_ORIGINAL(0x0033CCB4));
}

/* The labyrinth's encounter gauge (task "dg_enemy_appear", block [r0 + 0x38], state byte +0, 0 off): each update it
   checks the danger level (0x0036CBD4, which sets the state to 2 or 4 when the level changes), steps its animation
   (0x0036CC6C: opening, level changes, closing and the idle bubbles, counts and eases, and a random number at the end
   of each bubble cycle, 0x00450478), then queues its draw unless 0x002DD61C says not. On the updates a 30 Hz game
   doesn't have only the draw is queued: it moves at 30 Hz steps with the timing of 30, and draws its random numbers
   on the same updates as the rest of the game, in the same order as at 30 (on its own phase they came before
   others' and every later number went elsewhere). */
RECOMP_OVERRIDE(0x00206A1C) {
    uint32_t task = ctx->r[0], gauge = mem_read32(ctx, task + 0x38);
    if (!pace_extra(ctx) || !gauge || !mem_read8(ctx, gauge))
        TAIL_CALL(RECOMP_ORIGINAL(0x00206A1C));
    const uint32_t words[] = {ctx->r[4], ctx->r[5], ctx->r[6], ctx->r[14]}; /* push {r4, r5, r6, lr} */
    ctx->r[13] -= 0x10;
    for (int i = 0; i < 4; i++)
        mem_write32(ctx, ctx->r[13] + 4u * (uint32_t)i, words[i]);
    ctx->r[4] = gauge;
    ctx->r[5] = task;
    return pace_jump(ctx, 0x00206A48); /* its draw */
}

/* The panel with the button hints (the block in r0) slides in (state +4 is 2) and out (3) by the count +8, 0 to 5 and
   back, from x -110 to -5 (+0x10; then 0), and stays 2 updates between (state 1). Run by 0x0044D1F4 on every update it
   took 4 refreshes against 8. On the updates a 30 Hz game doesn't have it only slides on half a step. */
RECOMP_OVERRIDE(0x0036D5A8) {
    if (!pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x0036D5A8));
    uint32_t panel = ctx->r[0], state = mem_read16(ctx, panel + 4), count = mem_read16(ctx, panel + 8);
    float at = (float)count + (state == 2 ? 0.5f : -0.5f);
    if ((state == 2 || state == 3) && count > 0 && count < 5)
        mem_write32(ctx, panel + 0x10, (uint32_t)(int32_t)(21.0f * at - 110.0f));
    RETURN_TO(ctx->r[14]);
}

/* The name of a labyrinth's floor (the block in r1, task "shdDungeonTitleCall"): shown while bit 0 of its flags +0 is
   set, each draw takes a step by the count +0x10 and adds one to it. It fades and slides in over 15 (x, +0x14, by 6),
   stays to 0x40, where it may be held (bit 3), then fades and slides out to 0x50, its strip moving off from 0x4B. At 60
   it went by in 64 refreshes against 126. On the updates a 30 Hz game doesn't have it is drawn half a step back from
   the count, with the slide's half put back before the next draw. */
static uint32_t name_block;
static float name_x, name_half;

RECOMP_OVERRIDE(0x003FB764) {
    uint32_t name = ctx->r[1], count = mem_read32(ctx, name + 0x10);
    if (name_block == name && pace_readf(ctx, name + 0x14) == name_half)
        pace_writef(ctx, name + 0x14, name_x);
    name_block = 0;
    if (!pace_extra(ctx) || pace_menu || !(mem_read32(ctx, name) & 1))
        TAIL_CALL(RECOMP_ORIGINAL(0x003FB764));
    if (!count)
        RETURN_TO(ctx->r[14]);
    if (count < 15 || (count > 0x40 && count < 0x50)) {
        name_block = name;
        name_x = pace_readf(ctx, name + 0x14);
        name_half = name_x + 3.0f;
        pace_writef(ctx, name + 0x14, name_half);
    }
    float at = (float)count - 0.5f, text = at / 15.0f, art = (at - 7.0f) / 7.0f, strip = 0.0f;
    if (count > 0x40) {
        at -= 65.0f;
        text = 1.0f - at / 15.0f;
        art = 1.0f - at / 7.0f;
        strip = at > 10.0f ? (at - 10.0f) * 8.0f : 0.0f;
    }
    pace_prologue(ctx, 6, 3, 0x10);
    ctx->r[4] = name;
    pace_sets(ctx, 2, strip);
    pace_sets(ctx, 16, text < 0.0f ? 0.0f : text < 1.0f ? text : 1.0f);
    pace_sets(ctx, 17, art < 0.0f ? 0.0f : art < 1.0f ? art : 1.0f);
    pace_sets(ctx, 18, 0.0f);
    pace_sets(ctx, 19, 1.0f);
    return pace_jump(ctx, 0x003FB8B0); /* the draw, past the step */
}
