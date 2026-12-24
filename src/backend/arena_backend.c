#include "shared/forge_sdk.h"
#include "shared/mod_shared.h"
#include "shared/arena_roster.h"

/* ============================================================================
 * MHGU 1.4.0 Native Sanctuary Arena Counter Category + Authentic Monster BGM
 *
 * 1. Native G-Rank Counter Integration (NO extra ImGui menus):
 *    - Injects ONE native category row ("禁足地斗技场") directly below G★4
 *      inside MHGU's native G-Rank Quest Counter Star Menu (uUIQuestCounter).
 *    - Consolidates all installed Sanctuary Arena quests (73 regular + 44
 *      hyper = up to 117 quests) into that single category, while filtering
 *      them out of G★1..G★4 so G★1..G★4 remain clean vanilla quest lists.
 *    - Native MHGU pagination (up to 1024 quests), clear stamps, quest info
 *      sheets, fee payment, and quest posting work natively without custom UI.
 *
 * 2. Monster-Specific BGM:
 *    - Hooks battle BGM resolution (0x6e60d4) so all 117 Sanctuary Arena
 *      monsters play their authentic dedicated theme or native donor-map
 *      battle theme instead of Sanctuary's generic fallback track.
 * ============================================================================ */

enum {
    /* Globals (Recomp virtual addresses, base = 0x200000) */
    G_CONTROL  = 0x1a8ca48,
    G_QUEST    = 0x1a8ad90,
    G_SELECTOR = 0x1a8ae38,
    G_SAVE     = 0x1a97f78,
    G_MSG      = 0x1a99220,

    /* Hook targets (all signatures verified against MHGU 1.4.0 main_image.bin) */
    FN_RESOLVE_BGM        = 0x6e60d4,
    FN_CATEGORY_GET       = 0x5bc96c,
    FN_CATEGORY_COUNT     = 0x5bc9f8,
    FN_STAR_MENU_BUILD    = 0x983b48,
    FN_STAR_VALIDATE      = 0x984b6c,
    FN_STAR_PANEL_DRAW    = 0x816574,
    FN_QUEST_LIST_DISPLAY = 0x74d030,

    /* Direct game helper calls (all signatures verified against main_image.bin) */
    FN_CURSOR_INIT        = 0x74edec,
    FN_IS_QUEST_CLEARED   = 0x723da4,
    FN_IS_QUEST_UNLOCKED  = 0x74af8c,
    FN_PANEL_SET_VISIBLE  = 0x76e528,
    FN_PANEL_SET_PARAM    = 0x76e530,
    FN_PANEL_SET_ANIM     = 0x76e538,
    FN_PANEL_SET_TEXT     = 0x76ea08,
    FN_GUI_SET_SLIDE      = 0x745a40,
    FN_MSG_GET            = 0x75bc7c,

    /* Custom unused Star ID & Category Slot (0x74b9d0 maps star_id -> star_id + 1) */
    STAR_ID_ARENA         = 0x18,
    CAT_SLOT_ARENA        = 0x19,

    MAX_CAT_QUESTS        = 160
};

static const uint32_t kStarRowWidgets[8] = {
    0x08u, 0x09u, 0x0au, 0x0bu, 0x0cu, 0x0du, 0x0eu, 0x18u
};
static const uint32_t kClearStampWidgets[8] = {
    0x24u, 0x25u, 0x26u, 0x27u, 0x28u, 0x29u, 0x2au, 0x2bu
};
static const char kArenaMenuLabel[] = "禁足地斗技场";

static uint32_t text_base;
static bool initialized;
static ArenaBackendStatus status;

/* Hook originals (using 24-byte ForgeHook-safe local pointers) */
static void *orig_resolve_bgm;
static void *orig_cat_get;
static void *orig_cat_count;
static void *orig_star_menu_build;
static void *orig_star_validate;
static void *orig_star_panel_draw;
static void *orig_quest_list_display;

/* Partitioned category cache (G★1..G★4 vanilla-only + consolidated Sanctuary Arena) */
static uint32_t g_filtered_ids[4][MAX_CAT_QUESTS];
static uint16_t g_filtered_counts[4];
static uint32_t g_arena_ids[MAX_CAT_QUESTS];
static uint16_t g_arena_count;
static uint32_t g_cache_sel;
static uint32_t g_cache_sig;
static bool     g_grank_arena_injected;

static uint32_t addr(uint32_t a) { return mhgu_addr(text_base, a); }
static bool valid(uint32_t p, uint32_t size) {
    return p >= 0x100000u && p <= 0xf0000000u - size && !(p & 3u);
}
static uint32_t word(uint32_t p, uint32_t off) {
    return *(volatile const uint32_t *)(uintptr_t)(p + off);
}
static uint8_t byte(uint32_t p, uint32_t off) {
    return *(volatile const uint8_t *)(uintptr_t)(p + off);
}
static void write_byte(uint32_t p, uint32_t off, uint8_t v) {
    *(volatile uint8_t *)(uintptr_t)(p + off) = v;
}
static void write_half(uint32_t p, uint32_t off, uint16_t v) {
    *(volatile uint16_t *)(uintptr_t)(p + off) = v;
}
static uint32_t instance(uint32_t global, uint32_t size) {
    uint32_t p = word(addr(global), 0);
    return valid(p, size) ? p : 0;
}
static bool signature(uint32_t fn, uint32_t a, uint32_t b) {
    return word(addr(fn), 0) == a && word(addr(fn), 4) == b;
}
static void copy_str(char *dst, size_t size, const char *src) {
    while (size > 1 && *src) { *dst++ = *src++; --size; }
    *dst = 0;
}

static const ArenaQuestEntry *find_arena_entry(uint32_t id) {
    for (unsigned i = 0; i < ARENA_QUEST_COUNT; ++i) {
        if (kArenaQuests[i].quest_id == id) return &kArenaQuests[i];
    }
    return NULL;
}

/* cQuestData::read (57539c): in-memory offsets differ from serialized file. */
static bool matches_arena_data(uint32_t data, const ArenaQuestEntry *q) {
    return q && valid(data, 0x110) && word(data, 8) == q->quest_id &&
           byte(data, 0x10) == 16 && byte(data, 0x64) == q->em_id &&
           byte(data, 0x65) == q->sub_id && byte(data, 0x67) == q->is_hyper;
}

static const ArenaQuestEntry *active_arena_hunt(uint32_t gc, uint32_t sq) {
    if (!gc || !sq || byte(gc, 0x48) != 16 || byte(sq, 0x50) != 2) return NULL;
    const ArenaQuestEntry *q = find_arena_entry(word(sq, 0xe0));
    return matches_arena_data(word(sq, 0xa4), q) ? q : NULL;
}

/* ============================================================================
 * Part 1: Monster-Specific Battle BGM Hook (0x6e60d4)
 * ============================================================================ */

static uint32_t map_bgm(uint32_t map) {
    map %= 100u;
    if (map >= 22u && map <= 24u) return map + 100u;
    if ((map >= 1u && map <= 8u) || (map >= 11u && map <= 14u)) return map;
    return 0;
}

typedef void (*ResolverFn)(uint32_t, uint32_t, uint8_t *, uint32_t *);
static void hook_resolve_bgm(uint32_t sound, uint32_t enemy, uint8_t *bank, uint32_t *id) {
    if (!valid((uintptr_t)orig_resolve_bgm, 4) || !valid(sound, 0x1ba2) ||
        !valid(enemy, 8) || !valid((uintptr_t)id, 4) ||
        (uintptr_t)bank < 0x100000u || (uintptr_t)bank >= 0xf0000000u) return;

    ((ResolverFn)orig_resolve_bgm)(sound, enemy, bank, id);

    /* Native em switch (6e61cc) already supplies dedicated boss tracks (510/511,
     * 506, 58/1058, 84/1084, etc.). Replace only Sanctuary fallback 17 and
     * shared midboss cues 500/501 with the monster's native donor-map BGM. */
    if (!status.ready || !status.bgm_enabled || *bank != 1 ||
        (*id != 17u && *id != 500u && *id != 501u)) return;

    uint32_t gc = instance(G_CONTROL, 0x4e);
    const ArenaQuestEntry *q = active_arena_hunt(gc, instance(G_QUEST, 0xe4));
    if (!q || !byte(gc, 0x49) || byte(enemy, 0) != q->em_id ||
        (byte(enemy, 1) & 15u) != q->sub_id) return;

    uint32_t track = map_bgm(q->donor_map_id);
    if (track) *id = track;
}

static uint32_t current_bgm(uint32_t gc) {
    if (!status.bgm_enabled || !byte(gc, 0x49)) return 0;
    uint32_t s = (uint32_t)(uintptr_t)forge_singleton_getInstanceByName("sSoundControl");
    if (!valid(s, 0x1ab0) || !byte(s, 0x1a98) || byte(s, 0x1a9e) != 1 ||
        byte(s, 0x1a9c) != 2) return 0;
    return word(s, 0x1aa0);
}

/* ============================================================================
 * Part 2: Native Category Partitioning (G★1..G★4 Vanilla + All Arena Quests)
 * ============================================================================ */

typedef uint32_t *(*CatGetFn)(uint32_t sel, uint32_t slot);
typedef uint32_t (*CatCountFn)(uint32_t sel, uint32_t slot);

static void refresh_category_cache(uint32_t sel) {
    if (!valid(sel, 0x80) || !valid((uintptr_t)orig_cat_get, 4) ||
        !valid((uintptr_t)orig_cat_count, 4)) return;

    /* Compute lightweight signature of native G★1..G★4 counts + first/last IDs */
    uint32_t sig = 0x811c9dc5u;
    for (uint32_t s = 11u; s <= 14u; ++s) {
        uint32_t cnt = ((CatCountFn)orig_cat_count)(sel, s);
        sig = (sig ^ cnt) * 0x01000193u;
        uint32_t *arr = ((CatGetFn)orig_cat_get)(sel, s);
        if (cnt > 0 && valid((uintptr_t)arr, cnt * 4u)) {
            sig = (sig ^ arr[0]) * 0x01000193u;
            sig = (sig ^ arr[cnt - 1u]) * 0x01000193u;
        }
    }
    if (sel == g_cache_sel && sig == g_cache_sig) return;

    /* Rebuild: mark which Sanctuary Arena IDs actually exist in G★1..G★4 */
    uint8_t present[ARENA_QUEST_COUNT];
    for (unsigned i = 0; i < ARENA_QUEST_COUNT; ++i) present[i] = 0;

    for (uint32_t idx = 0; idx < 4u; ++idx) {
        uint32_t slot = 11u + idx;
        uint32_t cnt = ((CatCountFn)orig_cat_count)(sel, slot);
        uint32_t *arr = ((CatGetFn)orig_cat_get)(sel, slot);
        uint16_t out_n = 0;
        if (cnt > 0 && valid((uintptr_t)arr, cnt * 4u)) {
            for (uint32_t j = 0; j < cnt; ++j) {
                uint32_t qid = arr[j];
                const ArenaQuestEntry *e = find_arena_entry(qid);
                if (e) {
                    unsigned pos = (unsigned)(e - kArenaQuests);
                    if (pos < ARENA_QUEST_COUNT) present[pos] = 1;
                } else if (out_n < MAX_CAT_QUESTS) {
                    g_filtered_ids[idx][out_n++] = qid;
                }
            }
        }
        g_filtered_counts[idx] = out_n;
    }

    /* Populate consolidated Sanctuary Arena category in clean roster order:
     * Regular G1..G4 (73) first, then Hyper G1..G4 (44). */
    uint16_t arena_n = 0;
    for (unsigned pass = 0; pass < 2u; ++pass) {
        uint8_t want_hyper = (uint8_t)pass;
        for (unsigned i = 0; i < ARENA_QUEST_COUNT; ++i) {
            if (present[i] && kArenaQuests[i].is_hyper == want_hyper && arena_n < MAX_CAT_QUESTS) {
                g_arena_ids[arena_n++] = kArenaQuests[i].quest_id;
            }
        }
    }

    g_arena_count = arena_n;
    g_cache_sel = sel;
    g_cache_sig = sig;
    status.arena_quest_count = arena_n;
}

static uint32_t *hook_cat_get(uint32_t sel, uint32_t slot) {
    if (slot == CAT_SLOT_ARENA) {
        refresh_category_cache(sel);
        return g_arena_count > 0 ? g_arena_ids : NULL;
    }
    if (slot >= 11u && slot <= 14u) {
        refresh_category_cache(sel);
        if (g_arena_count > 0) {
            return g_filtered_ids[slot - 11u];
        }
    }
    if (!valid((uintptr_t)orig_cat_get, 4)) return NULL;
    return ((CatGetFn)orig_cat_get)(sel, slot);
}

static uint32_t hook_cat_count(uint32_t sel, uint32_t slot) {
    if (slot == CAT_SLOT_ARENA) {
        refresh_category_cache(sel);
        return (uint32_t)g_arena_count;
    }
    if (slot >= 11u && slot <= 14u) {
        refresh_category_cache(sel);
        if (g_arena_count > 0) {
            return (uint32_t)g_filtered_counts[slot - 11u];
        }
    }
    if (!valid((uintptr_t)orig_cat_count, 4)) return 0;
    return ((CatCountFn)orig_cat_count)(sel, slot);
}

/* ============================================================================
 * Part 3: Native G-Rank Star Menu Row Injection (Directly Below G★4)
 * ============================================================================ */

typedef void (*CursorInitFn)(uint32_t cursor_obj, uint32_t count, uint32_t cols, uint32_t mode);
typedef uint32_t (*IsClearedFn)(uint32_t clear_flags_ptr, uint32_t qid);
typedef uint32_t (*IsUnlockedFn)(uint32_t qid, uint32_t a1, uint32_t a2);
typedef void (*StarMenuBuildFn)(uint32_t ui, uint32_t work, uint32_t reset_cursor);
typedef uint32_t (*StarValidateFn)(uint32_t ui, uint32_t work, uint32_t star_id);

static uint8_t compute_arena_clear_stamp(void) {
    if (g_arena_count == 0) return 0;
    uint32_t save = instance(G_SAVE, 0x500);
    if (!save) return 0;
    IsClearedFn is_cleared = (IsClearedFn)addr(FN_IS_QUEST_CLEARED);
    IsUnlockedFn is_unlocked = (IsUnlockedFn)addr(FN_IS_QUEST_UNLOCKED);

    uint32_t cleared = 0;
    uint32_t locked = 0;
    for (uint16_t i = 0; i < g_arena_count; ++i) {
        uint32_t qid = g_arena_ids[i];
        if (is_cleared(save + 0x42cu, qid) == 1u) {
            cleared++;
        } else if (is_unlocked(qid, 0xffu, 0u) == 0u) {
            locked++;
        }
    }
    if (cleared == g_arena_count) return 2u;                  /* Gold CLEAR */
    if (cleared > 0 && cleared == (g_arena_count - locked)) return 1u; /* Silver CLEAR */
    return 0u;
}

static void hook_star_menu_build(uint32_t ui, uint32_t work, uint32_t reset_cursor) {
    g_grank_arena_injected = false;
    if (!valid((uintptr_t)orig_star_menu_build, 4)) return;
    ((StarMenuBuildFn)orig_star_menu_build)(ui, work, reset_cursor);

    if (!valid(ui, 0x1400) || !valid(work, 0x1180)) return;
    if (byte(work, 0x59) != 4u) return; /* Only Hub G-Rank (G★1..G★4) */

    uint32_t sel = instance(G_SELECTOR, 0x80);
    if (sel) refresh_category_cache(sel);
    if (g_arena_count == 0) return;

    uint8_t count = byte(work, 0x60);
    if (count == 0 || count >= 8u) return;

    /* Find the slot immediately after G★4 (or after the highest G★ star row <= 0x0d) */
    uint8_t insert_pos = 0;
    for (uint8_t i = 0; i < count; ++i) {
        uint8_t sid = byte(work, 0x61u + i);
        if (sid <= 0x0du) {
            insert_pos = (uint8_t)(i + 1u);
        }
    }
    if (insert_pos == 0 || insert_pos > count) return;

    /* Shift trailing rows (Urgent 0x10 / Prowler 0x0f) down by 1 */
    for (int j = (int)count - 1; j >= (int)insert_pos; --j) {
        write_byte(work, 0x61u + (uint32_t)(j + 1), byte(work, 0x61u + (uint32_t)j));
        write_byte(work, 0x115cu + (uint32_t)(j + 1), byte(work, 0x115cu + (uint32_t)j));
    }

    write_byte(work, 0x61u + insert_pos, STAR_ID_ARENA);
    write_byte(work, 0x115cu + insert_pos, compute_arena_clear_stamp());
    uint8_t new_count = (uint8_t)(count + 1u);
    write_byte(work, 0x60u, new_count);

    /* Re-initialize the native cursor controller for the expanded row count */
    ((CursorInitFn)addr(FN_CURSOR_INIT))(ui + 0x1370u, (uint32_t)new_count, 1u, 0u);

    uint8_t page_sz = byte(ui, 0x137eu);
    uint8_t saved_idx = byte(work, 0x1178u);
    if (saved_idx >= new_count) {
        saved_idx = (uint8_t)(new_count - 1u);
        write_byte(work, 0x1178u, saved_idx);
    }
    if (page_sz > 0) {
        uint16_t page = (uint16_t)(saved_idx / page_sz);
        uint8_t row = (uint8_t)(saved_idx % page_sz);
        write_half(ui, 0x1380u, page);
        write_byte(ui, 0x137du, row);
    }

    g_grank_arena_injected = true;
}

static uint32_t hook_star_validate(uint32_t ui, uint32_t work, uint32_t star_id) {
    if (star_id == STAR_ID_ARENA) {
        uint32_t sel = instance(G_SELECTOR, 0x80);
        if (sel) refresh_category_cache(sel);
        return (g_arena_count > 0) ? 1u : 0u;
    }
    if (!valid((uintptr_t)orig_star_validate, 4)) return 0;
    return ((StarValidateFn)orig_star_validate)(ui, work, star_id);
}

/* ============================================================================
 * Part 4: Native MHGU Panel Drawing (Star Menu Row + Quest List Header)
 * ============================================================================ */

typedef void (*PanelSetVisibleFn)(uint32_t panel, uint32_t widget, uint32_t visible);
typedef void (*PanelSetParamFn)(uint32_t panel, uint32_t widget, uint32_t param, uint32_t val);
typedef void (*PanelSetAnimFn)(uint32_t panel, uint32_t widget, uint32_t anim_id);
typedef void (*PanelSetTextFn)(uint32_t panel, uint32_t widget, uint32_t slot, const char *text);
typedef const char *(*MsgGetFn)(uint32_t msg_mgr, uint32_t group, uint32_t index);
typedef void (*StarPanelDrawFn)(uint32_t panel, uint32_t cursor_idx, uint32_t is_village,
                                uint32_t first_star, uint32_t end_star,
                                const uint8_t *clear_stamps, uint32_t has_urgent);
typedef void (*QuestListDisplayFn)(uint32_t list_ui, uint32_t work);

/* MHGU main binary uses hardfp (float arg #1 in s0), while Forge NROs compile
 * with softfp. Pass IEEE-754 bits directly into s0 via inline ARM asm. */
static void call_gui_set_slide(uint32_t gui, uint32_t widget_id, uint32_t f32_bits) {
    if (!valid(gui, 0x30)) return;
    register uint32_t r0 __asm__("r0") = gui;
    register uint32_t r1 __asm__("r1") = widget_id;
    register uint32_t r2 __asm__("r2") = f32_bits;
    register uint32_t r3 __asm__("r3") = addr(FN_GUI_SET_SLIDE);
    __asm__ volatile(
        "vmov s0, r2\n\t"
        "blx r3\n\t"
        : "+r"(r0), "+r"(r1), "+r"(r2)
        : "r"(r3)
        : "r12", "lr", "s0", "s1", "s2", "s3", "memory", "cc");
}

static void draw_special_star_row(uint32_t panel, uint32_t row_idx, uint32_t cursor_idx,
                                  uint32_t anim_id, const char *label, uint8_t clear_stamp) {
    if (row_idx >= 8u) return;
    PanelSetVisibleFn set_vis  = (PanelSetVisibleFn)addr(FN_PANEL_SET_VISIBLE);
    PanelSetParamFn   set_par  = (PanelSetParamFn)addr(FN_PANEL_SET_PARAM);
    PanelSetAnimFn    set_anim = (PanelSetAnimFn)addr(FN_PANEL_SET_ANIM);
    PanelSetTextFn    set_text = (PanelSetTextFn)addr(FN_PANEL_SET_TEXT);

    uint32_t w  = kStarRowWidgets[row_idx];
    uint32_t cw = kClearStampWidgets[row_idx];
    uint32_t gui = word(panel, 0x24);
    uint32_t is_sel = (row_idx == cursor_idx) ? 1u : 0u;

    /* Clear stamp icon on this row (if any) */
    if (clear_stamp == 1u || clear_stamp == 2u) {
        set_vis(panel, cw, 1u);
        set_anim(panel, cw, 0x0f4241u + (clear_stamp == 2u ? 0x1bu : 0x1au));
        set_par(panel, cw, 2u, is_sel ? 0u : 1u);
    } else {
        set_vis(panel, cw, 0u);
    }

    set_vis(panel, w, 1u);
    set_anim(panel, w, anim_id);
    set_par(panel, w, 2u, 0u);
    if (label) {
        set_text(panel, w, 4u, label);
    }
    set_par(panel, w, 7u, is_sel ? 0u : 1u);
    /* -32.0f = 0xC2000000u when selected, 0.0f = 0x00000000u otherwise */
    call_gui_set_slide(gui, w, is_sel ? 0xC2000000u : 0x00000000u);
}

static void hook_star_panel_draw(uint32_t panel, uint32_t cursor_idx, uint32_t is_village,
                                 uint32_t first_star, uint32_t end_star,
                                 const uint8_t *clear_stamps, uint32_t has_urgent) {
    if (!valid((uintptr_t)orig_star_panel_draw, 4)) return;
    ((StarPanelDrawFn)orig_star_panel_draw)(panel, cursor_idx, is_village,
                                            first_star, end_star,
                                            clear_stamps, has_urgent);

    /* Only patch the Hub G-Rank Star Menu (first_star == 10 = G★1) */
    if (!g_grank_arena_injected || is_village != 0 || first_star != 10u ||
        end_star <= first_star || !valid(panel, 0x28)) return;

    uint32_t r = end_star - first_star; /* 4 when G★1..G★4 are unlocked */
    if (r >= 8u) return;

    uint8_t arena_stamp = (valid((uintptr_t)clear_stamps, 8u)) ? clear_stamps[r] : 0u;
    /* Row directly below G★4: "禁足地斗技场" */
    draw_special_star_row(panel, r, cursor_idx, 0x0f4241u + 6u, kArenaMenuLabel, arena_stamp);
    r++;

    uint32_t msg_mgr = instance(G_MSG, 0x60);
    MsgGetFn msg_get = (MsgGetFn)addr(FN_MSG_GET);

    /* Shifted Urgent row (if present) */
    if (has_urgent == 1u && r < 8u) {
        const char *urgent_txt = msg_mgr ? msg_get(msg_mgr, 1u, 0xau) : NULL;
        draw_special_star_row(panel, r, cursor_idx, 0x0f4241u + 2u, urgent_txt, 0u);
        r++;
    }

    /* Shifted Hub Prowler row */
    if (r < 8u) {
        const char *prowler_txt = msg_mgr ? msg_get(msg_mgr, 1u, 0xbu) : NULL;
        draw_special_star_row(panel, r, cursor_idx, 0x0f4241u + 6u, prowler_txt, 0u);
        r++;
    }

    /* Hide any remaining unused rows up to 7 */
    PanelSetVisibleFn set_vis = (PanelSetVisibleFn)addr(FN_PANEL_SET_VISIBLE);
    while (r < 8u) {
        set_vis(panel, kStarRowWidgets[r], 0u);
        set_vis(panel, kClearStampWidgets[r], 0u);
        r++;
    }
}

static void hook_quest_list_display(uint32_t list_ui, uint32_t work) {
    if (!valid((uintptr_t)orig_quest_list_display, 4)) return;

    if (valid(list_ui, 0x58) && valid(work, 0x80) && byte(work, 7) == STAR_ID_ARENA) {
        /* Temporarily switch work[7] to 0x0f so 0x74d614 uses the safe text-only
         * banner template (table[0x0f] = 0x10), then overwrite widget 0x0f text. */
        write_byte(work, 7u, 0x0fu);
        ((QuestListDisplayFn)orig_quest_list_display)(list_ui, work);
        write_byte(work, 7u, STAR_ID_ARENA);

        uint32_t panel = word(list_ui, 0x54);
        if (valid(panel, 0x28)) {
            ((PanelSetTextFn)addr(FN_PANEL_SET_TEXT))(panel, 0x0fu, 4u, kArenaMenuLabel);
        }
        return;
    }

    ((QuestListDisplayFn)orig_quest_list_display)(list_ui, work);
}

/* ============================================================================
 * Lifecycle & Status API
 * ============================================================================ */

bool arena_backend_init(void) {
    if (initialized) return status.ready;
    initialized = true;
    status.bgm_enabled = true;
    text_base = forge_mem_getMainTextAddr();

    if (!valid(text_base, G_MSG - MHGU_MAIN_BASE + 4) ||
        !signature(FN_RESOLVE_BGM, 0xe92d41f0u, 0xe1d140b0u)) {
        copy_str(status.status_text, sizeof(status.status_text), "MHGU 1.4.0 版本校验失败");
        return false;
    }

    forge_hook_create((void *)addr(FN_RESOLVE_BGM), (void *)hook_resolve_bgm, &orig_resolve_bgm);
    status.ready = valid((uintptr_t)orig_resolve_bgm, 4);

    /* Verify all native Quest Counter signatures before installing menu hooks */
    bool counter_sigs_ok =
        signature(FN_CATEGORY_GET,       0xe1a02000u, 0xe3a00000u) &&
        signature(FN_CATEGORY_COUNT,     0xe0800081u, 0xe1d003b8u) &&
        signature(FN_STAR_MENU_BUILD,    0xe92d4ff0u, 0xe24dd024u) &&
        signature(FN_STAR_VALIDATE,      0xe92d4ff0u, 0xe24dd004u) &&
        signature(FN_STAR_PANEL_DRAW,    0xe92d4ff0u, 0xe24dd004u) &&
        signature(FN_QUEST_LIST_DISPLAY, 0xe92d4ff0u, 0xe24dd06cu) &&
        signature(FN_CURSOR_INIT,        0xe92d4800u, 0xe3530001u) &&
        signature(FN_IS_QUEST_CLEARED,   0xe92d41f0u, 0xe1a08000u) &&
        signature(FN_IS_QUEST_UNLOCKED,  0xe92d4830u, 0xe1a05002u) &&
        signature(FN_PANEL_SET_VISIBLE,  0xe5900024u, 0xeaff5c24u) &&
        signature(FN_PANEL_SET_PARAM,    0xe5900024u, 0xeaff5c3du) &&
        signature(FN_PANEL_SET_ANIM,     0xe59f3014u, 0xe79f3003u) &&
        signature(FN_PANEL_SET_TEXT,     0xe92d4070u, 0xe1a06000u) &&
        signature(FN_GUI_SET_SLIDE,      0xe5902298u, 0xe1520001u) &&
        signature(FN_MSG_GET,            0xe590005cu, 0xe5900004u);

    if (status.ready && counter_sigs_ok) {
        forge_hook_create((void *)addr(FN_CATEGORY_GET),       (void *)hook_cat_get,            &orig_cat_get);
        forge_hook_create((void *)addr(FN_CATEGORY_COUNT),     (void *)hook_cat_count,          &orig_cat_count);
        forge_hook_create((void *)addr(FN_STAR_MENU_BUILD),    (void *)hook_star_menu_build,    &orig_star_menu_build);
        forge_hook_create((void *)addr(FN_STAR_VALIDATE),      (void *)hook_star_validate,      &orig_star_validate);
        forge_hook_create((void *)addr(FN_STAR_PANEL_DRAW),    (void *)hook_star_panel_draw,    &orig_star_panel_draw);
        forge_hook_create((void *)addr(FN_QUEST_LIST_DISPLAY), (void *)hook_quest_list_display, &orig_quest_list_display);

        status.native_menu_ready =
            valid((uintptr_t)orig_cat_get, 4) &&
            valid((uintptr_t)orig_cat_count, 4) &&
            valid((uintptr_t)orig_star_menu_build, 4) &&
            valid((uintptr_t)orig_star_validate, 4) &&
            valid((uintptr_t)orig_star_panel_draw, 4) &&
            valid((uintptr_t)orig_quest_list_display, 4);
    }

    if (status.ready && status.native_menu_ready) {
        copy_str(status.status_text, sizeof(status.status_text), "原生G★4下方菜单与怪物BGM已就绪");
    } else if (status.ready) {
        copy_str(status.status_text, sizeof(status.status_text), "怪物BGM已就绪，柜台菜单挂钩失败");
    } else {
        copy_str(status.status_text, sizeof(status.status_text), "禁足地插件挂钩失败");
    }
    return status.ready;
}

void arena_backend_update(float dt) {
    (void)dt;
    if (!status.ready) return;

    uint32_t gc  = instance(G_CONTROL, 0x4e);
    uint32_t sq  = instance(G_QUEST, 0xe4);
    uint32_t sel = instance(G_SELECTOR, 0xd6c);

    if (status.native_menu_ready && sel) {
        refresh_category_cache(sel);
    }

    status.in_quest = sq && byte(sq, 0x50) == 2u;
    const ArenaQuestEntry *active = active_arena_hunt(gc, sq);
    status.in_arena_quest = active != NULL;
    status.active_monster_code = active ? active->monster_code : 0u;
    status.active_bgm_id = active ? current_bgm(gc) : 0u;
    status.active_quest_id = status.in_quest ? word(sq, 0xe0) : (sel ? word(sel, 0xd68) : 0u);
}

void arena_backend_get_status(ArenaBackendStatus *out) {
    if (!valid((uintptr_t)out, sizeof(*out))) return;
    volatile uint8_t *dst = (volatile uint8_t *)out;
    const uint8_t *src = (const uint8_t *)&status;
    for (size_t i = 0; i < sizeof(status); ++i) dst[i] = src[i];
}

void arena_backend_set_bgm_enabled(bool enabled) {
    status.bgm_enabled = enabled;
    if (!enabled) status.active_bgm_id = 0;
}
