#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FORGE_EXPORT __attribute__((visibility("default")))

/* Forge plugin init param passed to forge_onLoad(PluginInitParam *param) */
typedef struct PluginInitParam {
    uint16_t major;
    uint16_t minor;
    uint16_t patch;
    char name[64];
} PluginInitParam;

/* Returned by value from forge_hook_create (hidden r0 struct return on ARM32 EABI, 24 bytes) */
typedef struct ForgeHook {
    void *target;
    void *detour;
    void *original;
    void *context;
    void *context_cell;
    uint8_t has_context;
    uint8_t _pad[3];
} ForgeHook;

/* Forge log levels: 0=DEBUG, 1=INFO, 2=WARN, 3=ERROR */
enum {
    FORGE_LOG_DEBUG = 0,
    FORGE_LOG_INFO  = 1,
    FORGE_LOG_WARN  = 2,
    FORGE_LOG_ERROR = 3
};

/* Switch nn::hid::NpadButton bit indices for forge_input_isDown / isPressed / isReleased */
enum {
    FORGE_BTN_A      = 0,
    FORGE_BTN_B      = 1,
    FORGE_BTN_X      = 2,
    FORGE_BTN_Y      = 3,
    FORGE_BTN_LSTICK = 4,
    FORGE_BTN_RSTICK = 5,
    FORGE_BTN_L      = 6,
    FORGE_BTN_R      = 7,
    FORGE_BTN_ZL     = 8,
    FORGE_BTN_ZR     = 9,
    FORGE_BTN_PLUS   = 10,
    FORGE_BTN_MINUS  = 11,
    FORGE_BTN_LEFT   = 12,
    FORGE_BTN_UP     = 13,
    FORGE_BTN_RIGHT  = 14,
    FORGE_BTN_DOWN   = 15
};

/* Standard Forge 2.0.0 API (available on both Switch/emulators and MHGURecomp) */
extern uint32_t forge_mem_getMainTextAddr(void);
extern uint32_t forge_mem_getMainRodataAddr(void);
extern uint32_t forge_mem_getMainDataAddr(void);
extern uint32_t forge_mem_getMainBssAddr(void);
extern uint32_t forge_mem_getMainHeapAddr(void);

extern ForgeHook forge_hook_create(void *target, void *detour, void **original);
extern void forge_log(int level, const char *fmt, ...);
extern int  forge_log_getLevel(void);

extern void *forge_singleton_getInstanceByName(const char *name);
extern void *forge_singleton_getInstanceById(uint32_t id);

extern bool forge_input_isDown(uint32_t btn);
extern bool forge_input_isPressed(uint32_t btn);
extern bool forge_input_isReleased(uint32_t btn);
extern bool forge_input_isConnected(void);
extern bool forge_input_getTouch(float *x, float *y);
extern bool forge_input_isKeyDown(uint32_t scancode);
extern bool forge_input_isKeyPressed(uint32_t scancode);

extern bool forge_graphics_isMenuVisible(void);

extern bool forge_fs_fileExists(const char *path);
extern bool forge_fs_openFile(const char *path, uint32_t mode, uint32_t *outHandle);
extern bool forge_fs_getFileSize(uint32_t handle, int64_t *outSize);
extern bool forge_fs_readFile(uint32_t handle, int64_t offset, void *buffer, size_t size);
extern void forge_fs_closeFile(uint32_t handle);

/* Recomp-only extras: MUST be declared weak and checked before calling (per modmaker-guidance.md) */
extern bool forge_input_getMouse(float *x, float *y, uint32_t *buttons) __attribute__((weak));
extern void forge_input_setMouseFree(bool free_mouse) __attribute__((weak));
extern bool forge_graphics_isMenuOpen(void) __attribute__((weak));

/* Standard helper macro: convert MHGURecomp-relative address (written for base 0x200000) to live address */
#define MHGU_MAIN_BASE 0x200000u
static inline uint32_t mhgu_addr(uint32_t text_base, uint32_t recomp_addr) {
    return text_base + (recomp_addr - MHGU_MAIN_BASE);
}

#ifdef __cplusplus
}
#endif
