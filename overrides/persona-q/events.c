/* Story events and messages at 60 Hz, with the timing they have at 30. */
#include "pace.h"

/* push the registers a function's prologue pushes (lowest register first), as push {...} does */
static void push_words(Context *ctx, const uint32_t *words, int count) {
    ctx->r[13] -= 4u * (uint32_t)count;
    for (int i = 0; i < count; i++)
        mem_write32(ctx, ctx->r[13] + 4u * (uint32_t)i, words[i]);
}

/* vpush {d8, ...}: s16 on up */
static void push_vfp(Context *ctx, int first, int count) {
    uint32_t words[8];
    for (int i = 0; i < count; i++)
        memcpy(&words[i], &ctx->vfp[first + i], 4);
    push_words(ctx, words, count);
}

/* calls the guest function at address and gives back 0 whatever it gave: it returns to 0x0010DBE8 (mov r0, #0;
   pop {r4, r5, r6, pc}), so this holds when the host takes over inside too (code after a call here is skipped then) */
static uint32_t call_then_0(Context *ctx, uint32_t address) {
    const uint32_t words[] = {ctx->r[4], ctx->r[5], ctx->r[6], ctx->r[14]};
    push_words(ctx, words, 4);
    if (pace_call(ctx, address, 0x0010DBE8) == RECOMP_STOPPED)
        return RECOMP_STOPPED;
    return pace_jump(ctx, 0x0010DBE8);
}

/* Messages (task "CalcMsgMng"): copies a flag (0x0011AA28), steps each message window (list at [0x005FDC74 + 0xC],
   next +4, window +0xC, by 0x00115E48), then queues their draw (0x00119320). A window's step lays out a message's
   text when it starts or turns a page (0x00132F34), counts how long a page is up and its auto wait, and has its
   layout (the function at [[window + 0x1B8] + 8], data [[window + 0x1B8] + 0x14] of [[window + 0x1B8] + 4] bytes)
   count its age and queue its own draw; the draw (0x00141AEC) counts down the window's waits and ages each glyph
   (+2) of its texts (at +0x14, +0x20 and +0x48: lines from +0x30, next +0x2C; glyphs from +0x20, next +0x28),
   which is how text types. All count updates. On the updates a 30 Hz game doesn't have all of it runs, so the
   windows draw, but first each window's counts, layout and texts are saved; at the next update each is put back,
   the 30 Hz game's state shown a refresh early, unless its state bits or a link changed (a message or page laid
   out meanwhile: that one then starts a refresh early). */
#define SAVED_WORDS 0x8000
#define SAVED_SPANS 2048
#define SAVED_WINDOWS 64
static struct span {
    uint32_t address, size, start;
} spans[SAVED_SPANS];
static struct group {
    int first, end; /* its spans; the first is the window (but for group 0) */
    int layout;     /* the span of its layout's data, or -1 */
} groups[SAVED_WINDOWS];
static uint32_t words[SAVED_WORDS], saved_update;
static int span_count, word_count, group_count, saved_full;

/* lists a span; 0 when the list is full */
static int add_span(struct span *list, int *count, int max, uint32_t address, uint32_t size) {
    if (!address)
        return 1;
    if (*count >= max)
        return 0;
    list[(*count)++] = (struct span){address, size, 0};
    return 1;
}

/* a text: its container, lines and glyphs, each a pool slot whose object starts 8 bytes in (0x0017CD6C), so
   0x50 bytes of a 0x58 slot (cleared by 0x0017CBF4) and 0x2C of a 0x34 one (set by 0x00180AA8) */
static int list_text(Context *ctx, uint32_t container, struct span *list, int *count, int max) {
    if (!container)
        return 1;
    if (!add_span(list, count, max, container, 0x50))
        return 0;
    uint32_t line = mem_read32(ctx, container + 0x30);
    for (int lines = 0; line && lines < 32; lines++, line = mem_read32(ctx, line + 0x2C)) {
        if (!add_span(list, count, max, line, 0x50))
            return 0;
        uint32_t glyph = mem_read32(ctx, line + 0x20);
        for (int glyphs = 0; glyph && glyphs < 256; glyphs++, glyph = mem_read32(ctx, glyph + 0x28))
            if (!add_span(list, count, max, glyph, 0x2C))
                return 0;
    }
    return 1;
}

/* what a window's step changes, in order: the window, its layout's data, then its texts (at +0x14, +0x20, +0x48);
   the number listed, or -1 when it doesn't fit or the layout isn't one we know. *layout gets the data's index. */
static int list_window(Context *ctx, uint32_t window, struct span *list, int max, int *layout) {
    int count = 0;
    *layout = -1;
    if (!add_span(list, &count, max, window, 0x1C8))
        return -1;
    uint32_t object = mem_read32(ctx, window + 0x1B8);
    if (object) {
        uint32_t size = mem_read32(ctx, object + 4), data = mem_read32(ctx, object + 0x14);
        if (size > 0x1000)
            return -1;
        if (data) {
            *layout = count;
            if (!add_span(list, &count, max, data, size & ~3u))
                return -1;
        }
    }
    static const uint32_t texts[] = {0x14, 0x20, 0x48};
    for (int t = 0; t < 3; t++)
        if (!list_text(ctx, mem_read32(ctx, window + texts[t]), list, &count, max))
            return -1;
    return count;
}

/* reads the listed spans' words; 0 when there is no room left for them */
static int save_spans(Context *ctx, int first, int end) {
    for (int i = first; i < end; i++) {
        if (word_count + spans[i].size / 4 > SAVED_WORDS)
            return 0;
        spans[i].start = (uint32_t)word_count;
        for (uint32_t w = 0; w < spans[i].size / 4; w++)
            words[word_count++] = mem_read32(ctx, spans[i].address + 4 * w);
    }
    return 1;
}

static uint32_t saved_word(const struct span *span, uint32_t offset) { return words[span->start + offset / 4]; }

/* a word that points into the game's code, data or heap */
static int pointer_like(uint32_t word) {
    return (word >= 0x00100000 && word < 0x00700000) || (word >= 0x08000000 && word < 0x10000000);
}

/* set in a window's first word when a message is put in it (0x0032F464), until its first step, which takes no press; it
   stays on a page whose text is all shown (4 of 7) before that step */
#define MESSAGE_NEW 0x1000000

/* the window itself also holds flags and ids that change in between: only "new" and its counts go back, the wait
   before a page's text shows (+0x31, counted down by the draw), how long the page has been up (+0x34) and the wait
   before it turns by itself (+0x3A) */
static void put_back_window(Context *ctx, const struct span *window) {
    mem_write8(ctx, window->address, (uint8_t)saved_word(window, 0)); /* still typing (3) if it was: see below */
    mem_write8(ctx, window->address + 3,
               (uint8_t)(mem_read8(ctx, window->address + 3) | (saved_word(window, 0) & MESSAGE_NEW) >> 24));
    mem_write8(ctx, window->address + 0x31, (uint8_t)(saved_word(window, 0x30) >> 8));
    mem_write32(ctx, window->address + 0x34, saved_word(window, 0x34));
    mem_write16(ctx, window->address + 0x3A, (uint16_t)(saved_word(window, 0x38) >> 16));
}

/* a window still in the list (closed ones leave it, their memory as it was) */
static int window_linked(Context *ctx, uint32_t window) {
    uint32_t node = mem_read32(ctx, 0x005FDC74 + 0xC);
    for (int nodes = 0; node && nodes < SAVED_WINDOWS; nodes++, node = mem_read32(ctx, node + 4))
        if (mem_read32(ctx, node + 0xC) == window)
            return 1;
    return 0;
}

/* nothing closed the window, laid out a page or a message in it in between: it is still listed with the same message
   (+0x1C), its first word (state bits) is unchanged but for typing ending and "new" clearing, walking its links again
   finds the same layout data and text nodes, and no pointer in the layout's data changed (that data is the layout's
   own; the other nodes' links are walked) */
static int window_unchanged(Context *ctx, const struct group *group) {
    static struct span now[SAVED_SPANS];
    if (group->first == 0)
        return 1; /* the messages' own count (0x005FDC74 + 4: draws) */
    const struct span *window = &spans[group->first];
    if (!window_linked(ctx, window->address))
        return 0;
    /* the text's state (bits 0-2) goes from 3 (typing) to 4 (all shown) in the draw (0x00141BFC) once every glyph is
       up: when that happened on the extra update it is put back too, so typing ends at the 30 Hz moment and a press
       there shows the rest of the text instead of ending the message */
    uint32_t state_was = saved_word(window, 0), state_is = mem_read32(ctx, window->address);
    if (mem_read32(ctx, window->address + 0x1C) != saved_word(window, 0x1C))
        return 0; /* another message */
    if ((state_is & MESSAGE_NEW) && (state_was & 7) != 4)
        return 0; /* a message put in it since, or a window that waited (0x00115E48): nothing to put back */
    state_was &= state_is | ~MESSAGE_NEW; /* its first step in between is fine */
    if (state_was != state_is && !((state_was ^ state_is) == 7 && (state_was & 7) == 3))
        return 0;
    int layout, count = list_window(ctx, window->address, now, SAVED_SPANS, &layout);
    if (count != group->end - group->first || layout != (group->layout < 0 ? -1 : group->layout - group->first))
        return 0;
    for (int i = 0; i < count; i++)
        if (now[i].address != spans[group->first + i].address || now[i].size != spans[group->first + i].size)
            return 0;
    if (group->layout >= 0) {
        const struct span *data = &spans[group->layout];
        for (uint32_t w = 0; w < data->size / 4; w++) {
            uint32_t was = words[data->start + w], is = mem_read32(ctx, data->address + 4 * w);
            if (was != is && (pointer_like(was) || pointer_like(is)))
                return 0;
        }
    }
    return 1;
}

static uint32_t message_update(Context *ctx) { return mem_read32(ctx, mem_read32(ctx, 0x005271C0) + 4); }

RECOMP_OVERRIDE(0x0010DBB0) {
    uint32_t update = message_update(ctx);
    /* only onto the very next update: a snapshot older than that is dropped */
    if (!saved_full && update == saved_update + 1) {
        for (int g = 0; g < group_count; g++) {
            if (!window_unchanged(ctx, &groups[g]))
                continue;
            for (int i = groups[g].first; i < groups[g].end; i++) {
                if (i == groups[g].first && g) {
                    put_back_window(ctx, &spans[i]);
                    continue;
                }
                for (uint32_t w = 0; w < spans[i].size / 4; w++)
                    mem_write32(ctx, spans[i].address + 4 * w, words[spans[i].start + w]);
            }
        }
    }
    span_count = word_count = group_count = saved_full = 0;
    if (!pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x0010DBB0));
    saved_update = update;
    /* the draw count (+4; +8 next to it stays 0 through events) */
    spans[0] = (struct span){0x005FDC74 + 4, 4, 0};
    span_count = 1;
    groups[0] = (struct group){0, 1, -1};
    group_count = 1;
    saved_full = !save_spans(ctx, 0, 1);
    uint32_t node = mem_read32(ctx, 0x005FDC74 + 0xC);
    for (; node && group_count < SAVED_WINDOWS && !saved_full; node = mem_read32(ctx, node + 4)) {
        uint32_t window = mem_read32(ctx, node + 0xC);
        if (!window)
            continue;
        int layout, count = list_window(ctx, window, &spans[span_count], SAVED_SPANS - span_count, &layout);
        /* too much to keep, or a layout we don't know: nothing is put back */
        if (count < 0 || !save_spans(ctx, span_count, span_count + count)) {
            saved_full = 1;
            break;
        }
        groups[group_count++] = (struct group){span_count, span_count + count, layout < 0 ? -1 : span_count + layout};
        span_count += count;
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x0010DBB0));
}

/* A message put in a closed or closing window (0x0032F464, mostly after this task in an update) sets it opening (0x100
   of 0x300), its text waiting (2 of 7), and new. On an extra update its first step would clear "new" and take the
   layout's first opening step, which can't always be put back (a banner's makes an object), so the box opened a 30 Hz
   update short. It waits for the next update instead. Nothing of the window shows yet. */
RECOMP_OVERRIDE(0x00115E48) {
    if (pace_extra(ctx) && (mem_read32(ctx, ctx->r[0]) & (MESSAGE_NEW | 0x307)) == (MESSAGE_NEW | 0x102))
        RETURN_TO(ctx->r[14]);
    TAIL_CALL(RECOMP_ORIGINAL(0x00115E48));
}

/* A window's step (0x00115E48) asks its layout whether it is done opening (0x00139E44, handler command 4) or closing
   (0x00139FB0, 6), its choices opening (0x00139E24, 0xC) or closing (0x00139FA0, 0xE) and the page mark appearing
   (0x0013A0B8, 0x11) or leaving (0x0013A0D8, 0x13), and moves its state on when it is. A state moved on by an extra
   update is not put back above, so each box was a 30 Hz update short: it typed, and the script went on, that much
   early. On the extra updates the answer is always "not yet". An opening layout still steps and draws then. Asking
   a closing one makes its closing effect (a drawTask job, effects.c) and is done at once, so it would be made twice:
   the window draws as still open instead (the command before the closing one: 5, 0xD, 0x12). */
static uint32_t layout_not_yet(Context *ctx, uint32_t command) {
    ctx->r[1] = command;
    return call_then_0(ctx, 0x00323200);
}

RECOMP_OVERRIDE(0x00139E44) {
    if (pace_extra(ctx))
        return layout_not_yet(ctx, 4);
    TAIL_CALL(RECOMP_ORIGINAL(0x00139E44));
}

RECOMP_OVERRIDE(0x00139FB0) {
    if (pace_extra(ctx))
        return layout_not_yet(ctx, 5);
    TAIL_CALL(RECOMP_ORIGINAL(0x00139FB0));
}

RECOMP_OVERRIDE(0x00139E24) {
    if (pace_extra(ctx))
        return layout_not_yet(ctx, 0xC);
    TAIL_CALL(RECOMP_ORIGINAL(0x00139E24));
}

RECOMP_OVERRIDE(0x00139FA0) {
    if (pace_extra(ctx))
        return layout_not_yet(ctx, 0xD);
    TAIL_CALL(RECOMP_ORIGINAL(0x00139FA0));
}

RECOMP_OVERRIDE(0x0013A0B8) {
    if (pace_extra(ctx))
        return layout_not_yet(ctx, 0x11);
    TAIL_CALL(RECOMP_ORIGINAL(0x0013A0B8));
}

RECOMP_OVERRIDE(0x0013A0D8) {
    if (pace_extra(ctx))
        return layout_not_yet(ctx, 0x12);
    TAIL_CALL(RECOMP_ORIGINAL(0x0013A0D8));
}

static void put_back_filter(Context *ctx, uint32_t block);

/* The screen behind an event (task "evtCaptureFilter", block [r0 + 0x38], state +0): it captures the screen, then
   steps a countdown (+0x40, one an update) and its filter (0x00416D08), and from 0x00271404 queues its draw when
   bit 1 of +4 is set. On the updates a 30 Hz game doesn't have only the draw runs (entered where the time
   0x00178CF0 gave is stored to +0x3C, so it stores what is there). */
RECOMP_OVERRIDE(0x002712B8) {
    uint32_t block = mem_read32(ctx, ctx->r[0] + 0x38);
    put_back_filter(ctx, block);
    if (!pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x002712B8));
    const uint32_t words[] = {ctx->r[4], ctx->r[14]}; /* push {r4, lr} */
    push_words(ctx, words, 2);
    push_vfp(ctx, 16, 2); /* vpush {d8} */
    ctx->r[13] -= 8;      /* sub sp, sp, #8 */
    ctx->r[4] = block;
    pace_sets(ctx, 16, pace_readf(ctx, block + 0x3C));
    return pace_jump(ctx, 0x00271404);
}

/* Its filter's draw (0x003E324C, queued every update by 0x00377AEC, r1 the block): with bit 0x20 of +4 it counts
   +0x10 up by one, draws at count / total (+0x14) and ends the fade once the count passes the total; the block is
   then freed and the labyrinth goes on (at 60 the player got control back 34 refreshes early). On the updates a
   30 Hz game doesn't have, count and total are doubled for the draw, so it draws half a step on (2c + 1 of 2n,
   which never ends the fade). The draw hands over to the host on the way (it renders), so they are put back
   before the next update reads them: in the task above (its only caller, through 0x00377AEC), which runs before
   the draws, or at the next draw; only into the same block, with both values still as the draw left them. A draw
   that restarts the fade (bits 0x300000) runs as is. One filter at a time (the task is a single one). */
static struct {
    uint32_t block, update;
    int32_t count, total;
} halved;

/* the block the caller is about to use; a same-update call (the draw entered again) leaves it doubled */
static void put_back_filter(Context *ctx, uint32_t block) {
    uint32_t update = message_update(ctx);
    if (!halved.block || update == halved.update)
        return;
    if (block == halved.block &&
        mem_read32(ctx, block + 0x14) == (uint32_t)(2 * halved.total) &&
        mem_read32(ctx, block + 0x10) == (uint32_t)(2 * halved.count + 1)) {
        mem_write32(ctx, block + 0x14, (uint32_t)halved.total);
        mem_write32(ctx, block + 0x10, (uint32_t)halved.count);
    }
    halved.block = 0;
}

RECOMP_OVERRIDE(0x003E324C) {
    uint32_t block = ctx->r[1], flags = mem_read32(ctx, block + 4);
    put_back_filter(ctx, block);
    if (halved.block) /* entered again on the same update (the host stopped it at its start): already doubled */
        TAIL_CALL(RECOMP_ORIGINAL(0x003E324C));
    if (!pace_extra(ctx) || !(flags & 0x20) || (flags & 0x300000))
        TAIL_CALL(RECOMP_ORIGINAL(0x003E324C));
    int32_t count = (int32_t)mem_read32(ctx, block + 0x10), total = (int32_t)mem_read32(ctx, block + 0x14);
    if (count < 0 || total <= 0 || count >= total || total > 0x10000)
        TAIL_CALL(RECOMP_ORIGINAL(0x003E324C));
    mem_write32(ctx, block + 0x10, (uint32_t)(2 * count));
    mem_write32(ctx, block + 0x14, (uint32_t)(2 * total));
    halved.block = block;
    halved.update = message_update(ctx);
    halved.count = count;
    halved.total = total;
    TAIL_CALL(RECOMP_ORIGINAL(0x003E324C));
}

/* The bottom screen's buttons in an event (task "evtKeyWindow", block [r0 + 0x38], state +4): it opens, takes
   touches (0x002377C8), counts its switches (+0x24) and fades out (+0x38, one an update), and from 0x001FA988
   queues its draw when bit 1 of +8 is set. On the updates a 30 Hz game doesn't have only the draw runs (a touch
   lasting a single refresh would be missed then; one lasts longer). */
RECOMP_OVERRIDE(0x001FA3E8) {
    if (!pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x001FA3E8));
    uint32_t block = mem_read32(ctx, ctx->r[0] + 0x38);
    const uint32_t words[] = {ctx->r[4], ctx->r[5], ctx->r[6], ctx->r[14]}; /* push {r4, r5, r6, lr} */
    push_words(ctx, words, 4);
    push_vfp(ctx, 16, 8); /* vpush {d8, d9, d10, d11} */
    ctx->r[4] = block;
    ctx->r[5] = 3;
    ctx->r[6] = 5;
    return pace_jump(ctx, 0x001FA988);
}

/* Portraits (task "bustup", 0x0010D2B4 calls this): steps them (0x00123994, counting their fades and moves in
   updates), then queues their two draws (from 0x00118B34). On the updates a 30 Hz game doesn't have only the draws
   run. */
RECOMP_OVERRIDE(0x00118B2C) {
    if (!pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x00118B2C));
    const uint32_t words[] = {ctx->r[4], ctx->r[14]}; /* push {r4, lr} */
    push_words(ctx, words, 2);
    return pace_jump(ctx, 0x00118B34);
}

/* An event's own tasks: evtLock (0x001AD4F8) and evtMain (0x001AD87C) start, run and end it, evtField (0x001B5720)
   and evtScene (0x001B5E6C) set up its scene and wait on it, evtCmd (0x001A87D8) plays a cut scene's timeline, and
   gsManager (0x0021AAE4) changes scenes; they count their waits in updates (the black before an event's scene
   opens ran 18 refreshes short at 60, and a cut scene's subtitles ran a few lines ahead), so on the updates a 30 Hz
   game doesn't have they sit out (giving back 0, as when they carry on), but for evtMain's and evtField's draws. */
RECOMP_OVERRIDE(0x001AD4F8) {
    if (pace_extra(ctx)) {
        ctx->r[0] = 0;
        RETURN_TO(ctx->r[14]);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x001AD4F8));
}

/* evtMain ends every update queueing its two draws (from 0x001ADDF8): only those run */
RECOMP_OVERRIDE(0x001AD87C) {
    if (!pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x001AD87C));
    uint32_t task = ctx->r[0];
    const uint32_t words[] = {ctx->r[4], ctx->r[5], ctx->r[14]}; /* push {r4, r5, lr} */
    push_words(ctx, words, 3);
    ctx->r[13] -= 0x10C; /* sub sp, sp, #0x10c */
    ctx->r[4] = mem_read32(ctx, task + 0x38);
    ctx->r[5] = task;
    return pace_jump(ctx, 0x001ADDF8);
}

/* Those two draws are a script's fades of the whole screen, to black (0x00396600, state at +0x30 of the block) and to a
   dim picture (0x003E397C, at +0x40): mode (1 out, 2 in), count, total. Each draws at count / total, then counts one
   up, and ends the fade at the total, which the script waits for: at 60 they took half as long. On the updates a
   30 Hz game doesn't have a fade under way draws half a step on (entered where it divides) from a count one lower, so
   its own counting leaves the count as it was. */
static int half_fade(Context *ctx, uint32_t block, uint32_t state, int last, uint32_t room, float shade) {
    uint32_t mode = mem_read32(ctx, block + state);
    int32_t count = (int32_t)mem_read32(ctx, block + state + 4), total = (int32_t)mem_read32(ctx, block + state + 8);
    if (!pace_extra(ctx) || !mode || count < 1 || count >= total)
        return 0;
    mem_write32(ctx, block + state + 4, (uint32_t)(count - 1));
    pace_prologue(ctx, last, 1, room);
    ctx->r[4] = block;
    ctx->r[5] = (uint32_t)total;
    float at = (float)count - 0.5f;
    pace_sets(ctx, 1, mode == 2 ? (float)total - at : at);
    pace_sets(ctx, 2, shade);
    pace_sets(ctx, 3, (float)total);
    pace_sets(ctx, 16, 0.0f);
    return 1;
}

RECOMP_OVERRIDE(0x00396600) {
    if (!half_fade(ctx, ctx->r[0], 0x30, 7, 0x14, 255.0f))
        TAIL_CALL(RECOMP_ORIGINAL(0x00396600));
    ctx->r[6] = 1; /* not all black yet */
    return pace_jump(ctx, 0x00396658);
}

RECOMP_OVERRIDE(0x003E397C) {
    if (!half_fade(ctx, ctx->r[0], 0x40, 6, 0x10, 179.0f))
        TAIL_CALL(RECOMP_ORIGINAL(0x003E397C));
    return pace_jump(ctx, 0x003E39CC);
}

/* A board that covers a screen as a place changes (task "shdBlankBoard", 0x0021E1A4, its block at the task's +0x38):
   once loaded (state +0 is 4) it starts what is asked of it in its flags (+4), and while bit 0x20 is set counts +0x14
   up to +0x18 to come or +0x1C to go, then queues its draw. On the updates a 30 Hz game doesn't have only the draw is
   queued, half a step on (stepping every update it took 9 refreshes against 18), and its handler (task
   "shdBlankBoardHandl"), which asks and looks if it is done on its next update, sits out. In the menus both sit out
   (menus.c). */
RECOMP_OVERRIDE(0x0039F03C) {
    if (pace_extra(ctx))
        return sit_out(ctx);
    TAIL_CALL(RECOMP_ORIGINAL(0x0039F03C));
}

RECOMP_OVERRIDE(0x0021E1A4) {
    uint32_t board = mem_read32(ctx, ctx->r[0] + 0x38);
    if (!pace_extra(ctx) || mem_read32(ctx, board) != 4)
        TAIL_CALL(RECOMP_ORIGINAL(0x0021E1A4));
    pace_prologue(ctx, 6, 0, 0);
    ctx->r[4] = board;
    return pace_jump(ctx, 0x0021E32C); /* its draw */
}

/* Its draw (the block in r1) also dims it by a count of its own, +0x20, one step a draw: up to 6 with bit 0x200, or
   back down with 0x400 too. That is held on those updates. */
RECOMP_OVERRIDE(0x0039EE94) {
    uint32_t board = ctx->r[1], flags = mem_read32(ctx, board + 4);
    if (!pace_extra(ctx) || pace_menu)
        TAIL_CALL(RECOMP_ORIGINAL(0x0039EE94));
    if (flags & 0x200)
        mem_write32(ctx, board + 0x20, mem_read32(ctx, board + 0x20) + (flags & 0x400 ? 1 : -1));
    float shade = flags & 8 ? 255.0f : 0.0f, count = (float)(int32_t)mem_read32(ctx, board + 0x14);
    if ((flags & 0x20) && (flags & 0x18)) {
        float at = (count > 0.0f ? count + 0.5f : 0.0f) /
                   (float)(int32_t)mem_read32(ctx, board + (flags & 8 ? 0x18 : 0x1C));
        at = at < 1.0f ? at : 1.0f;
        shade = 255.0f * (flags & 8 ? at : 1.0f - at);
    }
    pace_prologue(ctx, 5, 1, 0x2C);
    ctx->r[4] = board;
    ctx->r[0] = flags;
    ctx->r[1] = (uint32_t)shade;
    pace_sets(ctx, 0, 1.0f);
    pace_sets(ctx, 16, 1.0f);
    return pace_jump(ctx, 0x0039EF30);
}

/* A story movie (task "movie play", 0x001ECBDC, its block at the task's +0x38) fades in (bit 0 of its flags +0) and
   out (bit 1) by a count of updates, +0x58, up to its length in seconds times 30. On the updates a 30 Hz game doesn't
   have one is taken off the count first, so its +1 draws the same step again; it is put back if the task didn't
   count. */
static uint32_t movie_block, movie_count, movie_update;

RECOMP_OVERRIDE(0x001ECBDC) {
    uint32_t movie = mem_read32(ctx, ctx->r[0] + 0x38), update = message_update(ctx);
    if (movie_block == movie && update - movie_update <= 1 && mem_read32(ctx, movie + 0x58) == movie_count - 1)
        mem_write32(ctx, movie + 0x58, movie_count);
    movie_block = 0;
    if (pace_extra(ctx) && mem_read32(ctx, movie + 8) == 1 && (mem_read32(ctx, movie) & 3)) {
        movie_block = movie;
        movie_update = update;
        movie_count = mem_read32(ctx, movie + 0x58);
        mem_write32(ctx, movie + 0x58, movie_count - 1);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x001ECBDC));
}

/* A choice in a message (r0) takes no button for its first 6 updates, counted at +0x5C: only those a 30 Hz game has
   count (after them the buttons are read on those updates only, battle.c). It gives back 0 for nothing taken. */
RECOMP_OVERRIDE(0x00131ED8) {
    if (pace_extra(ctx) && (int16_t)mem_read16(ctx, ctx->r[0] + 0x5C) < 6)
        return sit_out(ctx);
    TAIL_CALL(RECOMP_ORIGINAL(0x00131ED8));
}

/* evtField ends every update queueing its draw when bit 4 of +4 is set (from 0x001B5D34): only that runs */
RECOMP_OVERRIDE(0x001B5720) {
    if (!pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x001B5720));
    uint32_t task = ctx->r[0];
    /* push {r4, r5, r6, r7, r8, sb, lr} */
    const uint32_t words[] = {ctx->r[4], ctx->r[5], ctx->r[6], ctx->r[7], ctx->r[8], ctx->r[9], ctx->r[14]};
    push_words(ctx, words, 7);
    ctx->r[13] -= 0x4C; /* sub sp, sp, #0x4c */
    ctx->r[4] = mem_read32(ctx, task + 0x38);
    ctx->r[8] = task;
    return pace_jump(ctx, 0x001B5D34);
}

RECOMP_OVERRIDE(0x001B5E6C) {
    if (pace_extra(ctx)) {
        ctx->r[0] = 0;
        RETURN_TO(ctx->r[14]);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x001B5E6C));
}

/* evtCmd (block [r0 + 0x38], flags +0): once started (bit 0) and set up (bit 3) it steps its loads (list +0x18,
   0x001CAEA8) and, when none is left, its lasting commands (list +0x14, 0x001CAF8C; an item's next at +8, its
   command at +0xC, the command's type at +0xC), then its timeline (list +4): a count +0xC goes one up an update
   until the next command's time, and each command due runs (0x0044F554; a voice line starts there). On the updates
   a 30 Hz game doesn't have it sits out, but for the lasting commands that queue a callback for every frame
   (type 0x11 with +0x10 set: a light's direction, 0x00377A58(command); 0x12: the 3D focus, 0x00271280), which are
   queued as evtCmd queues them (not once bit 1 ends the commands). The calls are made inside evtCmd's own frame,
   so if the host takes over in one the game goes on from evtCmd's end (0x001A88EC: give back 0). */
RECOMP_OVERRIDE(0x001A87D8) {
    if (!pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x001A87D8));
    uint32_t block = mem_read32(ctx, ctx->r[0] + 0x38), flags = mem_read32(ctx, block);
    uint32_t loads = mem_read32(ctx, block + 0x18), lasting = mem_read32(ctx, block + 0x14);
    if ((flags & 9) != 9 || (flags & 2) || !loads || mem_read32(ctx, loads + 4) || !lasting) {
        ctx->r[0] = 0;
        RETURN_TO(ctx->r[14]);
    }
    const uint32_t words[] = {ctx->r[4], ctx->r[5], ctx->r[6], ctx->r[7], ctx->r[8],
                              ctx->r[9], ctx->r[10], ctx->r[11], ctx->r[14]}; /* push {r4-r11, lr} */
    push_words(ctx, words, 9);
    ctx->r[13] -= 0x14; /* sub sp, sp, #0x14 */
    for (uint32_t item = mem_read32(ctx, lasting + 4), count = 0; item && count < 256; count++) {
        uint32_t next = mem_read32(ctx, item + 8), command = mem_read32(ctx, item + 0xC);
        uint32_t type = mem_read32(ctx, command + 0xC), callee = 0;
        if (type == 0x11 && mem_read32(ctx, command + 0x10)) {
            callee = 0x00377A58;
            ctx->r[0] = ctx->r[1] = command;
        } else if (type == 0x12) {
            callee = 0x00271280;
            ctx->r[0] = flags;
            ctx->r[1] = command;
        }
        if (callee && pace_call(ctx, callee, 0x001A88EC) == RECOMP_STOPPED)
            return RECOMP_STOPPED;
        item = next;
    }
    return pace_jump(ctx, 0x001A88EC); /* add sp, sp, #0x14; mov r0, #0; pop {r4-r11, pc} */
}

RECOMP_OVERRIDE(0x0021AAE4) {
    if (pace_extra(ctx)) {
        ctx->r[0] = 0;
        RETURN_TO(ctx->r[14]);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x0021AAE4));
}

/* Freeing a labyrinth's parts as an event starts (task "dungeon parts free proc", 0x002360F8): a part a step, its step
   (+0 of [r0 + 0x38]) counting up an update at a time; the event's scene opens when it is done (12 refreshes early
   at 60 without this). It draws nothing: on the updates a 30 Hz game doesn't have it sits out. */
RECOMP_OVERRIDE(0x002360F8) {
    if (pace_extra(ctx)) {
        ctx->r[0] = 0;
        RETURN_TO(ctx->r[14]);
    }
    TAIL_CALL(RECOMP_ORIGINAL(0x002360F8));
}

/* Characters on the field (task "fclBank", 0x00119498, steps them all through 0x00127E50: 10 characters 0x40 bytes
   apart from [[0x00539A18] + 0x10] + 4, each with flags +0 (bit 0 in use), a state +8, a model slot +0xC and a
   count +0x14). States: 1 and 4 ask for a fade in or out (fclBank's own loop sets them, from flags 0x100000 and
   0x200000 that a command queued to the bank sets), 2 and 5 fade, counting +0x14 an update and setting the model's
   alpha (0x00133600: byte +0x40 of [0x00133618] + slot * 0x1B4), 3 stays. A fade-in ends in state 3 after 5 or 9
   steps, a fade-out in state 0 after 5, 9 or 10 (plain writes to +0, +8 and +0x14). At 60 the fades ran in half
   the time, and a request made on a 30 Hz update was taken up on the extra update after it (characters leaving
   after a scene's last line were gone 12 refreshes early, and what followed came early). On the updates a 30 Hz game
   doesn't have, a character asking for a fade sits out (its state reads 0 during the step), the others step as
   usual, then each alpha the step changed is set halfway back and each character's flags, state and count go back
   to what they were: the characters move on only on 30 Hz updates, and fades show a half step in between. If the
   host takes over inside the step, the next step puts back what it can (a request, a count one up). Known left:
   the same count sets position offsets (0x00329B08), which are not halved: a sliding character keeps the pace but
   steps at 30 Hz. */
#define BANK_CHARACTERS 10
static struct character {
    uint32_t flags, state;
    uint16_t count;
} stepped[BANK_CHARACTERS];
static uint32_t stepped_at, stepped_update; /* the first character, the extra update; 0: nothing to put back */

static uint32_t first_character(Context *ctx) {
    uint32_t bank = mem_read32(ctx, 0x00539A18), list = bank ? mem_read32(ctx, bank + 0x10) : 0;
    return list ? list + 4 : 0;
}

static uint32_t character_alpha(Context *ctx, uint32_t character) {
    return mem_read32(ctx, 0x00133618) + (uint32_t)(int16_t)mem_read16(ctx, character + 0xC) * 0x1B4u + 0x40;
}

static int asks_for_fade(uint32_t state) { return state == 1 || state == 4; }

RECOMP_OVERRIDE(0x00127E50) {
    uint32_t first = first_character(ctx), update = message_update(ctx);
    /* only after an extra step the host took over inside: the step below sets stepped_at back to 0 when it ends */
    if (stepped_at && stepped_at == first && update == stepped_update + 1)
        for (int i = 0; i < BANK_CHARACTERS; i++) {
            uint32_t c = first + 0x40u * i;
            if (!(stepped[i].flags & 1) || mem_read32(ctx, c) != stepped[i].flags)
                continue;
            if (asks_for_fade(stepped[i].state) && mem_read32(ctx, c + 8) == 0)
                mem_write32(ctx, c + 8, stepped[i].state);
            else if (mem_read32(ctx, c + 8) == stepped[i].state &&
                     mem_read16(ctx, c + 0x14) == (uint16_t)(stepped[i].count + 1))
                mem_write16(ctx, c + 0x14, stepped[i].count);
        }
    stepped_at = 0;
    if (!first || !pace_extra(ctx))
        TAIL_CALL(RECOMP_ORIGINAL(0x00127E50));
    uint8_t alpha[BANK_CHARACTERS];
    for (int i = 0; i < BANK_CHARACTERS; i++) {
        uint32_t c = first + 0x40u * i;
        stepped[i] = (struct character){mem_read32(ctx, c), mem_read32(ctx, c + 8), mem_read16(ctx, c + 0x14)};
        alpha[i] = (stepped[i].flags & 1) ? mem_read8(ctx, character_alpha(ctx, c)) : 0;
        if ((stepped[i].flags & 1) && asks_for_fade(stepped[i].state))
            mem_write32(ctx, c + 8, 0); /* sits out this step */
    }
    stepped_at = first; /* armed first, in case the host takes over inside */
    stepped_update = update;
    uint32_t back = RECOMP_ORIGINAL(0x00127E50)(ctx);
    if (back == RECOMP_STOPPED)
        return back; /* shortcut: the host took over inside; this refresh's alphas stay whole */
    stepped_at = 0;
    for (int i = 0; i < BANK_CHARACTERS; i++) {
        uint32_t c = first + 0x40u * i;
        if (!(stepped[i].flags & 1))
            continue;
        if (!asks_for_fade(stepped[i].state)) {
            uint32_t at = character_alpha(ctx, c);
            uint8_t now = mem_read8(ctx, at);
            if (now != alpha[i])
                mem_write8(ctx, at, (uint8_t)((alpha[i] + now + 1) / 2));
        }
        mem_write32(ctx, c, stepped[i].flags);
        mem_write32(ctx, c + 8, stepped[i].state);
        mem_write16(ctx, c + 0x14, stepped[i].count);
    }
    return back;
}

/* The bank's own loop (0x00119498, the task) takes the next command off its queue (list at bank + 4, 0x00125DE0: a
   character's load, change or leaving), starts the fades asked for and removes characters that are gone; a message
   box waits to open until the queue is empty and no character is loading (0x002B76D0), and sets bit 0 of
   [bank + 0x10] + 0x284 meanwhile, which the loop clears at its end. At 60 the queue ran twice as fast and boxes opened
   up to 3 updates early. On the updates a 30 Hz game doesn't have only the characters' step above runs. */
RECOMP_OVERRIDE(0x00119498) {
    if (pace_extra(ctx))
        return call_then_0(ctx, 0x00127E50);
    TAIL_CALL(RECOMP_ORIGINAL(0x00119498));
}

/* System message windows (layout 0x0025C8A0: the tutorial's help pages, a few in town). Task "fntMsgWindowSystem"
   (0x00439004, static block 0x005A939C: state +0, what it loads +4) loads their frame, asking once an update whether
   it has come (state 1), and counts 5 updates after the window closes. "fntMsgTutorial" (0x00440C38) loads the
   picture of a page that has one, also a step an update. The frame's files take a step an update too (0x00101424
   steps all those under way), 3 or 4 in all as the file thread comes round: at 60 a help page opened 5 refreshes
   sooner, and took a press a 30 Hz game drops. So both tasks run on the 30 Hz updates only, and the files while the
   frame is waited for. */
#define FRAME_LOAD 0x005A939C

RECOMP_OVERRIDE(0x00439004) {
    if (pace_extra(ctx))
        return sit_out(ctx);
    TAIL_CALL(RECOMP_ORIGINAL(0x00439004));
}

RECOMP_OVERRIDE(0x00440C38) {
    if (pace_extra(ctx))
        return sit_out(ctx);
    TAIL_CALL(RECOMP_ORIGINAL(0x00440C38));
}

RECOMP_OVERRIDE(0x00101424) {
    if (pace_extra(ctx) && mem_read16(ctx, FRAME_LOAD) == 1 && mem_read32(ctx, FRAME_LOAD + 4))
        return sit_out(ctx);
    TAIL_CALL(RECOMP_ORIGINAL(0x00101424));
}

/* Makes "fntMsgTutorial". A page asks for one on every update until the last page's has gone, so at 60 it could make
   more of them than at 30: only on the 30 Hz updates too. */
RECOMP_OVERRIDE(0x004345D0) {
    if (pace_extra(ctx))
        return sit_out(ctx);
    TAIL_CALL(RECOMP_ORIGINAL(0x004345D0));
}

/* A party member's or the navigator's remark (a banner at the top, with a voice). In a labyrinth task "field chara
   report" (0x001B38EC) starts its script, which queues the message, and "MsgAssist" (0x00108CDC) takes the queue on a
   step an update: loads the face, makes the window, waits for it to close. Stepped on every update, they had the banner
   up to 10 refreshes early at 60. Neither task draws, so both run on the 30 Hz updates only. */
RECOMP_OVERRIDE(0x001B38EC) {
    if (pace_extra(ctx))
        return sit_out(ctx);
    TAIL_CALL(RECOMP_ORIGINAL(0x001B38EC));
}

RECOMP_OVERRIDE(0x00108CDC) {
    if (pace_extra(ctx))
        return sit_out(ctx);
    TAIL_CALL(RECOMP_ORIGINAL(0x00108CDC));
}
