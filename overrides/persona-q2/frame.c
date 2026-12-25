/* When the game updates, and what an extra update runs (pace.h). */
#include "pace.h"

/* Zakuro's 60 FPS enhancement puts a 1 here, the last word of the game's memory, which nothing in the game uses */
#define OPTION 0x00716FFC

/* The tasks: a block with the first of those waiting to start at +0, of the ended ones at +0xC and of the running ones
   at +0x18. A task has flags at +0x1C (0x20: left out), its start's delay at +0x2C and its end's at +0x2E (halfwords),
   its number of runs at +0x28, its function at +0x30 and the next task at +0x3C. */
#define TASKS 0x005D4660
#define LEFT_OUT 0x20
#define BY_US 0x80000000 /* a flag the game doesn't use: we left it out */

#define DRAW_CALC 0x002662F0 /* "DgDrawCalc": the camera and the labyrinth */
#define DRAW 0x0010E444      /* "drawTask": runs the draws the other tasks queued */

/* The functions of the tasks there while the party walks. All of them only count, load or queue draws, so they can be
   left out of an extra update. With any other task there the game keeps its 30 updates a second, as what that task's
   draws count hasn't been looked at. */
static const uint32_t WALKING[] = {
    0x0011189C /* drawTaskClear */,    0x00108A34 /* mainDraw */,         0x0010A36C /* effect_epl */,
    0x001094FC /* touch debug */,      0x001077B0 /* applet */,           0x001153AC /* fadeCalc */,
    0x0012195C /* fclBank */,          0x00111318 /* fontMan */,          0x00110944 /* CalcMsgMng */,
    0x0012259C /* itfBacklogDraw */,   0x0011300C /* itfMsgEffect */,     0x0010FBC0 /* bustup */,
    0x00109B78 /* MsgAssist */,        0x004BBA28 /* PartyPanelMgr */,    0x00364A4C /* shdSubDisplayOrder */,
    0x00227BDC /* dungeon main */,     0x002B261C /* player model proc */, 0x004B2EB8 /* ResultResProcess */,
    0x00297CEC /* dg_scr_check */,     0x00320E80 /* dungeon filter */,   0x00263AF0 /* dg env se proc */,
    DRAW_CALC,                         0x00460834 /* Abtn_calc_proc */,   0x00455438 /* DgMemoProc */,
    0x004608C8 /* DgItfProc */,        0x00460E04 /* dg_objective */,     0x00460AB8 /* dg_enemy_appear */,
    0x00455944 /* fldSkillIconProc */, 0x00107898 /* map_main */,         0x0010B714 /* sequence observer */,
    DRAW,
};

static int all_known(Context *ctx, uint32_t task) {
    for (int count = 0; task; count++, task = mem_read32(ctx, task + 0x3C)) {
        uint32_t function = mem_read32(ctx, task + 0x30);
        size_t i = 0;
        while (i < sizeof WALKING / sizeof *WALKING && WALKING[i] != function)
            i++;
        if (i == sizeof WALKING / sizeof *WALKING || count == LIST_MAX)
            return 0;
    }
    return 1;
}

/* Draws that count or that can't run twice. A text window (listed from [0x006853F4 + 0xC], next at +4, the window at
   +0xC) types and opens as it is drawn, with one of the low bits of its flags (its first word) set from opening to
   closed. A short screen effect, such as a text box wiping away (task itfMsgEffect, 0x0011300C: listed from
   [[[0x0058B8C0]] + 4]), counts a step in each draw, and is gone after its last. */
static int draws_count(Context *ctx) {
    uint32_t node = mem_read32(ctx, 0x006853F4 + 0xC);
    for (int count = 0; node; count++, node = mem_read32(ctx, node + 4))
        if (count == LIST_MAX || (mem_read32(ctx, mem_read32(ctx, node + 0xC)) & 0x3FF))
            return 1;
    return mem_read32(ctx, mem_read32(ctx, mem_read32(ctx, 0x0058B8C0)) + 4) != 0;
}

/* is the party in a labyrinth with nothing else going on: only known tasks, and the walker waiting for the player (its
   byte +1 is 1) or in a step or turn (2, the mode at +4) */
static int walking(Context *ctx) {
    uint32_t walker = mem_read32(ctx, WALKER);
    if (!walker)
        return 0;
    int moves = mem_read8(ctx, walker + 1), mode = mem_read8(ctx, walker + 4);
    return (moves == 1 || (moves == 2 && (mode == 1 || mode == 2))) && all_known(ctx, mem_read32(ctx, TASKS)) &&
           all_known(ctx, mem_read32(ctx, TASKS + 0x18)) && !draws_count(ctx);
}

/* for each task (task) of the list at [first] */
#define EACH_TASK(first) \
    for (uint32_t task = mem_read32(ctx, first), count = 0; task && count < LIST_MAX; \
         count++, task = mem_read32(ctx, task + 0x3C))

void pace_show(Context *ctx, uint32_t address, uint32_t value) {
    uint32_t count = mem_read32(ctx, SHOWN_COUNT), was = mem_read32(ctx, address), entry = SHOWN + count * 12;
    if (count >= SHOWN_MOST || value == was)
        return; /* it stays as the last update left it */
    mem_write32(ctx, entry, address);
    mem_write32(ctx, entry + 4, was);
    mem_write32(ctx, entry + 8, value);
    mem_write32(ctx, SHOWN_COUNT, count + 1);
    mem_write32(ctx, address, value);
}

/* the last one first, as a word can be there twice */
static void put_back(Context *ctx) {
    uint32_t count = mem_read32(ctx, SHOWN_COUNT);
    for (uint32_t i = count > SHOWN_MOST ? 0 : count; i-- > 0;) {
        uint32_t entry = SHOWN + i * 12, address = mem_read32(ctx, entry);
        if (mem_read32(ctx, address) == mem_read32(ctx, entry + 8))
            mem_write32(ctx, address, mem_read32(ctx, entry + 4));
    }
    mem_write32(ctx, SHOWN_COUNT, 0);
}

/* The end of an update: 0x00103450 waits for a vblank, then for more until those since the last update (+0xC5C in the
   graphics block at [0x005D35F0]) reach +0xC60, set once at start (1: two vblanks an update, 30 Hz). An extra update
   comes after each of the game's own while the party walks. It and the update before it take one vblank each, so the
   game's own updates always are two apart. */
RECOMP_OVERRIDE(0x00103450) {
    if (pace_first(ctx, WAITED)) {
        int was = pace_extra(ctx);
        if (was) {
            put_back(ctx);
            EACH_TASK(TASKS + 0x18) {
                uint32_t flags = mem_read32(ctx, task + 0x1C);
                if (flags & BY_US)
                    mem_write32(ctx, task + 0x1C, flags & ~(uint32_t)(BY_US | LEFT_OUT));
            }
        }
        int next = !was && mem_read32(ctx, OPTION) == 1 && walking(ctx);
        mem_write32(ctx, PHASE, WAITED | (next ? EXTRA : 0));
        mem_write32(ctx, mem_read32(ctx, 0x005D35F0) + 0xC60, was || next ? 0 : 1);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x00103450));
}

/* The first thing in an update: sounds (fades and dims count in updates) and files. */
RECOMP_OVERRIDE(0x00102368) {
    mem_write32(ctx, PHASE, mem_read32(ctx, PHASE) & EXTRA);
    ONLY_OWN(0x00102368);
}

/* The rest of an update around the tasks: buttons and touch, the list of touches, resources being loaded, a set of
   objects that each have a function called once an update, and the sequence manager's three calls. */
RECOMP_OVERRIDE(0x00102E08) { ONLY_OWN(0x00102E08); }
RECOMP_OVERRIDE(0x001024E8) { ONLY_OWN(0x001024E8); }
RECOMP_OVERRIDE(0x00101994) { ONLY_OWN(0x00101994); }
RECOMP_OVERRIDE(0x00102C40) { ONLY_OWN(0x00102C40); }
RECOMP_OVERRIDE(0x001017E4) { ONLY_OWN(0x001017E4); }
RECOMP_OVERRIDE(0x00101BC0) { ONLY_OWN(0x00101BC0); }
RECOMP_OVERRIDE(0x00102318) { ONLY_OWN(0x00102318); }
/* the count of updates */
RECOMP_OVERRIDE(0x00102AC4) { ONLY_OWN(0x00102AC4); }
/* eases two settings of the screen over a number of updates, before the picture is sent */
RECOMP_OVERRIDE(0x001035FC) { ONLY_OWN(0x001035FC); }

/* counts down to when a task ending or starting may go on: as it was after the loop takes one off (0 and 1 are the
   same to it) */
static void keep_delay(Context *ctx, uint32_t address) {
    uint32_t delay = mem_read16(ctx, address);
    if (delay != 0xFFFF)
        mem_write16(ctx, address, (uint16_t)((delay ? delay : 1) + 1));
}

/* Runs the tasks. In an extra update only two do: the labyrinth's, with the walker half an update on, and the draws,
   which drawTaskClear (left out) didn't clear. Nothing starts or ends. */
RECOMP_OVERRIDE(0x00102160) {
    if (pace_extra(ctx) && pace_first(ctx, TASKS_SET)) {
        mem_write32(ctx, SHOWN_COUNT, 0); /* already 0 but in a damaged saved state */
        EACH_TASK(TASKS)
            keep_delay(ctx, task + 0x2C);
        EACH_TASK(TASKS + 0xC)
            keep_delay(ctx, task + 0x2E);
        EACH_TASK(TASKS + 0x18) {
            uint32_t function = mem_read32(ctx, task + 0x30), flags = mem_read32(ctx, task + 0x1C);
            if (flags & LEFT_OUT)
                continue;
            if (function == DRAW_CALC || function == DRAW)
                pace_hold(ctx, task + 0x28);
            else
                mem_write32(ctx, task + 0x1C, flags | BY_US | LEFT_OUT);
        }
        walk_half(ctx);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x00102160));
}

/* The memory of freed tasks, counted down after the loop. */
RECOMP_OVERRIDE(0x00102F24) { ONLY_OWN(0x00102F24); }

/* Queues a draw. The last update's are all still there in an extra one. */
RECOMP_OVERRIDE(0x0016E8A8) { ONLY_OWN(0x0016E8A8); }

/* Draws the text windows and counts the times it did at +4 of their block, what blinks in them goes by. None is open in
   an extra update. */
RECOMP_OVERRIDE(0x00124B88) {
    if (pace_extra(ctx) && pace_first(ctx, WINDOWS_SET))
        pace_hold(ctx, 0x006853F4 + 4);
    TAIL_CALL(RECOMP_ORIGINAL(0x00124B88));
}

/* The file thread takes every file being loaded a step further at a signal the frame wait gives at its end. None before
   an extra update, so it steps with the game's own (PHASE is the next update's by then). */
RECOMP_OVERRIDE(0x00105E58) {
    if (ctx->r[14] == 0x00103518 && pace_extra(ctx))
        RETURN_TO(ctx->r[14]);
    TAIL_CALL(RECOMP_ORIGINAL(0x00105E58));
}
