/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "native_chrome.h"
extern "C" bool pc_native_chrome_init(SDL_Window*) { return false; }
extern "C" void pc_native_chrome_update(const PcNativeChromeState*) {}
extern "C" unsigned pc_native_chrome_take_actions(void) { return 0; }
extern "C" bool pc_native_chrome_tracking(void) { return false; }
extern "C" void pc_native_chrome_set_tracking_callback(void (*)(bool)) {}
extern "C" void pc_native_chrome_shutdown(void) {}
