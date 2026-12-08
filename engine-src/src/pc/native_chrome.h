/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef PC_NATIVE_CHROME_H
#define PC_NATIVE_CHROME_H
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
struct SDL_Window;
enum PcNativeChromeAction {
    PC_NATIVE_SETTINGS = 1u << 0,
    PC_NATIVE_QUALITY = 1u << 1,
    PC_NATIVE_COMPACT = 1u << 2,
    PC_NATIVE_INTERNET = 1u << 3,
    PC_NATIVE_FULLSCREEN = 1u << 4,
    PC_NATIVE_STOP = 1u << 5,
    PC_NATIVE_DETAILS = 1u << 6
};
typedef struct PcNativeChromeState {
    bool game_active, fullscreen, quality_visible, compact_visible, internet_enabled;
} PcNativeChromeState;
/* Call lifecycle/update on the SDL UI thread. Native callbacks only enqueue
 * actions. A false init leaves platform-neutral fallback chrome available. */
bool pc_native_chrome_init(struct SDL_Window* window);
void pc_native_chrome_update(const PcNativeChromeState* state);
unsigned pc_native_chrome_take_actions(void);
bool pc_native_chrome_tracking(void);
/* Native menus run a nested OS tracking loop. This optional callback runs on
 * the UI thread at its boundary so the existing timestamped neutral-input gate
 * can change immediately; it must not simulate, render or enter another menu. */
void pc_native_chrome_set_tracking_callback(void (*callback)(bool tracking));
/* Invoke before the SDL window/aurora is destroyed. Safe before init/repeated. */
void pc_native_chrome_shutdown(void);
#ifdef __cplusplus
}
#endif
#endif
