/* Battle command timelines at 60 Hz.

   0x001E6A04 runs one battle object's timeline (the object in r1) once an update, unless the object is held (+0x46
   set, or bit 3 of +0x47 clear). It adds one to the frame count +0x4C and, by the state at +0x45:
   0  waits for its start packets (0x00348B14, given the frame count before the add),
   1  counts +0x48 (int16) down to 0, then calls the start callback +0x84,
   2  calls the update callback +0x88 every update and counts its frames at +0x50 until it says done,
   3  waits for its end packets,
   4  counts +0x4A down to 0, then ends.
   Bit 2 of +0x47 sends it to 0x002EA150 instead.

   The update callbacks count their own time in updates too (0x003D49C8 counts +0x10 down, 0x0020AA18 +4), and
   they only order the action: motions (timer.c) and effects (effects.c) are paced elsewhere. So on the updates a
   30 Hz game doesn't have, a running timeline is left out, returning +0x98 as a held one does.

   Callbacks that also draw every update would flicker then (extra_update below). Their timelines run on those
   updates with the counts held: +0x4C and +0x50 are put one back before the original adds its one. */
#include <math.h>
#include "pace.h"

/* The battle's camera moves (task "BossCameraSetup", 0x002095C4, its block at the task's +0x38): the count +4
   goes 0 to 14, one an update; each update copies 13 floats of the camera from a source into +0xC, eases the first
   six (eye and target) from -> to with 0x002DAE24 mode 1, from + (to - from) * sin(pi / 28 * count), sets the
   camera from +0xC (0x002E8D50) and adds one to the count; at 14 the task ends, and the battle's phase 9
   (0x0042A9A8) waits for that before the first action. The state +8 picks from and to, in the camera block
   [0x004FA228] + 0x148:
   0  from +0xDC to +0x74 (copied from +0xDC)
   1, 2  from +0x74 to +0xDC (copied from +0x74)
   3  from +0x178 to +0x74 (copied from +0x178)
   4  from the task's own +0x40 to +0xDC (copied from +0x74)
   others set the camera from +0xC as it is.

   At 60 Hz the updates a 30 Hz game has run as they are. The ones it doesn't have set the camera halfway: the
   values at count - 0.5 (the count is one ahead by then), and leave the count alone, so the move ends on the
   30 Hz update. They run the function's own tail from 0x002099BC (copy to the stack, set the camera, return 0)
   after its prologue's pushes, so nothing of ours runs after a guest call. */
RECOMP_OVERRIDE(0x002095C4) {
    if (!pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x002095C4));
    uint32_t move = mem_read32(ctx, ctx->r[0] + 0x38);
    int32_t count = (int32_t)mem_read32(ctx, move + 4);
    int8_t state = (int8_t)mem_read8(ctx, move + 8);
    uint32_t camera = mem_read32(ctx, 0x004FA228) + 0x148;
    if (count <= 0) {
        /* started on this update: a 30 Hz game starts it on the next one */
        ctx->r[0] = 0;
        RETURN_TO(ctx->r[14]);
    }
    if (count <= 14 && state >= 0 && state <= 4) {
        static const uint16_t copied[5] = {0xDC, 0x74, 0x74, 0x178, 0x74};
        static const uint16_t from[5] = {0xDC, 0x74, 0x74, 0x178, 0};
        static const uint16_t to[5] = {0x74, 0xDC, 0xDC, 0x74, 0xDC};
        uint32_t source = state == 4 ? move + 0x40 : camera + from[state];
        for (int i = 0; i < 13; i++)
            mem_write32(ctx, move + 0xC + 4 * i, mem_read32(ctx, camera + copied[state] + 4 * i));
        float angle = 3.14159265f / 28.0f * ((float)count - 0.5f);
        float step = sinf(angle);
        for (int i = 0; i < 6; i++) {
            float start = pace_readf(ctx, source + 4 * i), end = pace_readf(ctx, camera + to[state] + 4 * i);
            float moved = (end - start) * step;
            pace_writef(ctx, move + 0xC + 4 * i, start + moved);
        }
    }
    /* push {r4, r5, lr}; sub sp, sp, #0x24 */
    ctx->r[13] -= 12;
    mem_write32(ctx, ctx->r[13], ctx->r[4]);
    mem_write32(ctx, ctx->r[13] + 4, ctx->r[5]);
    mem_write32(ctx, ctx->r[13] + 8, ctx->r[14]);
    ctx->r[13] -= 0x24;
    ctx->r[4] = move;
    ctx->r[5] = camera;
    ctx->r[0] = ctx->r[13];
    ctx->r[1] = move + 0x1C;
    ctx->r[2] = 0x24;
    return pace_jump(ctx, 0x002099BC);
}

/* the game's update count (the word at +4 in the block 0x005271C0 points to) */
static uint32_t update_count(Context *ctx) { return mem_read32(ctx, mem_read32(ctx, 0x005271C0) + 4); }

/* Values a callback moved on an update a 30 Hz game doesn't have, put back on the next update: the extra update
   draws its in-between, the next one goes on from where the 30 Hz game is. */
static struct kept {
    uint32_t block, update, values[4];
} kept[32];

/* the block's slot for this update, else a free one; NULL when all are taken (the callback then sits out) */
static struct kept *keep(uint32_t block, uint32_t update) {
    struct kept *free = NULL;
    for (unsigned i = 0; i < sizeof kept / sizeof kept[0]; i++) {
        if (kept[i].block == block && kept[i].update == update)
            return &kept[i];
        if (!free && (!kept[i].block || kept[i].update != update))
            free = &kept[i];
    }
    if (free) {
        free->block = block;
        free->update = update;
    }
    return free;
}

static void put_back(Context *ctx, uint32_t block, uint32_t callback, uint32_t update) {
    for (unsigned i = 0; i < sizeof kept / sizeof kept[0]; i++) {
        struct kept *slot = &kept[i];
        if (!slot->block || slot->block != block || slot->update + 1 != update)
            continue;
        slot->block = 0;
        if (callback == 0x003D4200u) {
            mem_write32(ctx, block + 0x20, slot->values[0]);
        } else if (callback == 0x00436B48u) {
            mem_write16(ctx, block, (uint16_t)slot->values[0]);
            mem_write32(ctx, block + 0x24, slot->values[1]);
            mem_write16(ctx, block + 0x2E, (uint16_t)slot->values[2]);
            mem_write16(ctx, block + 0x18, (uint16_t)slot->values[3]);
        }
    }
}

/* Callbacks that draw every update (the draw is queued from the callback, so left out it would flicker). On an
   update a 30 Hz game doesn't have each is set up to draw the in-between and keep its counts; 0 leaves it out
   (it draws nothing on that update at 30 Hz either). Known left: 0x0025EB08, 0x0034D86C, 0x003F02A4 and 0x00429990
   draw too, but are left out like those that don't, so what they draw may flicker (not seen running).
   0x003D4200  the enemies' marker while a target is picked: brightness pulses by an angle +0x20, 12 degrees an
               update (states +0x1C 0-3). The extra update moves it 6. Known left: with bits 0x40/0x100/0x200/0x400
               of +0x18 it also pulses sub-icons (0x00382D9C, 0x0029B964, 0x003EAE54) every update.
   0x00436B48  a damage number: waits +0x44 updates, then state +0: 0 starts it (a sound), 1, 2 counts +0x18 to
               +0x1A, 3 fades out by an angle +0x2E (12 degrees an update, 19 when [[0x004FA228] + 0x4FC] is 1 or
               2), 4 ends. While +4 bit 1 is set it bobs by an angle +0x24, 90 / (+0x1A + +0x1C) whole degrees an
               update (2 or 3). The extra update moves both by half (whole degrees) and holds the count.
   0x0020AA18  a sprite animation: waits +4 updates, then shows frame +2 + 1 each update until +6 (bit 0 of
               +0x24 ends it). Frames are pictures, so the extra update shows the same frame. */
static int extra_update(Context *ctx, uint32_t callback, uint32_t block, uint32_t update) {
    switch (callback) {
    case 0x003D4200u: {
        int16_t state = (int16_t)mem_read16(ctx, block + 0x1C);
        if (state >= 0 && state <= 3) {
            struct kept *slot = keep(block, update);
            if (!slot)
                return 0;
            uint32_t angle = mem_read32(ctx, block + 0x20);
            slot->values[0] = angle;
            mem_write32(ctx, block + 0x20, angle - 6);
        }
        return 1;
    }
    case 0x00436B48u: {
        int16_t state = (int16_t)mem_read16(ctx, block);
        if (state <= 0 || state >= 4 || (int16_t)mem_read16(ctx, block + 0x44) > 0)
            return 0;
        int16_t mode = (int16_t)mem_read16(ctx, mem_read32(ctx, 0x004FA228) + 0x4FC);
        int fast = mode == 1 || mode == 2;
        int bob = fast ? 3 : 2, fade = fast ? 19 : 12;
        struct kept *slot = keep(block, update);
        if (!slot)
            return 0;
        slot->values[0] = mem_read16(ctx, block);
        slot->values[3] = mem_read16(ctx, block + 0x18);
        slot->values[1] = mem_read32(ctx, block + 0x24);
        slot->values[2] = mem_read16(ctx, block + 0x2E);
        if (mem_read16(ctx, block + 4) & 2)
            mem_write32(ctx, block + 0x24, slot->values[1] - (uint32_t)(bob - bob / 2));
        if (state <= 2)
            mem_write16(ctx, block + 0x18, mem_read16(ctx, block + 0x18) - 1);
        else
            mem_write16(ctx, block + 0x2E, (uint16_t)(slot->values[2] - (fade - fade / 2)));
        return 1;
    }
    case 0x0020AA18u:
        if ((mem_read32(ctx, block + 0x24) & 1) || (int16_t)mem_read16(ctx, block + 4) >= 1)
            return 0;
        mem_write16(ctx, block + 2, mem_read16(ctx, block + 2) - 1);
        return 1;
    }
    return 0;
}

RECOMP_OVERRIDE(0x001E6A04) {
    uint32_t object = ctx->r[1];
    uint8_t flags = mem_read8(ctx, object + 0x47);
    int running = mem_read8(ctx, object + 0x46) == 0 && (flags & 0x0C) == 0x08;
    uint32_t callback = mem_read8(ctx, object + 0x45) == 2 ? mem_read32(ctx, object + 0x88) : 0;
    uint32_t block = mem_read32(ctx, object + 0x94), update = update_count(ctx);
    if (!pace_extra(ctx)) {
        put_back(ctx, block, callback, update);
    } else if (running) {
        if (!extra_update(ctx, callback, block, update)) {
            ctx->r[0] = mem_read32(ctx, object + 0x98);
            RETURN_TO(ctx->r[14]);
        }
        mem_write32(ctx, object + 0x4C, mem_read32(ctx, object + 0x4C) - 1);
        /* the original adds one to +0x50 after the callback when it isn't done yet */
        if ((int32_t)mem_read32(ctx, object + 0x50) > 0)
            mem_write32(ctx, object + 0x50, mem_read32(ctx, object + 0x50) - 1);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x001E6A04));
}

/* 0x002FFB54 runs a script (context in r0) for an update: it calls each instruction's handler (table 0x005414F8)
   until one says the script is over (0, gives back 2) or waits (2: adds one to the instruction's frames +0xF0 and
   the script's +0xEC, gives back 1). Waits count updates or test things paced elsewhere, and a wait that ends on
   an update a 30 Hz game doesn't have would start what follows early (a battle ran 9 refreshes early by its end,
   3 with this), so on those updates the script sits out and says it waits. Battles, story events and labyrinths all
   run their scripts through it. In a battle or an event the buttons are read on the same updates (0x001037B8 below). A
   labyrinth's script outside an event that tested a press itself would miss one made on the others (not checked). */
RECOMP_OVERRIDE(0x002FFB54) {
    if (pace_extra(ctx)) {
        ctx->r[0] = 1;
        RETURN_TO(ctx->r[14]);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x002FFB54));
}

/* 0x001B3240 fades battle models (from the battle's task 0x001A5D6C, after the state machine and the timelines):
   a list from [[0x004FA228] + 0x80] by +0x1C, each with flags +0 (0x100 fade out, 0x80 fade in, 0x40 off), a
   step +2 taken from or added to the colour's alpha +4 (top byte) each update, an age +8, and a model +0xC it gives
   the colour to (0x001BDB34, which also draws the model's effects through 0x002F90D4; 0x001BD874 plays them). Command
   timelines wait for these (0x003F1010 ends when its item's alpha is 0), so they must step at the 30 Hz pace,
   but the list must run every update or those effects flicker. On the updates a 30 Hz game doesn't have, each
   fading item moves half its step (when even that would finish it, its fade flags are off for that update and it
   stays), and on the next update its flags, step, alpha and age are put back before anything reads them (at the
   start of the state machine, which the battle's task runs first), so the fade goes on from where the 30 Hz game
   is. Only items still on the list are written. Known left: the age +8 of items that aren't fading counts every
   update (no reader seen). */
static struct fade {
    uint32_t item, update, colour, age;
    uint16_t flags;
    uint8_t step;
} fades[32];

static void put_back_fades(Context *ctx, uint32_t battle, uint32_t update) {
    for (unsigned i = 0; i < sizeof fades / sizeof fades[0]; i++) {
        struct fade *fade = &fades[i];
        if (!fade->item)
            continue;
        uint32_t on = battle ? mem_read32(ctx, battle + 0x80) : 0;
        for (unsigned seen = 0; on && on != fade->item && seen < 256; seen++)
            on = mem_read32(ctx, on + 0x1C);
        if (on == fade->item && fade->update + 1 == update) {
            mem_write16(ctx, fade->item, fade->flags);
            mem_write8(ctx, fade->item + 2, fade->step);
            mem_write32(ctx, fade->item + 4, fade->colour);
            mem_write32(ctx, fade->item + 8, fade->age);
        }
        fade->item = 0;
    }
}

RECOMP_OVERRIDE(0x001B3240) {
    uint32_t battle = mem_read32(ctx, 0x004FA228), update = update_count(ctx);
    if (!pace_extra(ctx))
        put_back_fades(ctx, battle, update);  // done already by the state machine when it ran this update
    if (!battle || !pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x001B3240));
    unsigned kept = 0;
    for (uint32_t item = mem_read32(ctx, battle + 0x80), seen = 0; item && seen < 256 && kept < 32;
         item = mem_read32(ctx, item + 0x1C), seen++) {
        uint16_t flags = mem_read16(ctx, item);
        if ((flags & 0x40) || !(flags & 0x180))
            continue;
        uint8_t step = mem_read8(ctx, item + 2), alpha = (uint8_t)(mem_read32(ctx, item + 4) >> 24);
        unsigned left = (flags & 0x100) ? alpha : 255u - alpha;
        fades[kept++] = (struct fade){item, update, mem_read32(ctx, item + 4), mem_read32(ctx, item + 8), flags, step};
        if (left > step / 2u)
            mem_write8(ctx, item + 2, step / 2);
        else
            mem_write16(ctx, item, flags & ~0x180u);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x001B3240));
}

/* 0x00247288 is the battle's main state machine (BATTLE_MAIN_PROC): each update it sets [0x004FA228] + 0x4FC to 1,
   runs the gauges (0x00432238, counted in updates), then the phase +0x134 of its block: the handler (table
   0x004F8FD8, function at +4) returns 1 when the phase is over, and the next one +0x136 starts (0x002D4FD0, which
   runs the action's script at once); it gives back 1 when the battle is over (phase 0x1D), and adds one to +0x2F4.
   The block is [0x004FA228]. Phases wait on things counted in updates (phase 10 is over in its first, the opening
   ones on the opening camera and messages), so on the updates a 30 Hz game doesn't have the state machine sits out
   and every phase moves on at a 30 Hz moment. The buttons are only read on those moments in a battle (0x001037B8
   below), so the command menu (phase 8) misses no press. Fades from the extra update are put back here, before
   the timelines read them. */
RECOMP_OVERRIDE(0x00247288) {
    uint32_t battle = mem_read32(ctx, 0x004FA228);
    if (pace_extra(ctx)) {
        ctx->r[0] = 0;
        RETURN_TO(ctx->r[14]);
    }
    put_back_fades(ctx, battle, update_count(ctx));
    TAIL_CALL(RECOMP_ORIGINAL(0x00247288));
}

/* 0x001037B8 reads the buttons once an update (pad 0 at 0x006146A0): held +0x28, newly pressed +0x24 (held now and not
   at the last read, kept at +0x38), the same with key repeat +0x2C (repeat counts +0x160 by update), released +0x30.
   In a battle ([0x004FA228] set) or with pace_event set (a story event, a menu, ...), on the updates a 30 Hz
   game doesn't have it sits out and leaves no press, repeat or release: a button pressed then shows as pressed at the
   next read, as on a 30 Hz game, so menus that move at the 30 Hz moments miss nothing and repeat at the 30 Hz pace. */
RECOMP_OVERRIDE(0x001037B8) {
    if (pace_extra(ctx) && (mem_read32(ctx, 0x004FA228) || pace_event)) {
        mem_write32(ctx, 0x006146A0 + 0x24, 0);
        mem_write32(ctx, 0x006146A0 + 0x2C, 0);
        mem_write32(ctx, 0x006146A0 + 0x30, 0);
        RETURN_TO(ctx->r[14]);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x001037B8));
}

/* 0x00103DFC reads the touch screen once an update (0x00614AD0): touching +4, down +0x10 and the last read's down
   +0x11 (a release is +0x11 without +0x10), a new touch or its repeat +0x12 (the first read of a touch, then again
   once +0x14, its count of reads, passes +0x18 and every +0x1C after). In a battle or with pace_event set it
   sits out the updates a 30 Hz game doesn't have, as the buttons do, and leaves no new touch or release: a tap begun
   or ended then is seen at the next read, so the bottom screen's buttons in an event, which take touches on 30 Hz
   updates only, miss none (at 60 a tap there was lost whenever it began on an extra update). */
RECOMP_OVERRIDE(0x00103DFC) {
    if (pace_extra(ctx) && (mem_read32(ctx, 0x004FA228) || pace_event)) {
        mem_write8(ctx, 0x00614AD0 + 0x12, 0);
        mem_write8(ctx, 0x00614AD0 + 0x11, mem_read8(ctx, 0x00614AD0 + 0x10));
        ctx->r[0] = 1;
        RETURN_TO(ctx->r[14]);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x00103DFC));
}

/* 0x003D4C94 draws a party member's panel in battle (r0 the panel; from its draw callback 0x00412F2C, queued once an
   update by BTL_CALC_PANEL 0x003529E4). With a BOOST banner on (byte +0x10 of the character's slot: 21 slots of 20
   bytes from [0x004FE4F0] + 0xD0, by character id, started by 0x003F28D8) the draw also moves it a step: the count
   +0 (int16) goes up one; while the count was under 5 its alpha +4 (byte) rises 0x33 and its scale +8 is 1; once
   the new count is over 17 the alpha falls 0x1E, the scale grows 0.1 and the float at +0xC 11; at 25 the banner
   ends. On the updates a 30 Hz game doesn't have, every slot with a banner on is set up before the first panel is
   drawn: the count goes one back (the draw then takes the step of count - 1 and none ends), that step is taken off
   and half the step a 30 Hz game takes next is put on. At the next panel draw (the next update, or later when the
   panels were hidden meanwhile) the slot is put back first, if it still holds what that left. */
static struct boost {
    uint32_t scale, offset;
    int16_t count;
    uint8_t alpha, written, drawn, saved;
} boosts[21];
static uint32_t boost_update = UINT32_MAX;

RECOMP_OVERRIDE(0x003D4C94) {
    uint32_t panels = mem_read32(ctx, 0x004FE4F0), update = update_count(ctx);
    if (panels && boost_update != update) {
        boost_update = update;
        int extra = pace_extra(ctx);
        for (unsigned i = 0; i < sizeof boosts / sizeof boosts[0]; i++) {
            uint32_t slot = panels + 0xD0 + 20 * i;
            struct boost *boost = &boosts[i];
            int16_t count = (int16_t)mem_read16(ctx, slot);
            if (boost->saved) {
                /* as the extra update left it, drawn or not: not started over or moved since */
                uint8_t now = mem_read8(ctx, slot + 4);
                if (mem_read8(ctx, slot + 0x10) && ((count == boost->count && now == boost->drawn) ||
                                                    (count == boost->count - 1 && now == boost->written))) {
                    mem_write16(ctx, slot, (uint16_t)boost->count);
                    mem_write8(ctx, slot + 4, boost->alpha);
                    mem_write32(ctx, slot + 8, boost->scale);
                    mem_write32(ctx, slot + 0xC, boost->offset);
                    count = boost->count;
                }
                boost->saved = 0;
            }
            if (!extra)
                continue;
            if (!mem_read8(ctx, slot + 0x10) || count < 0 || count > 24)
                continue;
            uint8_t alpha = mem_read8(ctx, slot + 4);
            float scale = pace_readf(ctx, slot + 8), offset = pace_readf(ctx, slot + 0xC);
            *boost = (struct boost){mem_read32(ctx, slot + 8), mem_read32(ctx, slot + 0xC), count, alpha, 0, 0, 1};
            if (count <= 5)  // the draw's fade-in step (count - 1 under 5), taken off
                alpha = (uint8_t)(alpha - 0x33);
            if (count < 5)   // half of the 30 Hz step
                alpha = (uint8_t)(alpha + 0x33 / 2);
            if (count > 17) {  // the draw's fade-out step (new count over 17), taken off
                alpha = (uint8_t)(alpha + 0x1E);
                scale -= 0.1f;
                offset -= 11.0f;
            }
            if (count >= 17) {  // half of the 30 Hz step (its new count c + 1 over 17)
                alpha = (uint8_t)(alpha - 0x1E / 2);
                scale += 0.05f;
                offset += 5.5f;
            }
            boost->written = alpha;
            boost->drawn = (uint8_t)(alpha + (count <= 5 ? 0x33 : 0) - (count > 17 ? 0x1E : 0));
            mem_write16(ctx, slot, (uint16_t)(count - 1));
            mem_write8(ctx, slot + 4, alpha);
            pace_writef(ctx, slot + 8, scale);
            pace_writef(ctx, slot + 0xC, offset);
        }
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x003D4C94));
}

/* 0x003529E4 (BTL_CALC_PANEL, a task per party member, block [r0 + 0x38]) eases the HP gauge to a new value: in
   state +0x11E 2 an angle +0x120 (int16) goes 7 an update to 180, the gauge shown +0x122 is pulled toward the value
   +0x114 by (cos(angle) + 1) / 2 and a blink +0x124 is that times 31; at 180, or once the gauge reaches the value,
   the gauge is set and the state and angle go to 0. On the updates a 30 Hz game doesn't have, the angle is put 4
   back so the step lands on the in-between angle (never 180; the gauge moves most of a step, as the pull is
   applied to it in place), and on the next update state, angle, gauge and blink are put back first (also when it
   ended there), so the 30 Hz steps go on unchanged. */
static struct gauge {
    uint32_t block, update;
    int16_t angle, shown, value;
    uint8_t blink;
} gauges[8];

RECOMP_OVERRIDE(0x003529E4) {
    uint32_t block = mem_read32(ctx, ctx->r[0] + 0x38), update = update_count(ctx);
    if (!block)
        TAIL_CALL(RECOMP_ORIGINAL(0x003529E4));
    int16_t state = (int16_t)mem_read16(ctx, block + 0x11E), angle = (int16_t)mem_read16(ctx, block + 0x120);
    struct gauge *free = NULL;
    for (unsigned i = 0; i < sizeof gauges / sizeof gauges[0]; i++) {
        struct gauge *gauge = &gauges[i];
        if (gauge->block == block) {
            /* the extra update left the angle as it found it plus 3: not touched since */
            int16_t value = (int16_t)mem_read16(ctx, block + 0x114), shown = (int16_t)mem_read16(ctx, block + 0x122);
            int left = state == 2 && angle == gauge->angle + 3 && shown > value;
            int ended = state == 0 && angle == 0 && shown == value;
            /* and the value not set anew meanwhile (a heal or an HP set without easing writes it and the gauge) */
            if (!pace_extra(ctx) && gauge->update + 1 == update && value == gauge->value && (left || ended)) {
                mem_write16(ctx, block + 0x11E, 2);
                mem_write16(ctx, block + 0x120, (uint16_t)gauge->angle);
                mem_write16(ctx, block + 0x122, (uint16_t)gauge->shown);
                mem_write8(ctx, block + 0x124, gauge->blink);
            }
            gauge->block = 0;
        }
        if ((!gauge->block || update - gauge->update > 1u) && !free)  // a task gone since is stale
            free = gauge;
    }
    if (pace_extra(ctx) && state == 2 && angle >= 0 && angle + 3 < 180 && free) {
        *free = (struct gauge){block, update, angle, (int16_t)mem_read16(ctx, block + 0x122),
                               (int16_t)mem_read16(ctx, block + 0x114), mem_read8(ctx, block + 0x124)};
        mem_write16(ctx, block + 0x120, (uint16_t)(angle - 4));
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x003529E4));
}

/* 0x00255318 (task "enemy target camera", block [r0 + 0x38]) swings the battle camera to the picked target: when
   the target +0x44 changes it starts over (+2 and +0x90 to 0), then eases the eye from +0x20 to +8 by the count +4
   and the point looked at from +0x2C to +0x14 by the count +2, over 8 updates (0x002DAE24), adding one to each up to 8
   (with byte +0x90 at 1 the count +4 goes back down to 0 instead), and hands the camera on (0x002E8D50), which
   keeps it. On the updates a 30 Hz game doesn't have the task sits out: the camera stays, and the swing takes its
   8 30 Hz updates. */
RECOMP_OVERRIDE(0x00255318) {
    if (pace_extra(ctx)) {
        ctx->r[0] = 0;
        RETURN_TO(ctx->r[14]);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x00255318));
}

/* 0x0024DF48 (task "BTL_SCRIPT_CAMERA", block [r0 + 0x38]) runs a list of camera moves, the opening's behind the swirl
   and others: +0 is 1 while a move runs, +4 the list's next (its data +0, its function +4). Most ease the camera from
   one place to another by the count +0xA0 of their data, one up an update, in certain states of their own (int16 +0),
   and hand it on (0x002E8D50), which keeps it. On the updates a 30 Hz game doesn't have those ease half a count
   further, with the count left where it was; all else (a move's other states, the other moves) sits out, and the camera
   stays. */
RECOMP_OVERRIDE(0x0024DF48) {
    static const struct {
        uint32_t function;
        int16_t state;
    } moves[] = {{0x00354C4C, 0}, {0x0037161C, 0}, {0x003719A4, 0}, {0x003719A4, 3}, {0x003AB2F4, 0}, {0x0026683C, 1}};
    if (!pace_extra(ctx) || pace_half_ease) /* half a count asked for already: this is a second run (see menus.c) */
        TAIL_CALL(RECOMP_ORIGINAL(0x0024DF48));
    uint32_t block = mem_read32(ctx, ctx->r[0] + 0x38), move = mem_read32(ctx, block + 4);
    for (unsigned i = 0; mem_read32(ctx, block) == 1 && move && i < sizeof moves / sizeof moves[0]; i++) {
        uint32_t data = mem_read32(ctx, move), count = mem_read32(ctx, data + 0xA0);
        if (mem_read32(ctx, move + 4) != moves[i].function || (int16_t)mem_read16(ctx, data) != moves[i].state ||
            !count)
            continue;
        mem_write32(ctx, data + 0xA0, count - 1); /* the original adds it back */
        pace_half_ease = 1;
        TAIL_CALL(RECOMP_ORIGINAL(0x0024DF48));
    }
    ctx->r[0] = 0;
    RETURN_TO(ctx->r[14]);
}

/* 0x001C8B3C (task "BTL_MENU_PROCESS", block [r0 + 0x38]) is the command menu: each update it steps its state +0x48
   (3 takes a press, 0x0038CA00, once byte +0x22 is clear and +0x4C is 1), counts +0x10 round to 0x78, which its
   items animate by (0x0024DCA8, one per item), and from state 2 queues its draw (from 0x001C8D1C). On the updates a 30 Hz
   game doesn't have only the draw is queued: the menu opens and animates in 30 Hz steps and takes a press when it
   does at 30 (stepping every update it ran a count ahead, and a press made as it opened was dropped). */
RECOMP_OVERRIDE(0x001C8B3C) {
    if (!pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x001C8B3C));
    uint32_t task = ctx->r[0];
    /* push {r4, r5, r6, r7, r8, sb, sl, lr} */
    const uint32_t words[] = {ctx->r[4], ctx->r[5], ctx->r[6], ctx->r[7], ctx->r[8], ctx->r[9], ctx->r[10], ctx->r[14]};
    ctx->r[13] -= 0x20;
    for (int i = 0; i < 8; i++)
        mem_write32(ctx, ctx->r[13] + 4u * (uint32_t)i, words[i]);
    ctx->r[6] = mem_read32(ctx, task + 0x38);
    ctx->r[7] = task;
    return pace_jump(ctx, 0x001C8D1C); /* its draw */
}

/* 0x001AB004 (task "btlList", block [r0 + 0x38]) is the list a command opens (skills, items): its state +4 sweeps
   it in (0x00302050, by the count +0x2E0), takes the picks, and from 0x001AB134 it queues its draw unless the state
   is 5. On the updates a 30 Hz game doesn't have only the draw is queued: it sweeps in over its 30 Hz updates
   (stepping every update it took 4 refreshes against 7). */
RECOMP_OVERRIDE(0x001AB004) {
    if (!pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x001AB004));
    uint32_t task = ctx->r[0];
    /* push {r4, r5, r6, r7, lr}; sub sp, sp, #0xc */
    const uint32_t words[] = {ctx->r[4], ctx->r[5], ctx->r[6], ctx->r[7], ctx->r[14]};
    ctx->r[13] -= 0x14;
    for (int i = 0; i < 5; i++)
        mem_write32(ctx, ctx->r[13] + 4u * (uint32_t)i, words[i]);
    ctx->r[13] -= 0xC;
    ctx->r[4] = mem_read32(ctx, task + 0x38);
    ctx->r[5] = task;
    return pace_jump(ctx, 0x001AB134); /* its draw */
}

/* The draw of what a hit shows by its target (the block in r1) steps the WEAK and CRITICAL stamp once a draw, by the
   state +0x3A: 0 starts it, 1 shrinks it (scale +0x40 by 0.2, alpha +0x38 by 0x2A), 2 grows it by 0.1, 3 shrinks it by
   0.1, 4 waits 6 (+0x3C), 5 is none; a flash (+0x39) fades by 0x33. At 60 the wait took 6 refreshes against 12. On
   the updates a 30 Hz game doesn't have it is drawn half a step on, in state 4, which only draws, and put back before
   the next draw. */
static struct stamp {
    uint32_t block, update, was[3], left[3]; /* +0x38 to +0x43: before the extra update's draw, and as set for it */
} stamps[16];

RECOMP_OVERRIDE(0x004455AC) {
    uint32_t block = ctx->r[1], update = update_count(ctx);
    struct stamp *stamp = NULL, *free = NULL;
    for (int i = 0; i < 16; i++) {
        if (stamps[i].block == block)
            stamp = &stamps[i];
        else if (!free && (!stamps[i].block || stamps[i].update != update))
            free = &stamps[i];
    }
    if (stamp && stamp->update != update) {
        /* the draw takes from the flash and counts in state 4; anything else is a new stamp */
        if (mem_read8(ctx, block + 0x3A) == (uint8_t)(stamp->left[0] >> 16) &&
            mem_read32(ctx, block + 0x40) == stamp->left[2])
            for (uint32_t w = 0; w < 3; w++)
                mem_write32(ctx, block + 0x38 + 4 * w, stamp->was[w]);
        stamp->block = 0;
        free = stamp;
        stamp = NULL;
    }
    uint32_t state = mem_read8(ctx, block + 0x3A);
    if (!pace_extra(ctx) || stamp || !free || state > 4 || !(mem_read16(ctx, block + 4) & 0xD00) ||
        !mem_read8(ctx, block + 0x1E)) /* as the draw itself tests for one */
        TAIL_CALL(RECOMP_ORIGINAL(0x004455AC));
    stamp = free;
    stamp->block = block;
    stamp->update = update;
    for (uint32_t w = 0; w < 3; w++)
        stamp->was[w] = mem_read32(ctx, block + 0x38 + 4 * w);
    uint32_t alpha = mem_read8(ctx, block + 0x38), flash = mem_read8(ctx, block + 0x39);
    if (state == 1)
        alpha = alpha + 0x15 < 0xFF ? alpha + 0x15 : 0xFF;
    mem_write8(ctx, block + 0x38, (uint8_t)alpha);
    mem_write8(ctx, block + 0x39, (uint8_t)(flash ? flash + 0x19 : 0)); /* the draw takes 0x33 off it */
    mem_write8(ctx, block + 0x3A, state ? 4 : 5);
    mem_write16(ctx, block + 0x3C, 0);
    static const float half[] = {0.0f, -0.1f, 0.05f, -0.05f, 0.0f};
    pace_writef(ctx, block + 0x40, pace_readf(ctx, block + 0x40) + half[state]);
    for (uint32_t w = 0; w < 3; w++)
        stamp->left[w] = mem_read32(ctx, block + 0x38 + 4 * w);
    TAIL_CALL(RECOMP_ORIGINAL(0x004455AC));
}
