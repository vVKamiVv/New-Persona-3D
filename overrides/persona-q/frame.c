/* How many vblanks a frame of the game takes, and battles at 30 Hz.

   The game ends each update in 0x001025D8: it waits for a vblank, then for more until the vblanks since the last
   update (+0xC64 in the graphics block at [0x00589250], counted by the vblank callback 0x00109A1C) reach +0xC68,
   set once at start (1: two vblanks an update, 30 Hz). With vblanks doubled (ZAKURO_DOUBLE_VBLANK) that is an
   update a refresh.

   Battles count waits, motions, camera moves and their menus in updates all through their tasks, and their tasks
   also draw the menus, so they can't sit out updates. Until each of those is paced, battles keep two refreshes an
   update: the interval is doubled while a battle task runs, and the other overrides act as at 30 Hz meanwhile. */
#include "pace.h"

/* the task list (0x00102208 runs it each update): first at [0x0058A368 + 0x18], next at +0x3C, name at +0 */
static int in_battle(Context *ctx) {
    uint32_t task = mem_read32(ctx, 0x0058A368 + 0x18);
    for (int count = 0; task && count < 1024; count++, task = mem_read32(ctx, task + 0x3C)) {
        char name[7];
        for (int i = 0; i < 6; i++)
            name[i] = (char)mem_read8(ctx, task + i);
        name[6] = 0;
        /* the encounter swirl (shdEncountFade), then BATTLE_MAIN_PROC, BTL_SCRIPT_EVENT, btl player motion, ...
           and the results (BTL_RESULT_PROCESS) */
        if (!strncmp(name, "shdEnc", 6) || !strncmp(name, "BATTLE", 6) || !strncmp(name, "BTL_", 4) ||
            !strncmp(name, "btl", 3))
            return 1;
    }
    return 0;
}

RECOMP_OVERRIDE(0x001025D8) {
    if (pace_doubled()) {
        static uint32_t interval = UINT32_MAX; /* the game's own +0xC68, read before we change it */
        uint32_t graphics = mem_read32(ctx, 0x00589250);
        if (interval == UINT32_MAX)
            interval = mem_read32(ctx, graphics + 0xC68);
        int battle = in_battle(ctx);
        pace_hold(battle);
        mem_write32(ctx, graphics + 0xC68, battle ? interval * 2 + 1 : interval);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x001025D8));
}
