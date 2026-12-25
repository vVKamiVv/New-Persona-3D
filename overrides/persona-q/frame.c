/* How many vblanks a frame of the game takes, and the scenes held at 30 Hz.

   The game ends each update in 0x001025D8: it waits for a vblank, then for more until the vblanks since the last
   update (+0xC64 in the graphics block at [0x00589250], counted by the vblank callback 0x00109A1C) reach +0xC68,
   set once at start (1: two vblanks an update, 30 Hz). At 0 that is an update a refresh.

   Zakuro's 60 FPS enhancement asks for that by a 1 in OPTION, the last word of the game's memory after its variables
   (they end at 0x0065B7A8), which nothing in the game uses. It is read at the end of each update, so 60 FPS can be
   turned on and off as the game runs.

   Battles and scene changes count waits, motions, camera moves and their menus in updates all through their tasks,
   and those tasks also draw, so they can't sit out updates. Until each of those is paced, they keep two refreshes an
   update, and the other overrides act as at 30 Hz meanwhile (pace_hold). Walking and turning in a labyrinth, doors
   and stairs (walk.c), story events (events.c), the start screens and menus (menus.c), and battles (battle.c) with the
   swirl before them (swirl.c) and their results screen (results.c) update every refresh. */
#include <stdlib.h>
#include "pace.h"

#define OPTION 0x0065BFFC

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

int pace_event;

/* the task list (0x00102208 runs it each update): first at [0x0058A368 + 0x18], next at +0x3C, name at +0 */
static int held_scene(Context *ctx, int hold_battles) {
    uint32_t task = mem_read32(ctx, 0x0058A368 + 0x18);
    int held = 0, battle = 0, results = 0, swirl = 0, window = 0, door = through_door(ctx), event = 0,
        manager = 0, town = 0, maze = 0, menu = 0, start = 0;
    for (int count = 0; task && count < 1024; count++, task = mem_read32(ctx, task + 0x3C)) {
        char name[19];
        for (int i = 0; i < 18; i++)
            name[i] = (char)mem_read8(ctx, task + i);
        name[18] = 0;
        /* held: leaving a labyrinth (dungeon_exit); with PQ_HOLD=1 a battle too, from the swirl (shdEncountFade) on
           (BATTLE_MAIN_PROC, BTL_SCRIPT_EVENT, btl player motion, ...). Held but in a story event (evtMain, evtField,
           evtScene, evtKeyWindow, ...): the scene changes (gsManager, there from a battle's or event's start to its end
           and while a place loads, never while the party walks) */
        battle |= !strncmp(name, "BATTLE", 6);
        results |= !strncmp(name, "BTL_RESULT", 10);
        event |= !strncmp(name, "evt", 3);
        town |= !strncmp(name, "fcl", 3) && strcmp(name, "fclBank");
        maze |= !strcmp(name, "player model proc");
        /* the menu X opens in a labyrinth (cmp_main, cmp_BG, ...) and a few more; the party page R opens in a battle,
           from which A opens a member's (cmp_simple_status) */
        menu |= !strncmp(name, "cmp_", 4) || !strcmp(name, "btlPartyInfo");
        /* the box about the SD card at the very start, then from the logos through the title and a new game's
           questions, the disclaimer after them, and the names asked for in the opening */
        start |= !strcmp(name, "initDataRead") || !strcmp(name, "logoDrawProc") || !strcmp(name, "GameSequenceProc") ||
                 !strcmp(name, "fiction") || !strcmp(name, "nameEntryHero");
        swirl |= !strncmp(name, "shdEnc", 6);
        window |= !strncmp(name, "shdPersona", 10);
        if (!strncmp(name, "shdEnc", 6) || !strncmp(name, "BATTLE", 6) || !strncmp(name, "BTL_", 4) ||
            !strncmp(name, "btl", 3) || !strcmp(name, "dungeon_exit"))
            held = 1;
        manager |= !strcmp(name, "gsManager");
        if (!door && ((!strcmp(name, "player model proc") && party_busy(ctx, task)) ||
                      (!strcmp(name, "dungeon main") && walker_in_door(ctx, task))))
            held = 1;
    }
    menu &= !results && !swirl;
    pace_event = event || results || town || menu || start || swirl;
    /* a story event runs at 60 (events.c) wherever it is, with its scene manager. The town's screens
       (fclFestival, fclParty, fcl_shop, ...; fclBank is always there) do too (menus.c), but for the moment the
       labyrinth just left is still there */
    held |= (manager || (town && maze)) && !event;
    pace_menu = (town && !maze) || menu || start || (results && window);
    /* a battle runs at 60 from the encounter swirl on (swirl.c), whatever scene changes run around it. Its results
       screen (BTL_RESULT_PROCESS, after BATTLE_MAIN_PROC ends) is paced in results.c, but while the persona windows are
       there (made after every battle for a moment, and shown while shdPersonaLvUpSeq runs a persona's level up or new
       skill; they count in their draws too) all of it is paced in menus.c */
    return held && (hold_battles || !(battle || results || swirl));
}

RECOMP_OVERRIDE(0x001025D8) {
    pace_on = mem_read32(ctx, OPTION) == 1;
    if (pace_on) {
        /* testing: PQ_HOLD=0 holds nothing, PQ_HOLD=1 holds battles too ("battle", the default, doesn't) */
        static int holds = -1;
        if (holds < 0) {
            const char *value = getenv("PQ_HOLD");
            holds = !value || !*value || !strcmp(value, "battle") ? 2 : !strcmp(value, "0") ? 0 : 1;
        }
        int held = held_scene(ctx, holds == 1) && holds; /* run even unheld: it sets pace_event, pace_menu */
        pace_hold(held);
    }
    /* written at 30 too: a state saved at 60 can be loaded with 60 FPS off */
    mem_write32(ctx, mem_read32(ctx, 0x00589250) + 0xC68, pace_sixty() ? 0 : 1);
    TAIL_CALL(RECOMP_ORIGINAL(0x001025D8));
}

/* A task that ends is unlinked, then freed some updates later: once an update, after the tasks run, 0x0010234C counts
   down +0x2E of each ended task (set when the task is made, 2 or more) and frees it at 0. Others wait for that
   free (0x0031E1D0 finds a task until then: an event waits for its script's task to be gone before its characters
   leave, the labyrinth's walker for the event's before it takes the pad again, and each step after counts from
   there). At 60 it counts at the end of the extra updates only: a task that ends on a 30 Hz update is freed just
   before the 30 Hz update it is freed by at 30 (the 2nd after it for a count of 2), so every task, whichever
   updates it runs on, first finds it gone on that update. */
RECOMP_OVERRIDE(0x0010234C) {
    pace_menu_end(ctx); /* before a block the menus' draws used is freed */
    if (pace_sixty() && !pace_extra(ctx))
        RETURN_TO(ctx->r[14]);
    TAIL_CALL(RECOMP_ORIGINAL(0x0010234C));
}

/* The sound update (0x00102DC4 runs it once an update, before the tasks) steps each music and voice slot (256, 0x58
   bytes each from 0x005E35B0): its fade counts +0x2C up to +0x28, and the music dims (+0x30) by the count +0x38 over
   10 updates, before a voice line may start (0x002441C4 puts the line off, +0x4C, and it is tried again here), and
   comes back after it. At 60 all of these took half as long, and a line started and ended up to 12 refreshes early: a
   battle waits for its last one. It runs on the 30 Hz updates only. */
RECOMP_OVERRIDE(0x00104038) {
    if (pace_extra(ctx))
        RETURN_TO(ctx->r[14]);
    TAIL_CALL(RECOMP_ORIGINAL(0x00104038));
}

/* Waits counted in updates between one part of the game and the next: 5 or 10 before the next sequence (the logos, the
   title, ...) starts (task "sequence observer", 0x0010A7E0), and 6 before a labyrinth is made (task "dungeon
   create", 0x0044E540). They sit out the updates a 30 Hz game doesn't have. */
RECOMP_OVERRIDE(0x0010A7E0) {
    if (pace_extra(ctx))
        return sit_out(ctx);
    TAIL_CALL(RECOMP_ORIGINAL(0x0010A7E0));
}

RECOMP_OVERRIDE(0x0044E540) {
    if (pace_extra(ctx))
        return sit_out(ctx);
    TAIL_CALL(RECOMP_ORIGINAL(0x0044E540));
}

/* The file thread (0x0010CC80) takes every file being loaded a step further, sleeps 30 ms, then waits for the signal
   the game gives once an update, after its wait for the screen: at 30 a step at the start of every update. At 60 the
   signal had always come by the time it woke, so it stepped every 30 ms, 11% more often and drifting, and loads (and
   what waits for them, as a speech bubble does for its characters' pictures) ended a 30 Hz update early or late. The
   signal is given before the 30 Hz updates only (the count still is the extra update's then). 0x0033AAA4 gives it too,
   while the game stands still for a file: left alone. */
RECOMP_OVERRIDE(0x001089F0) {
    if (ctx->r[14] == 0x0010264C && pace_sixty() && !pace_extra(ctx))
        RETURN_TO(ctx->r[14]);
    TAIL_CALL(RECOMP_ORIGINAL(0x001089F0));
}
