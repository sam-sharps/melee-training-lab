/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "native_chrome.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <SDL3/SDL.h>
#include <atomic>
#include <string>

namespace {
constexpr UINT command_base = 0x6d00;
HWND window;
HMENU menu, previous_menu;
WNDPROC previous_proc;
PcNativeChromeState state{};
std::atomic<unsigned> pending{0};
std::atomic<bool> tracking{false};
void (*tracking_callback)(bool) = nullptr;
bool mnemonics_changed = false, had_mnemonics_hint = false;
std::string previous_mnemonics_hint;
void menu_mnemonics(bool enabled) {
    constexpr auto hint = SDL_HINT_WINDOWS_ENABLE_MENU_MNEMONICS;
    if (enabled) {
        if (mnemonics_changed || SDL_GetHintBoolean(hint, false)) return;
        const char* previous = SDL_GetHint(hint);
        had_mnemonics_hint = previous != nullptr;
        previous_mnemonics_hint = previous ? previous : "";
        // Normal priority deliberately respects an explicit environment or
        // higher-priority application override. Do not enable mnemonic beeps
        // while fullscreen has no menu bar.
        mnemonics_changed = SDL_SetHint(hint, "1");
    } else if (mnemonics_changed) {
        const char* current = SDL_GetHint(hint);
        // Do not undo a different value installed by another owner meanwhile.
        if (current && std::string(current) == "1") {
            if (had_mnemonics_hint) SDL_SetHint(hint, previous_mnemonics_hint.c_str());
            else SDL_ResetHint(hint);
        }
        mnemonics_changed = false;
        had_mnemonics_hint = false;
        previous_mnemonics_hint.clear();
    }
}
void track(bool value) {
    if (tracking.exchange(value) != value && tracking_callback) tracking_callback(value);
}
bool known_action(unsigned action) {
    return action && !(action & (action - 1)) && action <= PC_NATIVE_DETAILS;
}
LRESULT CALLBACK menu_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_COMMAND && !lparam && HIWORD(wparam) == 0) {
        const unsigned action = LOWORD(wparam) - command_base;
        if (known_action(action)) { pending.fetch_or(action); return 0; }
    }
    if (message == WM_ENTERMENULOOP) track(true);
    else if (message == WM_EXITMENULOOP) track(false);
    // Preserve every SDL focus, resize, DPI, keyboard and fullscreen message.
    const LRESULT result = CallWindowProcW(previous_proc, hwnd, message, wparam, lparam);
    if (message == WM_NCDESTROY) { window = nullptr; track(false); }
    return result;
}
void add(HMENU target, const wchar_t* title, unsigned action) {
    AppendMenuW(target, MF_STRING, command_base + action, title);
}
void check(unsigned action, bool value) {
    CheckMenuItem(menu, command_base + action, MF_BYCOMMAND | (value ? MF_CHECKED : MF_UNCHECKED));
}
void enable(unsigned action, bool value) {
    EnableMenuItem(menu, command_base + action, MF_BYCOMMAND | (value ? MF_ENABLED : MF_GRAYED));
}
}
extern "C" bool pc_native_chrome_init(SDL_Window* sdl_window) {
    if (!sdl_window) return false;
    if (window) return true;
    HWND native = static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(sdl_window),
        SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (!native || GetWindowThreadProcessId(native, nullptr) != GetCurrentThreadId()) return false;
    HMENU root = CreateMenu(), game = CreatePopupMenu(), diagnostics = CreatePopupMenu();
    if (!root || !game || !diagnostics) {
        if (root) DestroyMenu(root); if (game) DestroyMenu(game); if (diagnostics) DestroyMenu(diagnostics);
        return false;
    }
    add(game, L"Settings…\tF1", PC_NATIVE_SETTINGS);
    add(game, L"Full Screen\tAlt+Enter", PC_NATIVE_FULLSCREEN);
    AppendMenuW(game, MF_SEPARATOR, 0, nullptr); add(game, L"Stop Game", PC_NATIVE_STOP);
    add(diagnostics, L"Connection quality", PC_NATIVE_QUALITY);
    add(diagnostics, L"Compact counters", PC_NATIVE_COMPACT);
    add(diagnostics, L"Internet check", PC_NATIVE_INTERNET);
    AppendMenuW(diagnostics, MF_SEPARATOR, 0, nullptr); add(diagnostics, L"Inspect match history…", PC_NATIVE_DETAILS);
    AppendMenuW(root, MF_POPUP, reinterpret_cast<UINT_PTR>(game), L"&Game");
    AppendMenuW(root, MF_POPUP, reinterpret_cast<UINT_PTR>(diagnostics), L"&Diagnostics");
    previous_menu = GetMenu(native);
    SetLastError(0);
    previous_proc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(native, GWLP_WNDPROC,
        reinterpret_cast<LONG_PTR>(menu_proc)));
    if (!previous_proc && GetLastError()) { DestroyMenu(root); previous_menu = nullptr; return false; }
    window = native; menu = root;
    if (!SetMenu(window, menu)) { pc_native_chrome_shutdown(); return false; }
    menu_mnemonics(true);
    DrawMenuBar(window);
    return true;
}
extern "C" void pc_native_chrome_update(const PcNativeChromeState* next) {
    if (!next || !window || GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId()) return;
    const bool changed = state.game_active != next->game_active || state.fullscreen != next->fullscreen ||
        state.quality_visible != next->quality_visible || state.compact_visible != next->compact_visible ||
        state.internet_enabled != next->internet_enabled;
    const bool visibility_changed = state.fullscreen != next->fullscreen;
    state = *next;
    if (!changed) return;
    check(PC_NATIVE_QUALITY, state.quality_visible); check(PC_NATIVE_COMPACT, state.compact_visible);
    check(PC_NATIVE_INTERNET, state.internet_enabled);
    enable(PC_NATIVE_SETTINGS, state.game_active); enable(PC_NATIVE_QUALITY, state.game_active);
    enable(PC_NATIVE_COMPACT, state.game_active); enable(PC_NATIVE_DETAILS, state.game_active);
    enable(PC_NATIVE_STOP, state.game_active);
    ModifyMenuW(menu, command_base + PC_NATIVE_FULLSCREEN, MF_BYCOMMAND | MF_STRING,
        command_base + PC_NATIVE_FULLSCREEN, state.fullscreen ? L"Exit Full Screen\tAlt+Enter" : L"Full Screen\tAlt+Enter");
    if (visibility_changed && SetMenu(window, state.fullscreen ? nullptr : menu))
        menu_mnemonics(!state.fullscreen);
    DrawMenuBar(window);
}
extern "C" unsigned pc_native_chrome_take_actions(void) { return pending.exchange(0); }
extern "C" bool pc_native_chrome_tracking(void) { return tracking.load(); }
extern "C" void pc_native_chrome_set_tracking_callback(void (*callback)(bool)) { tracking_callback = callback; }
extern "C" void pc_native_chrome_shutdown(void) {
    track(false);
    menu_mnemonics(false);
    if (window && IsWindow(window)) {
        if (reinterpret_cast<WNDPROC>(GetWindowLongPtrW(window, GWLP_WNDPROC)) == menu_proc)
            SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(previous_proc));
        if (GetMenu(window) == menu || !GetMenu(window)) { SetMenu(window, previous_menu); DrawMenuBar(window); }
    }
    if (menu) DestroyMenu(menu);
    window = nullptr; menu = previous_menu = nullptr; previous_proc = nullptr;
    pending.store(0); tracking_callback = nullptr; state = {};
}
