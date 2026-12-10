/* Short moves the game starts and then counts in updates. */
#include "pace.h"

/* Starts a move in a free slot of a list: from d0 to d1 (x y pairs) and d2, with a duration in updates (r2) after
   a delay in updates (r3). 0x00430310 then counts the delay down and the duration up, placing the slot by the
   fraction of the duration gone. At 60 Hz both counts are doubled, so the move takes as long. */
RECOMP_OVERRIDE(0x002AB7E0) {
    ctx->r[2] *= (uint32_t)pace_steps();
    ctx->r[3] *= (uint32_t)pace_steps();
    TAIL_CALL(RECOMP_ORIGINAL(0x002AB7E0));
}

/* Moves an effect instance (r0: the battle's hits, bursts and sparks) on a frame: places it, runs each of its parts
   (a list from +0x8C by +0xAC, by their type's update in the table 0x00589878, e.g. 0x003E0534 for particles) and
   adds one to its frame +0x84. Callers draw it after (0x002F90D4, from 0x00395E14 and 0x0030C570). Parts work in
   whole frames, so on the updates a 30 Hz game doesn't have the effect stays on its frame and is only drawn: each
   frame shows twice, at the 30 Hz speed. */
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
