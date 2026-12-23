/* shared by the 60 Hz overrides */
#ifndef PACE_H
#define PACE_H
#include <string.h>
#include "overrides.h"

/* is 60 FPS asked for (frame.c reads it at the end of each update) */
extern int pace_on;

/* is the game updating at 60 Hz: asked for and not held at 30 Hz by pace_hold */
int pace_sixty(void);

/* holds the game at 30 Hz updates (on) or lets it update every refresh again (off) */
void pace_hold(int on);

/* set while a story event (a task named evt*), the swirl before a battle, a battle's party page or results screen, a
   town screen, the labyrinth's menu or a start screen (logos, title, a new game's questions) runs (frame.c): the buttons
   and the touch screen are then read on the 30 Hz updates only (battle.c) */
extern int pace_event;

/* set while the town's menus, the labyrinth's, a battle's party page, the start screens or a persona's window on the
   results screen run (frame.c): their tasks sit out the extra updates, which draw them half a step on (menus.c) */
extern int pace_menu;

/* the tasks and their draws have run (menus.c) */
void pace_menu_end(Context *ctx);

/* the count a menu's draw should ease by, given the one it asked for (menus.c) */
float pace_menu_count(Context *ctx, float count);

/* set when the next ease by the game's 0x0032BCD0 should be taken half a count on (battle.c; results.c clears it) */
extern int pace_half_ease;

/* updates per 30 Hz frame: 2 at 60 Hz, else 1 */
static inline int pace_steps(void) { return pace_sixty() ? 2 : 1; }

/* is this update one the game would not have at 30 Hz: every other one at 60 Hz, by the game's update count
   (the word at +4 in the block 0x005271C0 points to, added to once an update by 0x0010179C) */
static inline int pace_extra(Context *ctx) {
    return pace_sixty() && (mem_read32(ctx, mem_read32(ctx, 0x005271C0) + 4) & 1);
}

static inline float pace_readf(Context *ctx, uint32_t address) {
    uint32_t bits = mem_read32(ctx, address);
    float value;
    memcpy(&value, &bits, 4);
    return value;
}

static inline void pace_writef(Context *ctx, uint32_t address, float value) {
    uint32_t bits;
    memcpy(&bits, &value, 4);
    mem_write32(ctx, address, bits);
}

/* sets VFP register s(n) */
static inline void pace_sets(Context *ctx, int n, float value) { memcpy(&ctx->vfp[n], &value, 4); }

/* calls the guest code at address (ARM) as a bl from back would: what it gives back is RECOMP_STOPPED when the
   host took over, and then the guest goes on at back once the callee returns */
static inline uint32_t pace_call(Context *ctx, uint32_t address, uint32_t back) {
    ctx->r[14] = back;
    ctx->thumb = 0;
    ctx->r[15] = address;
    return recomp_call(ctx);
}

/* leaves the function out, giving back 0: a task goes on, a choice took nothing, the others' callers don't read it */
static inline uint32_t sit_out(Context *ctx) {
    ctx->r[0] = 0;
    RETURN_TO(ctx->r[14]);
}

/* a function's own prologue: push {r4 .. r<last>, lr}, vpush {d8 ..} (doubles of them), sub sp, sp, #room */
static inline void pace_prologue(Context *ctx, int last, int doubles, uint32_t room) {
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

/* goes on in the guest at address, as a jump there would (bit 0 for Thumb) */
static inline uint32_t pace_jump(Context *ctx, uint32_t address) {
    ctx->thumb = address & 1;
    ctx->r[15] = address & ~1u;
    return recomp_call(ctx);
}

/* an angle in degrees brought into (-180, 180], as 0x00345CF4 does */
static inline float pace_wrapped(float angle) {
    if (angle > 0.0f) {
        while (angle > 180.0f)
            angle -= 360.0f;
    } else {
        while (angle <= -180.0f)
            angle += 360.0f;
    }
    return angle;
}

/* the angle step of steps along the shorter way from from to to, in [0, 360), as 0x002EF174 does for whole steps */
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
