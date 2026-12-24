/* shared by the 60 Hz overrides of Persona Q2 */
#ifndef PACE_H
#define PACE_H
#include <math.h>
#include <string.h>
#include "overrides.h"

/* With 60 FPS on, an extra update runs between every two of the game's own, a refresh each (frame.c). An own update
   does all it does at 30 Hz. An extra one runs no game logic: the party, the camera and the labyrinth move half an
   update on, the last update's draws run again, and everything is put back, so the game's own updates find it all as
   they would at 30 Hz. (But for a decoration coming into view: its motion runs only in view, and can start an update
   sooner as an extra one sees it first.)
   What it keeps for that stands past the game's variables (they end at 0x007164DC, their page at 0x00717000), where
   nothing in the game reads or writes, so a saved state has it too: */
#define SHOWN 0x00716500    /* what pace_show wrote over: address, was, shown (SHOWN_MOST of them) */
#define LOOK_WAS 0x00716FC8 /* three words, see 0x002AE324 in labyrinth.c */
#define SITTING 0x00716FD4  /* SITTING_MOST bits, see 0x002CD2BC in labyrinth.c */
#define SHOWN_COUNT 0x00716FF4
#define SHOWN_MOST ((LOOK_WAS - SHOWN) / 12)
#define SITTING_MOST ((SHOWN_COUNT - SITTING) * 8)
#define PHASE 0x00716FF8 /* which update this is: */
#define EXTRA 1 /* an extra update */
/* set as this update did something that mustn't be done again: an override can be entered twice for one call, when the
   host takes over just before the original's first instruction */
#define TASKS_SET 2
#define WAITED 4
#define PARTS_SET 8
#define OBJECTS_SET 16
#define WINDOWS_SET 32
#define LOOK_SET 64

/* no list of the game's is near this long (32 tasks, 15 map parts): ends the loop over one a damaged saved state links
   to itself */
#define LIST_MAX 1024

static inline int pace_extra(Context *ctx) { return (mem_read32(ctx, PHASE) & EXTRA) != 0; }

/* the first time in this update that mark is asked for */
static inline int pace_first(Context *ctx, uint32_t mark) {
    uint32_t phase = mem_read32(ctx, PHASE);
    mem_write32(ctx, PHASE, phase | mark);
    return !(phase & mark);
}

/* the walker: the party in a labyrinth */
#define WALKER 0x00567278

/* moves the walker half an update on for an extra update (walk.c) */
void walk_half(Context *ctx);

/* writes a word for the rest of this extra update only: put_back undoes them all at its end (frame.c) */
void pace_show(Context *ctx, uint32_t address, uint32_t value);

/* takes one off a count the game is about to add one to */
static inline void pace_hold(Context *ctx, uint32_t address) {
    mem_write32(ctx, address, mem_read32(ctx, address) - 1);
}

static inline float pace_readf(Context *ctx, uint32_t address) {
    uint32_t bits = mem_read32(ctx, address);
    float value;
    memcpy(&value, &bits, 4);
    return value;
}

static inline void pace_showf(Context *ctx, uint32_t address, float value) {
    uint32_t bits;
    memcpy(&bits, &value, 4);
    pace_show(ctx, address, bits);
}

/* sets VFP register s(n) */
static inline void pace_sets(Context *ctx, int n, float value) { memcpy(&ctx->vfp[n], &value, 4); }

/* leaves the function out, giving back 0 */
static inline uint32_t sit_out(Context *ctx) {
    ctx->r[0] = 0;
    RETURN_TO(ctx->r[14]);
}

/* the whole override of a function left out of the extra updates */
#define ONLY_OWN(address) \
    do { \
        if (pace_extra(ctx)) \
            return sit_out(ctx); \
        TAIL_CALL(RECOMP_ORIGINAL(address)); \
    } while (0)

/* an angle in degrees brought into (-180, 180] */
static inline float pace_wrapped(float angle) {
    angle = fmodf(angle, 360.0f);
    return angle > 180.0f ? angle - 360.0f : angle <= -180.0f ? angle + 360.0f : angle;
}

/* the angle step of steps along the shorter way from from to to, in [0, 360), as 0x00341A00 does for whole steps */
static inline float pace_eased(int steps, float step, float from, float to) {
    if (steps <= 0 || step >= (float)steps)
        return to;
    if (step <= 0.0f)
        return from;
    float start = pace_wrapped(from), angle = start + pace_wrapped(to - start) * (step / (float)steps);
    if (angle < 0.0f)
        angle += 360.0f;
    return angle >= 360.0f ? angle - 360.0f : angle;
}

#endif
