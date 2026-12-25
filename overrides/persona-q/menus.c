/* The menus at 60 Hz: the town menu, party screens, shops, the save screen, the menu X opens in a labyrinth, the party
   page R opens in a battle, the start screens (logos, title, a new game's questions), and the results screen while a
   persona's window is up on it (a level up, a new skill).

   Each of these screens is a task that moves a state on once an update and queues draws (0x00338840 puts a node on a
   layer: function +8, its block +0x10), and the draws, run by drawTask at the end of the update, count their moves in
   their block and ease by the count (0x002F66FC, 0x0032BCD0). So on the updates a 30 Hz game doesn't have:
   - their tasks sit out, and what they queued on the update before is queued again in the same order;
   - the draws start from their blocks as they were before they ran on that update, so they draw the same step again,
     but an ease gets half a count more (or less, for a count going down);
   - the blocks are put back once they have run.
   This goes for every task but the game's own (is_core), so for screens not listed here too. frame.c says when
   (pace_menu). */
#include <math.h>
#include "pace.h"

int pace_menu;

#define TASKS 0x0058A368 /* the task list: first task +0x18, the one running +0x2C */
#define NODE_POOL 0x00541A60

static uint32_t update_count(Context *ctx) { return mem_read32(ctx, mem_read32(ctx, 0x005271C0) + 4); }

static int menu_extra(Context *ctx) { return pace_menu && pace_extra(ctx); }

/* the game's own tasks, the events' (events.c), the labyrinths' (most paced in walk.c, ui.c, effects.c) and a battle's
   (battle.c) but for its party page, which run every update */
static int is_core(Context *ctx, uint32_t task) {
    static const char *const names[] = {
        "drawTaskClear", "mainDraw",      "effect_epl", "touch debug", "applet",    "fadeCalc", "fclBank",
        "fontMan",       "CalcMsgMng",    "itfBacklogDraw", "itfMsgEffect", "bustup", "MsgAssist", "gsManager",
        "map_main",      "drawTask",      "sequence observer", "player model proc", "ItemPoint Draw", "Abtn_calc_proc",
        "fldSkillIconProc", "dg_enemy_appear",
    };
    char name[19];
    for (int i = 0; i < 18; i++)
        name[i] = (char)mem_read8(ctx, task + (uint32_t)i);
    name[18] = 0;
    if (!strncmp(name, "dungeon ", 8) || !strncmp(name, "Dg", 2)) /* a labyrinth's, behind its menu */
        return 1;
    if (!strncmp(name, "BATTLE", 6) || !strncmp(name, "BTL_", 4)) /* behind the party page */
        return strncmp(name, "BTL_RESULT", 10) != 0;
    if (!strncmp(name, "btl", 3))
        return strcmp(name, "btlPartyInfo") != 0;
    if (!strncmp(name, "evt", 3))
        return strncmp(name, "evtFieldR", 9) != 0; /* evtFieldResourceLoad loads a step an update */
    for (unsigned i = 0; i < sizeof names / sizeof names[0]; i++)
        if (!strcmp(name, names[i]))
            return 1;
    return 0;
}

/* what the tasks queued on the last update they ran on */
static struct queued {
    uint32_t task, layer, node, words[5]; /* the node's words +8 to +0x18, read as the draws start */
} queue[128];
static unsigned queued_count, queued_next; /* queued_next: the first not queued again yet */
static uint32_t queued_update, drawn_update; /* the update they ran on; the last whose draws are known */

/* a new node, as 0x00119ED0 takes one from the pool: element size +0, count +4, bytes of used bits +8, alignment
   +0xC, blocks of them from +0x10 (next +0, used bits +8). All are free again on the next update. */
static uint32_t new_node(Context *ctx) {
    uint32_t pool = mem_read32(ctx, NODE_POOL), bytes = mem_read32(ctx, pool + 8), align = mem_read32(ctx, pool + 0xC);
    uint32_t count = mem_read32(ctx, pool + 4), block = mem_read32(ctx, pool + 0x10);
    for (int n = 0; block && block != pool + 0x10 && n < 64; n++, block = mem_read32(ctx, block)) {
        for (uint32_t i = 0; i < count && i < 0x10000; i++) {
            uint8_t used = mem_read8(ctx, block + 8 + i / 8), bit = (uint8_t)(0x80 >> (i % 8));
            if (used & bit)
                continue;
            mem_write8(ctx, block + 8 + i / 8, used | bit);
            return ((block + bytes + 7 + align) & ~(align - 1)) + i * mem_read32(ctx, pool);
        }
    }
    return 0;
}

/* a word that points into the heap or the linear memory (not the code: a count above a flag, in halves, reads like
   it) */
static int points(uint32_t word) {
    return !(word & 3) && ((word >= 0x08000000 && word < 0x10000000) || (word >= 0x14000000 && word < 0x1C000000));
}

/* The heap keeps a header before each block, which starts with the size of both, and a pointer to it right before the
   block (0x00115F78 reads it; 0x0033CD58 fills what it frees with 0xE5). 0 for what is no block. */
static uint32_t block_size(Context *ctx, uint32_t block) {
    uint32_t header = points(block) ? mem_read32(ctx, block - 4) : 0;
    if (!points(header) || header >= block || block - header > 0x80)
        return 0;
    uint32_t size = mem_read32(ctx, header);
    return size > block - header ? size - (block - header) : 0;
}

static int is_freed(Context *ctx, uint32_t block) { return points(block) && mem_read32(ctx, block - 4) == 0xE5E5E5E5; }

/* queues again what was queued up to and with task's (all of it for 0): also what a task queued that has ended since,
   which a 30 Hz game shows for this refresh too */
static void queue_again(Context *ctx, uint32_t task) {
    unsigned end = task ? queued_next : queued_count;
    for (unsigned i = queued_next; i < queued_count; i++)
        if (queue[i].task == task)
            end = i + 1;
    for (; queued_next < end; queued_next++) {
        const struct queued *q = &queue[queued_next];
        uint32_t node = is_freed(ctx, q->words[2]) ? 0 : new_node(ctx);
        if (!node)
            continue;
        mem_write32(ctx, node, 0);
        mem_write32(ctx, node + 4, 0);
        for (uint32_t w = 0; w < 5; w++)
            mem_write32(ctx, node + 8 + 4 * w, q->words[w]);
        uint32_t last = mem_read32(ctx, q->layer + 4);
        mem_write32(ctx, last ? last : q->layer, node);
        mem_write32(ctx, q->layer + 4, node);
    }
}

/* runs a task (r0) for the task list; gives back 1 if it goes on */
RECOMP_OVERRIDE(0x001034AC) {
    uint32_t task = ctx->r[0], update = update_count(ctx);
    if (menu_extra(ctx) && drawn_update + 1 == update && !is_core(ctx, task)) {
        queue_again(ctx, task);
        ctx->r[0] = 1;
        RETURN_TO(ctx->r[14]);
    }
    if (!menu_extra(ctx) && queued_update != update)
        queued_update = update, queued_count = queued_next = 0;
    TAIL_CALL(RECOMP_ORIGINAL(0x001034AC));
}

/* puts a node (r1), or a list of them up to [r1 + 4], on a layer (r0). An override can run twice for one call (the code
   it goes on with may stop for the scheduler before its first instruction), so a node is taken once. */
RECOMP_OVERRIDE(0x00338840) {
    uint32_t task = mem_read32(ctx, TASKS + 0x2C);
    uint32_t node = ctx->r[1], last = mem_read32(ctx, node + 4);
    int taken = !pace_menu || !pace_on || queued_update != update_count(ctx) || !task || is_core(ctx, task);
    for (unsigned i = 0; !taken && i < queued_count; i++)
        taken = queue[i].node == node;
    if (!taken) {
        for (; node && queued_count < sizeof queue / sizeof queue[0]; node = mem_read32(ctx, node)) {
            queue[queued_count++] = (struct queued){task, ctx->r[0], node, {0}};
            if (!last || node == last)
                break;
        }
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x00338840));
}

/* what the draws of the last update may write: as it was before them, and as they left it */
#define KEPT_WORDS 0x20000
static uint32_t before[KEPT_WORDS], after[KEPT_WORDS], kept_words;
static struct {
    uint32_t block, size, on_heap;
} kept[128];
static unsigned kept_count;
static uint32_t put_back; /* the update whose draws run again from before, 0 for none */

static void keep(Context *ctx, uint32_t block, uint32_t size, int on_heap) {
    size &= ~3u;
    for (unsigned k = 0; k < kept_count; k++)
        if (kept[k].block == block)
            return;
    if (!size || size / 4 > KEPT_WORDS - kept_words || kept_count == sizeof kept / sizeof kept[0])
        return;
    kept[kept_count].block = block;
    kept[kept_count].size = size;
    kept[kept_count++].on_heap = on_heap;
    for (uint32_t w = 0; w < size / 4; w++)
        before[kept_words++] = mem_read32(ctx, block + 4 * w);
}

/* a block made by 0x002F5948 and its entries by 0x002F5924, in a pool of their own (0 for block_size): the save list
   (task mcUI), whose draw counts in its block and in each entry (flags +0, counts +0x6C and +0x70), and the title
   (task titleDraw), whose draws count its logo, its picture and its choices in as they come and go. [[[block]] + 4]
   is the first link, a link's next is at +8 and its node at +0xC, which points to its link (+0) and entry (+4). */
static void keep_list(Context *ctx, uint32_t block, uint32_t size, uint32_t entry) {
    keep(ctx, block, size, 0);
    uint32_t link = mem_read32(ctx, mem_read32(ctx, mem_read32(ctx, block)) + 4);
    for (int i = 0; link && i < 100; i++) {
        uint32_t node = mem_read32(ctx, link + 0xC);
        if (!node)
            break;
        keep(ctx, mem_read32(ctx, node + 4), entry, 0);
        link = mem_read32(ctx, mem_read32(ctx, node) + 8);
    }
}

/* the menus' tasks' own blocks: a draw may be given none and work on its task's (0x001AC530, the labyrinth menu's), or
   draw another task's (cmpMiscPlayerPanelDraw, the party member shown beside a list, which queues nothing itself) */
static void keep_tasks(Context *ctx) {
    uint32_t task = mem_read32(ctx, TASKS + 0x18);
    for (int count = 0; task && count < 1024; count++, task = mem_read32(ctx, task + 0x3C)) {
        uint32_t block = mem_read32(ctx, task + 0x38);
        if (!is_core(ctx, task))
            keep(ctx, block, block_size(ctx, block), 1);
    }
}

/* writes to, unless a pointer is there or goes there: what a draw loaded or made since stays */
static void put(Context *ctx, uint32_t address, uint32_t to) {
    uint32_t word = mem_read32(ctx, address);
    if (word != to && !points(word) && !points(to))
        mem_write32(ctx, address, to);
}

static int is_gone(Context *ctx, unsigned k) {
    return kept[k].on_heap && (is_freed(ctx, kept[k].block) || (block_size(ctx, kept[k].block) & ~3u) != kept[k].size);
}

/* the kept blocks as they were before the last update's draws */
static void go_back(Context *ctx) {
    for (unsigned k = 0, at = 0; k < kept_count; at += kept[k++].size / 4) {
        if (is_gone(ctx, k))
            kept[k].block = 0;
        for (uint32_t w = 0; kept[k].block && w < kept[k].size / 4; w++) {
            after[at + w] = mem_read32(ctx, kept[k].block + 4 * w);
            put(ctx, kept[k].block + 4 * w, before[at + w]);
        }
    }
    put_back = update_count(ctx);
}

/* the eases asked for while the last update's draws ran: from where, the count, and how it had changed since the
   update before that */
static struct ease {
    uint32_t from;
    float count, step;
} eases[2][1024];
static unsigned eases_count[2], eases_next, last_eases;
static int drawing;

/* the sounds the last update's draws started */
static struct sound {
    uint32_t bank, cue;
} sounds[32];
static unsigned sounds_count;

static const struct ease *next_ease(const struct ease *list, unsigned count, uint32_t from) {
    for (unsigned i = eases_next; i < count; i++)
        if (list[i].from == from) {
            eases_next = i + 1;
            return &list[i];
        }
    return NULL;
}

/* drawTask: runs the layers. Twice for one call changes nothing more (see 0x00338840). */
RECOMP_OVERRIDE(0x0010CC10) {
    uint32_t update = update_count(ctx);
    if (!pace_menu)
        drawn_update = UINT32_MAX; /* the count may have started over by the time menus run again */
    if (!pace_menu || !pace_sixty() || drawn_update == update || put_back == update)
        TAIL_CALL(RECOMP_ORIGINAL(0x0010CC10));
    eases_next = 0;
    if (pace_extra(ctx)) {
        if (drawn_update + 1 == update) {
            drawing = 1;
            queue_again(ctx, 0);
            go_back(ctx);
        }
        TAIL_CALL(RECOMP_ORIGINAL(0x0010CC10));
    }
    drawing = 1;
    if (drawn_update + 2 != update)
        eases_count[last_eases] = 0; /* from the last time menus ran */
    drawn_update = update;
    last_eases ^= 1;
    eases_count[last_eases] = 0;
    kept_count = kept_words = sounds_count = 0;
    for (unsigned i = 0; i < queued_count; i++) {
        for (uint32_t w = 0; w < 5; w++)
            queue[i].words[w] = mem_read32(ctx, queue[i].node + 8 + 4 * w);
        uint32_t block = queue[i].words[2];
        if (block == queue[i].task) /* a few draws are given their task */
            block = mem_read32(ctx, block + 0x38);
        uint32_t draw = queue[i].words[0];
        if (draw == 0x001D2DF4)
            keep_list(ctx, block, 0x34, 0x74); /* the save list */
        else if (draw == 0x003EB160 || draw == 0x001E6D94 || draw == 0x0021F158)
            keep_list(ctx, block, 0x44, 0x14); /* the title */
        else if (!is_freed(ctx, block))
            keep(ctx, block, block_size(ctx, block), 1);
    }
    keep_tasks(ctx);
    TAIL_CALL(RECOMP_ORIGINAL(0x0010CC10));
}

void pace_menu_end(Context *ctx) {
    drawing = 0;
    /* on another update a save state was loaded since; the count itself starts over from 0 with each sequence (the
       title, a game) */
    for (unsigned k = 0, at = 0; put_back && put_back == update_count(ctx) && k < kept_count; at += kept[k++].size / 4)
        for (uint32_t w = 0; kept[k].block && !is_gone(ctx, k) && w < kept[k].size / 4; w++)
            put(ctx, kept[k].block + 4 * w, after[at + w]);
    put_back = 0;
}

/* Starts a sound (r0 the bank, r1 the cue; gives back 0, or -1 if it can't). Some draws do at a set count of theirs, so
   drawn again from before they would a second time: that one is skipped. */
RECOMP_OVERRIDE(0x0031A6E0) {
    unsigned i = 0;
    while (i < sounds_count && (sounds[i].bank != ctx->r[0] || sounds[i].cue != ctx->r[1]))
        i++;
    if (drawing && !pace_extra(ctx) && i == sounds_count && i < sizeof sounds / sizeof sounds[0])
        sounds[sounds_count++] = (struct sound){ctx->r[0], ctx->r[1]};
    if (drawing && pace_extra(ctx) && i < sounds_count) {
        ctx->r[0] = 0;
        RETURN_TO(ctx->r[14]);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x0031A6E0));
}

/* the count to ease by: for the same count again on an extra update, half a step further */
float pace_menu_count(Context *ctx, float count) {
    if (!drawing)
        return count;
    uint32_t from = ctx->r[14];
    if (pace_extra(ctx)) {
        const struct ease *last = next_ease(eases[last_eases], eases_count[last_eases], from);
        return last && last->count == count ? count + last->step / 2.0f : count;
    }
    if (eases_count[last_eases] < sizeof eases[0] / sizeof eases[0][0]) {
        const struct ease *last = next_ease(eases[last_eases ^ 1], eases_count[last_eases ^ 1], from);
        float step = last ? count - last->count : count == 0.0f; /* not eased before: a move that starts */
        eases[last_eases][eases_count[last_eases]++] =
            (struct ease){from, count, step == 1.0f || step == -1.0f ? step : 0.0f};
    }
    return count;
}

/* s0 the count, s1 and s2 the start and the length, r0 the kind */
RECOMP_OVERRIDE(0x002F66FC) {
    pace_sets(ctx, 0, pace_menu_count(ctx, vfp_from_s(ctx->vfp[0])));
    TAIL_CALL(RECOMP_ORIGINAL(0x002F66FC));
}

/* the game's other ease by a count: r0 the count, r1 and r2 the start and the end, r3 the kind */
RECOMP_OVERRIDE(0x0028D590) {
    float count = (float)(int32_t)ctx->r[0], half = pace_menu_count(ctx, count);
    if (half != count) {
        ctx->r[0] = (uint32_t)(int32_t)(2.0f * half);
        ctx->r[1] *= 2;
        ctx->r[2] *= 2;
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x0028D590));
}

/* whether a word is in a block drawn again and as it was put back: a draw that changes it does so once, even when it
   runs twice for one call (see 0x00338840) */
static int is_put_back(Context *ctx, uint32_t address) {
    for (unsigned k = 0, at = 0; put_back && k < kept_count; at += kept[k++].size / 4)
        if (kept[k].block && address >= kept[k].block && address < kept[k].block + kept[k].size)
            return mem_read32(ctx, address) == before[at + (address - kept[k].block) / 4];
    return 0;
}

/* The party icons' moves (r0): from +0 to +8 by the count +0x18, one up a draw, of +0x1A. In a block drawn again, half
   a count more: both doubled, and put back with the block. */
RECOMP_OVERRIDE(0x003C4114) {
    uint32_t move = ctx->r[0];
    int count = (int16_t)mem_read16(ctx, move + 0x18), length = (int16_t)mem_read16(ctx, move + 0x1A);
    if (put_back && count < length && length < 0x4000 && is_put_back(ctx, move + 0x18)) {
        mem_write16(ctx, move + 0x18, (uint16_t)(count + 1 < length ? 2 * count + 2 : 2 * length - 1));
        mem_write16(ctx, move + 0x1A, (uint16_t)(2 * length));
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x003C4114));
}

/* A persona's picture (block [r0 + 0x38]) slides in from x +0x20 to +0x30 over 10 draws by a sine of the count +0x10,
   one up a draw before it is used. Drawn again, it starts from where the same count takes it half a count further;
   put back with the block. */
RECOMP_OVERRIDE(0x003C5318) {
    uint32_t block = mem_read32(ctx, ctx->r[0] + 0x38), count = put_back ? mem_read32(ctx, block + 0x10) : 10;
    if (count < 9 && is_put_back(ctx, block + 0x20)) {
        float from = pace_readf(ctx, block + 0x20), to = pace_readf(ctx, block + 0x30);
        float now = sinf(0.157079633f * (float)(count + 1)), half = sinf(0.157079633f * ((float)count + 1.5f));
        pace_writef(ctx, block + 0x20, to + (from - to) * (1.0f - half) / (1.0f - now));
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x003C5318));
}
