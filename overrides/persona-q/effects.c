/* Short moves the game starts and then counts in updates. */
#include "pace.h"

/* Moves the game starts and counts in updates: 0x002AB7E0 starts one in a free slot of a list (r0; [list] its
   slots, 0x44 bytes each, [list + 4] how many, bit 0 of +0 a slot in use): from d0 to d1 (x y pairs) and d2, with
   a duration in updates (r2, kept at +0x30) after a delay in updates (r3, +0x34). 0x003FB610 steps a list once
   an update through 0x00430310, which counts the delay down and the count +0x2C up, placing the slot by the
   fraction of the duration gone. At 60 Hz both lengths are doubled, so the move takes as long. A move keeps the
   lengths it was started with, so moves started while the game was held at 30 Hz (the labyrinth's floating cards
   as it comes back after a battle) finished twice as fast once it ran at 60 again, and moves started at 60
   crawled through a held update: when a list is first started in or stepped at another rate, its moves in flight
   are put on it (count, duration and delay doubled, or halved). A new list is first touched by a start, with no
   move in flight to put on. */
static struct move_list {
    uint32_t list, update;
    int steps;
} move_lists[8];

static void moves_at_rate(Context *ctx, uint32_t list) {
    uint32_t update = mem_read32(ctx, mem_read32(ctx, 0x005271C0) + 4);
    int steps = pace_steps();
    struct move_list *m = &move_lists[0];
    for (int i = 0; i < 8; i++) {
        if (move_lists[i].list == list) {
            m = &move_lists[i];
            break;
        }
        if (move_lists[i].update < m->update)
            m = &move_lists[i]; /* the longest untouched */
    }
    if (m->list != list)
        *m = (struct move_list){list, update, steps};
    if (m->steps != steps) {
        uint32_t slots = mem_read32(ctx, list), count = mem_read32(ctx, list + 4);
        for (uint32_t i = 0; i < count; i++) {
            uint32_t slot = slots + 0x44 * i;
            if (!(mem_read32(ctx, slot) & 1))
                continue;
            for (uint32_t at = 0x2C; at <= 0x34; at += 4) { /* count, duration, delay */
                int32_t value = (int32_t)mem_read32(ctx, slot + at);
                value = steps == 2 ? value * 2 : (value + (at != 0x2C)) / 2;
                mem_write32(ctx, slot + at, (uint32_t)value);
            }
        }
    }
    m->update = update;
    m->steps = steps;
}

RECOMP_OVERRIDE(0x002AB7E0) {
    moves_at_rate(ctx, ctx->r[0]);
    ctx->r[2] *= (uint32_t)pace_steps();
    ctx->r[3] *= (uint32_t)pace_steps();
    TAIL_CALL(RECOMP_ORIGINAL(0x002AB7E0));
}

RECOMP_OVERRIDE(0x003FB610) {
    moves_at_rate(ctx, ctx->r[0]);
    TAIL_CALL(RECOMP_ORIGINAL(0x003FB610));
}

/* Moves an effect instance (r0: the battle's hits, bursts and sparks) on a frame: places it, runs each of its parts
   (a list from +0x8C by +0xAC, by their type's update in the table 0x00589878, 64 bytes a type, at +8) and
   adds one to its frame +0x84. Callers draw it after (0x002F90D4, from 0x00395E14 and 0x001BDB34, for example). Parts
   work in whole frames, so on the updates a 30 Hz game doesn't have the effect stays on its frame and is only drawn:
   each frame shows twice, at the 30 Hz speed. */
RECOMP_OVERRIDE(0x00304568) {
    if (pace_extra(ctx))
        RETURN_TO(ctx->r[14]);
    TAIL_CALL(RECOMP_ORIGINAL(0x00304568));
}

/* An emitter (r0) that counts its updates at +0x14 and starts moves from 0x002AB7E0 when the count is a multiple
   of 12, 6 past one, a multiple of 20 or of 40 (sparks around an object). It does nothing else, so at 60 Hz it
   sits out the extra updates. */
RECOMP_OVERRIDE(0x0039F340) {
    if (pace_extra(ctx))
        RETURN_TO(ctx->r[14]);
    TAIL_CALL(RECOMP_ORIGINAL(0x0039F340));
}

/* The screen quake, run once an update from 0x001092A4 (their only caller): 0x0010E874 counts it, [0x005895A0 + 4]
   up to the length at [0x00613EA8] (0: no end), and while it lasts sets the shake on (0x00119908: byte [0x005895C0]
   to 1, strength at +4..+0xC); at the length it ends it (0x0033809C, which puts the offset back). 0x0010D624 then
   moves the camera offset by a random step (0x005895D4, handed on by 0x0012AE6C), or puts it back once the shake is
   off. Both count in updates, so on the updates a 30 Hz game doesn't have they sit out: the offset stays, and the
   quake lasts as long and moves as often as at 30 Hz. (0x001C06C8 can also set the shake on, with its own count;
   not seen running yet.) */
RECOMP_OVERRIDE(0x0010E874) {
    if (pace_extra(ctx))
        RETURN_TO(ctx->r[14]);
    TAIL_CALL(RECOMP_ORIGINAL(0x0010E874));
}

RECOMP_OVERRIDE(0x0010D624) {
    if (pace_extra(ctx))
        RETURN_TO(ctx->r[14]);
    TAIL_CALL(RECOMP_ORIGINAL(0x0010D624));
}

/* Short screen effects (a text box wiping away, flashes) are jobs on drawTask's layer lists: 0x002CD528 makes one
   (r0 the size of its data, r1 its function), and every update drawTask (0x0010CC10, through 0x00118B50 and
   0x0012B4F8) runs it with 0x0011AA48, which calls the function on the job's data ([job + 8], function [job + 0xC])
   and drops it once that gives back nonzero. Each function counts a step in its data and draws by it, ending after
   a few steps, so at 60 they ran twice as fast (a box wiped away in 3 refreshes against 6). On the updates a 30 Hz
   game doesn't have the job runs again from its data as it was before the 30 Hz update's call, drawing the same
   step. A job made on such an update draws its first step then, and its data is put back for the 30 Hz update
   after, which draws that step again. */
static uint32_t job_size(uint32_t function) {
    /* all of them: the step count and a draw by it, nothing else */
    switch (function) {
    case 0x00434C74: return 4;    /* a box wiping away: draws step [data], then counts it to 5 */
    case 0x003B577C: return 4;    /* fades out over 3 (0x002CD56C) */
    case 0x00424B44: return 8;    /* a system message box closing: draws step [data], then counts it to 5 */
    case 0x00444B08:              /* counts +4 to 14, draws by it (0x0028D61C) */
    case 0x00447C08: return 0x10; /* the same */
    case 0x003E67A4:              /* a speaker's box closing: counts +0x10, draws by it (0x002C168C, 0x002C1698) */
    case 0x003CD338: return 0x14; /* the same (0x002C168C, 0x002C15B0); both end at 3, telling the box (0x0041A7A0) */
    case 0x003CD0EC: return 0x18; /* in battles: counts +0x14 to 3, white quads by it (0x0032EFE4, 0x002C39F4) */
    case 0x00424ED8: return 0x20; /* a choice taken: counts +0x14 to 14, draws by it (0x0028D61C) */
    case 0x00448E50:              /* a press on a system message: counts +0x28 to 5, draws by it (0x004467BC) */
    case 0x00449EF0: return 0x2C; /* counts +0x28 to 5, then draws by it (0x00448EEC) */
    case 0x004395EC: return 0x98; /* a press on a message: counts +0x94 to 5, a sprite by it (0x0037D12C) */
    }
    return 0;
}

#define JOB_SLOTS 32
static struct job {
    uint32_t job, function, before_at, after_at; /* after_at: the extra update whose leftovers are in after */
    uint32_t before[0x98 / 4], after[0x98 / 4];
} jobs[JOB_SLOTS];

RECOMP_OVERRIDE(0x0011AA48) {
    uint32_t job = ctx->r[1], data = mem_read32(ctx, job + 8), function = mem_read32(ctx, job + 0xC);
    uint32_t size = job_size(function), update = mem_read32(ctx, mem_read32(ctx, 0x005271C0) + 4);
    if (!pace_sixty() || !size || !data)
        TAIL_CALL(RECOMP_ORIGINAL(0x0011AA48));
    struct job *slot = NULL, *free = &jobs[0];
    for (int i = 0; i < JOB_SLOTS; i++) {
        if (jobs[i].job == job && jobs[i].function == function)
            slot = &jobs[i];
        if (jobs[i].before_at < free->before_at)
            free = &jobs[i]; /* the oldest */
    }
    if (!pace_extra(ctx)) {
        if (!slot)
            *(slot = free) = (struct job){job, function, 0, 0, {0}, {0}};
        if (slot->after_at && slot->after_at == slot->before_at && slot->after_at + 1 == update)
            for (uint32_t w = 0; w < size / 4; w++)
                mem_write32(ctx, data + 4 * w, slot->after[w]);
        for (uint32_t w = 0; w < size / 4; w++)
            slot->before[w] = mem_read32(ctx, data + 4 * w);
        slot->before_at = update;
        slot->after_at = 0;
    } else {
        if (!slot)
            *(slot = free) = (struct job){job, function, 0, 0, {0}, {0}};
        int again = slot->before_at + 1 == update;
        for (uint32_t w = 0; w < size / 4; w++) {
            slot->after[w] = mem_read32(ctx, data + 4 * w);
            if (again)
                mem_write32(ctx, data + 4 * w, slot->before[w]);
        }
        if (!again)
            slot->before_at = update; /* made on this update (or not seen on the last): put back on the next */
        slot->after_at = update;
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x0011AA48));
}
