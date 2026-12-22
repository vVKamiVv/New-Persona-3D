/* shared by the 60 Hz overrides */
#ifndef PACE_H
#define PACE_H
#include <string.h>
#include "overrides.h"

/* does Zakuro signal vblanks twice a refresh (ZAKURO_DOUBLE_VBLANK) */
int pace_doubled(void);

/* is the game updating at 60 Hz: vblanks doubled and not held at 30 Hz by pace_hold */
int pace_sixty(void);

/* holds the game at 30 Hz updates (on) or lets it update every refresh again (off) */
void pace_hold(int on);

/* set while a story event (a task named evt*), a battle's results screen, a town screen or the labyrinth's menu runs
   (frame.c): the buttons and the touch screen are then read on the 30 Hz updates only (battle.c) */
extern int pace_event;

/* set while the town's menus or the labyrinth's run (frame.c): their tasks sit out the extra updates, which draw them
   half a step on (menus.c) */
extern int pace_menu;

/* the tasks and their draws have run (menus.c) */
void pace_menu_end(Context *ctx);

/* the count a menu's draw should ease by, given the one it asked for (menus.c) */
float pace_menu_count(Context *ctx, float count);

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
