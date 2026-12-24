#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Minimal cimgui 1.92.8 C API matching MHGURecomp runtime/forge_imgui_thunks.inc
 * Compiled with ARM32 EABI softfp (-mfloat-abi=softfp)
 * ============================================================================ */

typedef uint32_t ImU32;
typedef int      ImGuiTreeNodeFlags;
typedef int      ImGuiSliderFlags;
typedef int      ImDrawFlags;

typedef struct ImVec2 {
    float x, y;
} ImVec2;

typedef struct ImVec4 {
    float x, y, z, w;
} ImVec4;

typedef struct ImDrawList  ImDrawList;
typedef struct ImFont      ImFont;
typedef struct ImFontAtlas ImFontAtlas;
typedef struct ImFontConfig ImFontConfig;

/* Minimal 32-bit guest layout of ImGuiIO verified against forge_imgui_thunks.inc mf_ImGuiIO */
typedef struct ImGuiIO_Guest {
    int32_t     ConfigFlags;              /* +0  */
    int32_t     BackendFlags;             /* +4  */
    ImVec2      DisplaySize;              /* +8  */
    ImVec2      DisplayFramebufferScale;  /* +16 */
    float       DeltaTime;                /* +24 */
    float       IniSavingRate;            /* +28 */
    const char *IniFilename;              /* +32 */
    const char *LogFilename;              /* +36 */
    void       *UserData;                 /* +40 */
    ImFontAtlas *Fonts;                   /* +44 */
    ImFont     *FontDefault;              /* +48 */
} ImGuiIO_Guest;

#define IM_COL32(R, G, B, A) \
    (((ImU32)(A) << 24) | ((ImU32)(B) << 16) | ((ImU32)(G) << 8) | ((ImU32)(R)))

/* Context & IO */
extern void          igSetCurrentContext(void *ctx);
extern ImGuiIO_Guest *igGetIO_Nil(void);
extern ImDrawList   *igGetForegroundDrawList_Nil(void);
extern ImDrawList   *igGetBackgroundDrawList_Nil(void);
extern ImFont       *igGetFont(void);
extern float         igGetFontSize(void);
extern ImVec2        igCalcTextSize(const char *text, const char *text_end,
                                    bool hide_text_after_double_hash, float wrap_width);

/* DrawList primitives (every signature verified against forge_imgui_thunks.inc) */
extern void ImDrawList_AddLine(ImDrawList *self, ImVec2 p1, ImVec2 p2, ImU32 col, float thickness);
extern void ImDrawList_AddRectFilled(ImDrawList *self, ImVec2 p_min, ImVec2 p_max,
                                     ImU32 col, float rounding, ImDrawFlags flags);
extern void ImDrawList_AddRectFilledMultiColor(ImDrawList *self, ImVec2 p_min, ImVec2 p_max,
                                               ImU32 col_upr_left, ImU32 col_upr_right,
                                               ImU32 col_bot_right, ImU32 col_bot_left);
extern void ImDrawList_AddQuadFilled(ImDrawList *self, ImVec2 p1, ImVec2 p2, ImVec2 p3, ImVec2 p4, ImU32 col);
extern void ImDrawList_AddTriangleFilled(ImDrawList *self, ImVec2 p1, ImVec2 p2, ImVec2 p3, ImU32 col);
extern void ImDrawList_AddCircle(ImDrawList *self, ImVec2 center, float radius, ImU32 col,
                                 int num_segments, float thickness);
extern void ImDrawList_AddCircleFilled(ImDrawList *self, ImVec2 center, float radius,
                                       ImU32 col, int num_segments);
extern void ImDrawList_AddText_Vec2(ImDrawList *self, ImVec2 pos, ImU32 col,
                                    const char *text_begin, const char *text_end);
extern void ImDrawList_AddText_FontPtr(ImDrawList *self, const ImFont *font, float font_size,
                                       ImVec2 pos, ImU32 col, const char *text_begin,
                                       const char *text_end, float wrap_width,
                                       const ImVec4 *cpu_fine_clip_rect);

/* Font loading */
extern ImFont *ImFontAtlas_AddFontFromFileTTF(ImFontAtlas *self, const char *filename,
                                              float size_pixels, const ImFontConfig *font_cfg,
                                              const uint16_t *glyph_ranges);

/* Settings menu widgets (used inside forge_onImGuiRender) */
extern void igText(const char *fmt, ...);
extern void igTextColored(ImVec4 col, const char *fmt, ...);
extern bool igCheckbox(const char *label, bool *v);
extern bool igSliderFloat(const char *label, float *v, float v_min, float v_max,
                          const char *format, ImGuiSliderFlags flags);
extern bool igSliderInt(const char *label, int *v, int v_min, int v_max,
                        const char *format, ImGuiSliderFlags flags);
extern bool igButton(const char *label, ImVec2 size);
extern void igSameLine(float offset_from_start_x, float spacing);
extern void igSeparator(void);
extern bool igCombo_Str(const char *label, int *current_item,
                        const char *items_separated_by_zeros, int popup_max_height_in_items);
extern bool igCollapsingHeader_TreeNodeFlags(const char *label, ImGuiTreeNodeFlags flags);

/* Windows & scrollable child regions (verified against forge_imgui_thunks.inc) */
extern bool igBegin(const char *name, bool *p_open, int flags);
extern void igEnd(void);
extern void igSetNextWindowPos(ImVec2 pos, int cond, ImVec2 pivot);
extern void igSetNextWindowSize(ImVec2 size, int cond);
extern bool igBeginChild_Str(const char *str_id, ImVec2 size, int child_flags, int window_flags);
extern void igEndChild(void);
extern bool igSelectable_Bool(const char *label, bool selected, int flags, ImVec2 size);
extern void igPushID_Int(int int_id);
extern void igPopID(void);

#ifdef __cplusplus
}
#endif
