/* How many vblanks a frame of the game takes, and the scenes held at 30 Hz.

   The game ends each update in 0x001025D8: it waits for a vblank, then for more until the vblanks since the last
   update (+0xC64 in the graphics block at [0x00589250], counted by the vblank callback 0x00109A1C) reach +0xC68,
   set once at start (1: two vblanks an update, 30 Hz). With vblanks doubled (ZAKURO_DOUBLE_VBLANK) that is an
   update a refresh.

   Battles, story events and scene changes count waits, motions, camera moves and their menus in updates
   all through their tasks, and those tasks also draw, so they can't sit out updates. Until each of those is paced,
   they keep two refreshes an update: the interval is doubled while one runs, and the other overrides act as at
   30 Hz meanwhile (pace_hold). Walking and turning in a labyrinth update every refresh. */
#include <stdlib.h>
#include "pace.h"

/* the party in the labyrinth (0x001B7B8C, the state halfword at [+0x38] of its task): 4 while the player walks and
   turns, others for doors and the like (paced in walk.c), held otherwise */
static int party_busy(Context *ctx, uint32_t task) {
    uint32_t party = mem_read32(ctx, task + 0x38);
    return party && mem_read16(ctx, party) != 4;
}

/* the walker (0x001D78B4, at [[+0x38]] of the dungeon's task, state byte +2) is in state 0x2B through a door and
   for some updates after the party's state is back to 4 */
static int walker_in_door(Context *ctx, uint32_t task) {
    uint32_t dungeon = mem_read32(ctx, task + 0x38);
    uint32_t walker = dungeon ? mem_read32(ctx, dungeon) : 0;
    return walker && mem_read8(ctx, walker + 2) == 0x2B;
}

/* the walker's mode (byte +4 of [0x004FF928]) is 7 through a door or down stairs: paced in walk.c, so not held */
static int through_door(Context *ctx) {
    uint32_t walker = mem_read32(ctx, 0x004FF928);
    return walker && mem_read8(ctx, walker + 4) == 7;
}

/* the task list (0x00102208 runs it each update): first at [0x0058A368 + 0x18], next at +0x3C, name at +0 */
static int held_scene(Context *ctx, int hold_battles) {
    uint32_t task = mem_read32(ctx, 0x0058A368 + 0x18);
    int held = 0, battle = 0, swirl = 0, door = through_door(ctx);
    for (int count = 0; task && count < 1024; count++, task = mem_read32(ctx, task + 0x3C)) {
        char name[19];
        for (int i = 0; i < 18; i++)
            name[i] = (char)mem_read8(ctx, task + i);
        name[18] = 0;
        /* the encounter swirl (shdEncountFade), then BATTLE_MAIN_PROC, BTL_SCRIPT_EVENT, btl player motion, ...
           and the results (BTL_RESULT_PROCESS); story events (evtMain, evtField, evtScene, evtKeyWindow, ...);
           leaving a labyrinth (dungeon_exit) and the scene changes after it (gsManager, there from a battle's
           or event's start to its end and while a place loads, never while the party walks) */
        battle |= !strncmp(name, "BATTLE", 6);
        swirl |= !strncmp(name, "shdEnc", 6);
        if (!strncmp(name, "shdEnc", 6) || !strncmp(name, "BATTLE", 6) || !strncmp(name, "BTL_", 4) ||
            !strncmp(name, "btl", 3) || !strncmp(name, "evt", 3) || !strcmp(name, "dungeon_exit") ||
            !strcmp(name, "gsManager"))
            held = 1;
        if (!door && ((!strcmp(name, "player model proc") && party_busy(ctx, task)) ||
                      (!strcmp(name, "dungeon main") && walker_in_door(ctx, task))))
            held = 1;
    }
    /* testing: a battle runs at 60 once the encounter swirl is over, whatever scene changes run around it */
    return hold_battles || swirl || !battle ? held : 0;
}

RECOMP_OVERRIDE(0x001025D8) {
    if (pace_doubled()) {
        static uint32_t interval = UINT32_MAX; /* the game's own +0xC68, read before we change it */
        uint32_t graphics = mem_read32(ctx, 0x00589250);
        if (interval == UINT32_MAX)
            interval = mem_read32(ctx, graphics + 0xC68);
        /* testing: PQ_HOLD=0 holds nothing, PQ_HOLD=battle holds all but battles, to measure what still runs fast */
        static int holds = -1;
        if (holds < 0) {
            const char *value = getenv("PQ_HOLD");
            holds = !value ? 1 : !strcmp(value, "0") ? 0 : !strcmp(value, "battle") ? 2 : 1;
        }
        int held = holds && held_scene(ctx, holds == 1);
        pace_hold(held);
        mem_write32(ctx, graphics + 0xC68, held ? interval * 2 + 1 : interval);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x001025D8));
}
