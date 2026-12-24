#include "../shared/cimgui_min.h"
#include "../shared/forge_sdk.h"
#include "../shared/mod_shared.h"

/* ============================================================================
 * Sanctuary Arena Native G★4 Menu + Monster BGM Frontend
 *
 * ZERO extra floating buttons or popup menus — all 117 Sanctuary Arena quests
 * are integrated directly into MHGU's native G-Rank Quest Counter menu right
 * below G★4 ("禁足地斗技场"). This frontend only exposes a clean BGM toggle
 * and status diagnostics inside the Insert Forge settings menu.
 * ============================================================================ */

static bool g_bgm_enabled = true;

void arena_frontend_init(void *imgui_ctx) {
    if (imgui_ctx) igSetCurrentContext(imgui_ctx);
    arena_backend_set_bgm_enabled(g_bgm_enabled);
}

void arena_frontend_update(float dt) {
    (void)dt;
}

void arena_frontend_render_overlay(void) {
    /* Intentionally empty: no extra overlay button or popup menu. */
}

void arena_frontend_render_settings(void) {
    igTextColored((ImVec4){0.98f, 0.78f, 0.30f, 1.0f}, "禁足地斗技场 · 原生 G★4 下方菜单 & 怪物专属 BGM");
    igSeparator();

    if (igCheckbox("启用斗技场每个怪物的专属/地图战斗 BGM", &g_bgm_enabled)) {
        arena_backend_set_bgm_enabled(g_bgm_enabled);
    }

    igSeparator();
    ArenaBackendStatus st;
    arena_backend_get_status(&st);
    igText("原生菜单入口: %s | 已收纳斗技任务数: %u",
           st.native_menu_ready ? "已挂载 (G★4 下方「禁足地斗技场」)" : "未挂载",
           st.arena_quest_count);
    igText("斗技任务中: %s | 当前任务: %u | 怪物代码: %u | BGM ID: %u",
           st.in_arena_quest ? "是" : "否",
           st.active_quest_id, (unsigned)st.active_monster_code, st.active_bgm_id);
    if (st.status_text[0]) igText("诊断: %s", st.status_text);
}
