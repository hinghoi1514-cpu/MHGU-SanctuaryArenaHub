#include "shared/forge_sdk.h"
#include "shared/mod_shared.h"

static void copy_name(char *dst, const char *src, int cap) {
    int i = 0;
    while (src[i] && i < cap - 1) { dst[i] = src[i]; i++; }
    dst[i] = '\0';
}

FORGE_EXPORT void forge_onLoad(PluginInitParam *param) {
    if (!param) return;
    param->major = 2;
    param->minor = 0;
    param->patch = 0;
    copy_name(param->name, "Sanctuary Arena Hub & BGM", sizeof(param->name));
}

FORGE_EXPORT void forge_onInit(void) {
    bool ok = arena_backend_init();
    forge_log(FORGE_LOG_INFO, "[SanctuaryArenaHub] init complete (backend=%d)", ok ? 1 : 0);
}

FORGE_EXPORT void forge_onUpdate(float dt) {
    arena_backend_update(dt);
    arena_frontend_update(dt);
}

FORGE_EXPORT void forge_onImGuiInit(void *ctx, void *alloc, void *free_fn) {
    (void)alloc;
    (void)free_fn;
    arena_frontend_init(ctx);
}

FORGE_EXPORT void forge_onImGuiRender(void) {
    arena_frontend_render_settings();
}

FORGE_EXPORT void forge_onImGuiFreeRender(void) {
    arena_frontend_render_overlay();
}
