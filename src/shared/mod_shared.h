#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Shared Contract between Backend (GPT-6.3-Astra) and Frontend (Gemini)
 * ============================================================================ */

/* ---- Damage Numbers Mod Shared Types ---- */

typedef enum DamageHitKind {
    DMG_KIND_PHYSICAL = 0, /* Cut / Impact / Shot (hitzone-dependent) */
    DMG_KIND_FIXED    = 1, /* Gunlance shell, CB impact phial, barrel bomb, crag, blast, etc. */
    DMG_KIND_STATUS   = 2  /* Poison / indirect / unknown */
} DamageHitKind;

typedef enum DamagePhysType {
    DMG_PHYS_NONE   = 0,
    DMG_PHYS_CUT    = 1,
    DMG_PHYS_IMPACT = 2,
    DMG_PHYS_SHOT   = 3
} DamagePhysType;

typedef enum DamageCritType {
    DMG_CRIT_NEGATIVE = -1, /* Feeble hit (negative affinity) */
    DMG_CRIT_NONE     =  0, /* Normal non-crit */
    DMG_CRIT_POSITIVE =  1  /* Critical hit (positive affinity) */
} DamageCritType;

typedef enum DamageSourceKind {
    DMG_SRC_LOCAL_PLAYER = 0,
    DMG_SRC_OTHER_PLAYER = 1,
    DMG_SRC_PALICO       = 2,
    DMG_SRC_OTHER        = 3
} DamageSourceKind;

typedef enum DamageEventFlags {
    DMG_FLAG_NONE           = 0,
    DMG_FLAG_HAS_IMPACT_POS = 1 << 0, /* 3D world pos came from exact hit collider contact point */
    DMG_FLAG_MULTI_HIT      = 1 << 1  /* Part of a rapid multi-hit burst on the same monster */
} DamageEventFlags;

typedef struct DamageEvent {
    int32_t  damage;              /* Final HP damage dealt (> 0) */
    float    world_x;             /* 3D world-space hit position */
    float    world_y;
    float    world_z;
    uint8_t  hitzone;             /* Hit part's effective physical hitzone (0..255) for phys_type */
    uint8_t  max_hitzone;         /* Dynamic max physical hitzone across all valid parts of this monster */
    uint8_t  hit_kind;            /* DamageHitKind */
    uint8_t  phys_type;           /* DamagePhysType */
    int8_t   crit_type;           /* DamageCritType (-1, 0, +1) */
    uint8_t  is_weakspot;         /* 1 if (hit_kind == DMG_KIND_FIXED) || (hitzone >= 45) */
    uint8_t  is_best_hz_crit;     /* 1 if crit==+1 && hit_kind==PHYSICAL && hitzone>=45 && hitzone==max_hitzone */
    uint8_t  source_kind;         /* DamageSourceKind */
    uint8_t  part_index;          /* Monster hitzone/part index */
    uint8_t  is_large_monster;    /* 1 for large monster, 0 for small monster */
    uint16_t monster_id;          /* Monster species ID (optional for debug) */
    uint32_t monster_ptr;         /* Guest pointer of target monster (for clustering same-monster hits) */
    uint32_t event_seq;           /* Monotonic published damage event sequence number */
    uint32_t impact_frame;        /* Backend frame index when the hit impact was captured */
    uint8_t  same_frame_idx;      /* 0,1,2... index among hits on the same monster in the same frame */
    uint8_t  burst_idx;           /* 0..15 sliding-window rapid hit index on the same monster (~0.40s) */
    uint8_t  commit_delay_frames; /* Backend frames elapsed between impact capture and HP commit */
    uint8_t  flags;               /* DamageEventFlags bitmask */
} DamageEvent;

typedef struct DamageTimingInfo {
    float    raw_dt;              /* Raw dt passed into forge_onUpdate(dt) */
    float    real_dt_sec;         /* Normalized elapsed seconds for this frame (verified against MHGU clock) */
    uint32_t game_frame;          /* Monotonic backend update frame counter */
    bool     game_paused;         /* True while quest/game simulation is paused */
    bool     in_quest;            /* True while actively in a hunt/quest camera */
} DamageTimingInfo;

typedef struct DamageBackendDebug {
    bool     hooks_installed;
    uint32_t total_hits_captured;
    uint32_t total_best_hz_crits;
    uint32_t last_damage;
    uint8_t  last_hitzone;
    uint8_t  last_max_hitzone;
    int8_t   last_crit;
    uint8_t  last_hit_kind;
    uint8_t  last_phys_type;
    bool     camera_valid;
    float    last_raw_dt;
    float    last_real_dt_sec;
    uint8_t  last_commit_delay;
    uint8_t  last_same_frame_idx;
    char     status_text[96];
} DamageBackendDebug;

/* Backend API implemented by src/backend/damage_backend.c */
bool dmg_backend_init(void);
void dmg_backend_update(float dt);
int  dmg_backend_pop_events(DamageEvent *out_buf, int max_count);
bool dmg_backend_project_world(float wx, float wy, float wz,
                               float display_w, float display_h,
                               float *out_sx, float *out_sy);
bool dmg_backend_project_world_ex(float wx, float wy, float wz,
                                  float display_w, float display_h,
                                  float *out_sx, float *out_sy,
                                  float *out_clip_w);
void dmg_backend_get_timing(DamageTimingInfo *out);
void dmg_backend_get_debug(DamageBackendDebug *out);

/* Frontend API implemented by src/frontend/damage_frontend.c */
void dmg_frontend_init(void *imgui_ctx);
void dmg_frontend_update(float dt);
void dmg_frontend_render_overlay(void); /* Called every frame in forge_onImGuiFreeRender */
void dmg_frontend_render_settings(void);/* Called in Forge menu forge_onImGuiRender */


/* ---- Quest Reward "Send All to Item Box" Shared Types ---- */

typedef enum RewardScreenState {
    REWARD_STATE_INACTIVE = 0,
    REWARD_STATE_MENU     = 2, /* 任务报酬 main menu (收取道具 / 送往道具箱 / 结束) */
    REWARD_STATE_GRID     = 4, /* 送往道具箱 reward box grid */
    REWARD_STATE_OTHER    = 99
} RewardScreenState;

typedef struct RewardBackendStatus {
    bool     hook_installed;
    bool     screen_active;       /* True while quest reward screen is updating this frame */
    uint32_t raw_state;           /* Raw state at screen+0x44 (2=menu, 4=grid) */
    uint32_t mode;                /* Screen mode 0..5 */
    int32_t  remaining_items;     /* Total non-empty slots remaining across all pages of current mode */
    bool     is_sending;          /* True while Send-All batch is running */
    int32_t  last_sent_count;     /* Items successfully sent in the last batch */
    int32_t  last_leftover_count; /* Items that could not be sent (box full / restricted) */
    uint32_t completed_seq;       /* Increments each time a Send-All batch finishes */
    char     status_text[96];
} RewardBackendStatus;

/* Backend API implemented by src/backend/reward_backend.c */
bool reward_backend_init(void);
void reward_backend_update(float dt);
void reward_backend_get_status(RewardBackendStatus *out);
bool reward_backend_trigger_send_all(void);

/* Post-hunt wait countdown skip (L3 + R3) implemented in src/backend/reward_backend.c */
typedef struct QuestSkipStatus {
    bool     hook_ready;
    bool     can_skip;           /* True ONLY during post-clear / post-capture countdown */
    bool     is_capture;         /* True for 20s capture wait, false for 60s slay wait */
    float    remaining_seconds;  /* Remaining countdown seconds (0 if unknown/inactive) */
    uint32_t skipped_seq;        /* Increments each time skip triggers cleanly */
    char     status_text[64];
} QuestSkipStatus;

void quest_skip_get_status(QuestSkipStatus *out);
bool quest_skip_trigger(void);

/* Frontend API implemented by src/frontend/reward_frontend.c */
void reward_frontend_init(void *imgui_ctx);
void reward_frontend_update(float dt);
void reward_frontend_render_overlay(void);
void reward_frontend_render_settings(void);


/* ---- Rise-Style Full-Sharpness Sword HUD Shared Types ---- */

typedef struct SharpnessState {
    bool     ready;
    bool     visible;              /* True only in hunt/quest with a melee weapon & HUD visible */
    uint8_t  weapon_id;            /* 0..15 */
    uint8_t  current_tier;         /* 0=Red, 1=Orange, 2=Yellow, 3=Green, 4=Blue, 5=White, 6=Purple */
    uint16_t current_value;        /* Current sharpness points (0..max_value) */
    uint16_t max_value;            /* Total sharpness capacity (e.g. 250..400) */
    uint16_t tier_ends[7];         /* Cumulative end index for each tier 0..6 */
    uint16_t tier_remaining;       /* Remaining hits in the current color tier before drop */
    float    protective_polish_sec;/* >0 when Protective Polish (刚刃研磨) is active */
    char     status_text[64];
} SharpnessState;

/* Backend API implemented by src/backend/sharpness_backend.c */
bool sharp_backend_init(void);
void sharp_backend_update(float dt);
void sharp_backend_get_state(SharpnessState *out);

/* Frontend API implemented by src/frontend/sharpness_frontend.c */
void sharp_frontend_init(void *imgui_ctx);
void sharp_frontend_update(float dt);
void sharp_frontend_render_overlay(void);
void sharp_frontend_render_settings(void);


/* ---- Sanctuary Arena Native Counter Menu (below G★4) + Monster BGM ---- */

typedef struct ArenaBackendStatus {
    bool     ready;
    bool     native_menu_ready;  /* True when native G★4 below-row hooks are active */
    bool     in_quest;           /* True when currently inside any quest */
    bool     in_arena_quest;     /* True when currently inside one of the 117 Sanctuary Arena quests */
    bool     bgm_enabled;        /* User toggle for monster-specific BGM */
    uint32_t arena_quest_count;  /* Loaded Sanctuary Arena quests routed into the native menu */
    uint32_t active_quest_id;    /* Currently active or posted quest number */
    uint16_t active_monster_code;/* em_id + 100 * sub_id */
    uint32_t active_bgm_id;      /* Currently playing BGM track ID (0 if default) */
    char     status_text[96];
} ArenaBackendStatus;

/* Backend API implemented by src/backend/arena_backend.c */
bool arena_backend_init(void);
void arena_backend_update(float dt);
void arena_backend_get_status(ArenaBackendStatus *out);
void arena_backend_set_bgm_enabled(bool enabled);

/* Frontend API implemented by src/frontend/arena_frontend.c */
void arena_frontend_init(void *imgui_ctx);
void arena_frontend_update(float dt);
void arena_frontend_render_overlay(void);
void arena_frontend_render_settings(void);

#ifdef __cplusplus
}
#endif
