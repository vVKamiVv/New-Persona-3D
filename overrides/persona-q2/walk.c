/* The party's steps and turns through a labyrinth. */
#include "pace.h"

/* The walker moves itself once an update while its byte +1 is 2, by the mode at +4, in sub-state 0 (+0xAA4), counted
   at +0xAA8:
   1, a step (0x0045ACFC): the position goes the same amount on each of 16 updates (6 in the short step, 3 in the
   shortest) from +0xABC to +0xAC8, the last one half of it, onto the target.
   2, a turn (0x00458E8C): the angle eases from +0xA14 to +0xA18 over 9 updates, in whole degrees.
   Half an update on is half of what the next update will move. (In the middle of a turn around, two turns in one, that
   goes from the angle of count 0 to that of count 2.) The flag 0x10000000 at +0x3E4 tells the camera it
   moved, as 0x00293244 does. */
void walk_half(Context *ctx) {
    uint32_t walker = mem_read32(ctx, WALKER);
    if (!walker || mem_read8(ctx, walker + 1) != 2 || mem_read32(ctx, walker + 0xAA4) != 0)
        return;
    int mode = mem_read8(ctx, walker + 4);
    int32_t count = (int32_t)mem_read32(ctx, walker + 0xAA8);
    if ((mode != 1 && mode != 2) || count < 1)
        return;
    if (mode == 2) {
        float from = (float)(int32_t)mem_read32(ctx, walker + 0xA14);
        float to = (float)(int32_t)mem_read32(ctx, walker + 0xA18);
        float at = (float)(int32_t)mem_read32(ctx, walker + 0xA10), next = pace_eased(9, (float)count + 1.0f, from, to);
        pace_show(ctx, walker + 0xA10, vfp_to_s32(pace_eased(2, 1.0f, at, next)));
    } else {
        for (uint32_t i = 0; i < 12; i += 4) {
            float at = pace_readf(ctx, walker + 0xAB0 + i);
            float step = (at - pace_readf(ctx, walker + 0xABC + i)) / (float)count;
            float left = pace_readf(ctx, walker + 0xAC8 + i) - at;
            if (step > 0.0f ? step > left : step < 0.0f && step < left)
                step = left;
            pace_showf(ctx, walker + 0xAB0 + i, at + step / 2.0f);
        }
    }
    pace_show(ctx, walker + 0x3E4, mem_read32(ctx, walker + 0x3E4) | 0x10000000);
}
