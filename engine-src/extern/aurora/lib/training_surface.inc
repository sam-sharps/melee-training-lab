// Included by Aurora's window implementation; no dependencies on game simulation.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifdef AURORA_ENABLE_GX
#include "gfx/pipeline_cache.hpp"
#endif
namespace {
HWND training_surface;
HWND training_parent;
HANDLE training_command_event;
int training_width, training_height;
bool training_paused_draw;
bool training_presented_once;
bool training_parked, training_current_shown, training_retained;
std::atomic<bool> training_muted{false};

struct TrainingPipelines {
  uint64_t misses, built;
  uint32_t pending;
};
TrainingPipelines training_pipelines() {
#ifdef AURORA_ENABLE_GX
  const auto d = aurora::gfx::pipeline_diagnostics();
  return {d.missingDraws, d.pipelinesBuilt, d.pending};
#else
  return {};
#endif
}

struct TrainingFrameGate {
  TrainingPipelines previous{};
  uint64_t started{}, progress{};
  unsigned frames{}, clear_frames{}, drained_frames{};
  bool complete{}, incomplete_draw{};

  void observe(TrainingPipelines p) {
    const auto now = SDL_GetTicks();
    if (++frames == 1) {
      started = progress = now;
    } else {
      clear_frames = p.misses == previous.misses ? clear_frames + 1 : 0;
      drained_frames = !p.pending && !previous.pending ? drained_frames + 1 : 0;
      if (p.built != previous.built || p.pending < previous.pending) progress = now;
    }
    previous = p;
    // Aurora has two recording slots. Allow the destination to reach the
    // render worker before interpreting its asynchronous diagnostics.
    if (frames < 4) return;
    incomplete_draw = clear_frames < 2;
    if (!training_presented_once) {
      // The first scene introduces most of the stage and fighter pipelines.
      // A quiet worker queue alone can occur between two batches of requests.
      // Require consecutive complete draws with a drained queue before reveal.
      complete = clear_frames >= 4 && drained_frames >= 3;
      return;
    }
    // A draw can request a permanently unavailable pipeline every frame.
    // Once the compiler queue drains, another identical pass cannot fix it.
    complete = !incomplete_draw || drained_frames >= 2 ||
               now - progress >= 300 || now - started >= 900;
  }
} training_gate;

void training_hide_window() {
  training_muted.store(true, std::memory_order_relaxed);
  if (GetWindowLongPtrW(training_surface, GWL_STYLE) & WS_VISIBLE)
    ShowWindow(training_surface, SW_HIDE);
}

bool training_bind_surface(SDL_Window* window) {
  if (!std::getenv("MELEE_LAB_EMBEDDED")) return true;
  const auto renderer = static_cast<HWND>(SDL_GetPointerProperty(
      SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
  if (!renderer) return false;
  RECT rc{};
  GetClientRect(renderer, &rc);
  // SDL runs normally inside this invisible parent from the moment it starts.
  // Only the parent is reparented into Tk; the renderer is never a visible
  // top-level window, including while Dawn and game resources initialize.
  training_surface = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC",
      L"Melee Training Lab Surface", WS_POPUP | WS_CLIPCHILDREN,
      0, 0, rc.right, rc.bottom, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
  if (!training_surface) return false;
  wchar_t event_name[80];
  swprintf(event_name, sizeof(event_name) / sizeof(*event_name),
           L"Local\\MeleeTrainingLab.Command.%lu", GetCurrentProcessId());
  training_command_event = CreateEventW(nullptr, FALSE, FALSE, event_name);
  training_muted.store(true, std::memory_order_relaxed);
  auto style = GetWindowLongPtrW(renderer, GWL_STYLE);
  SetWindowLongPtrW(renderer, GWL_STYLE,
      (style & ~(WS_POPUP | WS_OVERLAPPEDWINDOW | WS_VISIBLE)) | WS_CHILD);
  SetParent(renderer, training_surface);
  if (GetParent(renderer) != training_surface) {
    DestroyWindow(training_surface);
    training_surface = nullptr;
    return false;
  }
  SetWindowPos(renderer, nullptr, 0, 0, rc.right, rc.bottom,
               SWP_NOACTIVATE | SWP_NOZORDER | SWP_FRAMECHANGED);
  return true;
}

void training_release_surface() {
  if (training_command_event) CloseHandle(training_command_event);
  training_command_event = nullptr;
  if (training_surface) DestroyWindow(training_surface);
  training_surface = nullptr;
  training_presented_once = false;
  training_parked = training_current_shown = training_retained = false;
  training_gate = {};
  training_parent = nullptr;
  training_paused_draw = false;
}
}

extern "C" void aurora_training_hide() {
  if (!training_surface) return;
  training_current_shown = training_retained = false;
  training_gate = {};
  training_paused_draw = false;
  training_hide_window();
}

extern "C" void aurora_training_set_parked(bool parked, bool retain_frame) {
  if (!training_surface) return;
  training_parked = parked;
  if (!parked) return;
  RemovePropW(training_surface, L"MeleeTrainingLab.Show");
  training_retained = retain_frame && training_current_shown && training_gate.complete &&
                      !training_gate.incomplete_draw;
  if (!training_retained) {
    aurora_training_hide();
    return;
  }
  // The game is frozen and its completed image belongs to this HWND.
  // Size, parent, rollback and in-place edits are rechecked before reveal.
  training_hide_window();
}

extern "C" bool aurora_training_wait_for_command() {
  if (!training_command_event) {
    SDL_Delay(30);
    return false;
  }
  return WaitForSingleObject(training_command_event, 50) == WAIT_OBJECT_0;
}

extern "C" void aurora_training_present(bool ready, bool audible) {
  if (!training_surface || training_parked) return;
  if (!ready || !(GetWindowLongPtrW(training_surface, GWL_STYLE) & WS_CHILD) ||
      !GetParent(training_surface) || IsIconic(GetAncestor(training_surface, GA_ROOT))) {
    aurora_training_hide();
    return;
  }
  const bool show = GetPropW(training_surface, L"MeleeTrainingLab.Show") != nullptr;
  const bool hidden = !(GetWindowLongPtrW(training_surface, GWL_STYLE) & WS_VISIBLE);
  if (!training_gate.complete && (training_paused_draw || (show && hidden)))
    training_gate.observe(training_pipelines());
  const bool paused_draw = training_paused_draw;
  training_paused_draw = false;
  if (!show) {
    training_hide_window();
    return;
  }
  if (hidden) {
    if (!training_gate.complete) return;
    ShowWindow(training_surface, SW_SHOWNOACTIVATE);
    training_presented_once = true;
  }
  bool visible = IsWindowVisible(training_surface) &&
                 !IsIconic(GetAncestor(training_surface, GA_ROOT));
  if (visible && paused_draw && training_gate.complete && !training_gate.incomplete_draw)
    training_current_shown = true;
  training_muted.store(!audible || !visible, std::memory_order_relaxed);
}

// Prepare the paused destination as soon as the host attaches it, even when
// the library is showing its cached image. Keep the result through Play.
extern "C" bool aurora_training_paused_draw(bool changed, bool scanning) {
  if (!training_surface) return true;
  const auto style = GetWindowLongPtrW(training_surface, GWL_STYLE);
  const HWND parent = GetParent(training_surface);
  if (!(style & WS_CHILD) || !parent || IsIconic(GetAncestor(training_surface, GA_ROOT))) {
    aurora_training_hide();
    return false;
  }
  RECT rect{};
  GetClientRect(training_surface, &rect);
  const int width = rect.right - rect.left, height = rect.bottom - rect.top;
  if (changed || parent != training_parent || width != training_width || height != training_height) {
    training_current_shown = training_retained = false;
    training_parent = parent;
    training_width = width;
    training_height = height;
    training_gate = {};
  } else if (training_gate.complete && training_gate.incomplete_draw) {
    // If a compiler finished after the bounded reveal, refresh the paused
    // picture too. A static frame can otherwise keep its missing geometry.
    if (training_pipelines().built != training_gate.previous.built) training_gate = {};
  }
  const bool show = GetPropW(training_surface, L"MeleeTrainingLab.Show") != nullptr;
  if (!show && (style & WS_VISIBLE)) training_hide_window();
  if (show && !(style & WS_VISIBLE) && training_retained) {
    // DWM still owns this window's exact last displayed picture. Only a
    // frozen, previously shown complete frame at the same parent and size
    // gets here. Request a normal GPU refresh in the same iteration.
    training_retained = false;
    ShowWindow(training_surface, SW_SHOWNOACTIVATE);
    training_paused_draw = true;
    return true;
  }
  /* A held frame scan renders each new picture. Extra draws of the same
   * visible picture only delay the next input poll. On release the normal
   * pipeline-settling pass completes the exact final picture. */
  if (scanning && !changed && show && (style & WS_VISIBLE)) return false;
  training_paused_draw = !training_gate.complete || (show && !(style & WS_VISIBLE));
  return training_paused_draw;
}

extern "C" bool aurora_training_audio_muted() {
  return training_muted.load(std::memory_order_relaxed);
}
#elif defined(SDL_PLATFORM_MACOS)
static bool training_bind_surface(SDL_Window*) {
  if (!aurora::training_frame::offscreen() || !std::getenv("MELEE_LAB_SURFACE")) return true;
  return aurora::training_frame::shared_buffer() != nullptr;
}
static void training_release_surface() { aurora::training_frame::hide(); }
extern "C" void aurora_training_hide() { aurora::training_frame::hide(); }
extern "C" void aurora_training_set_parked(bool parked, bool) {
  if (parked) aurora_training_hide();
}
extern "C" bool aurora_training_wait_for_command() { SDL_Delay(10); return false; }
extern "C" void aurora_training_present(bool ready, bool audible) {
  aurora::training_frame::ready.store(ready);
  aurora::training_frame::muted.store(!audible);
}
extern "C" bool aurora_training_paused_draw(bool changed, bool) {
  using namespace aurora::training_frame;
  if (!shared_buffer()) return true;
  if (changed) invalidate();
  return published.load() != generation.load();
}
extern "C" bool aurora_training_audio_muted() {
  return aurora::training_frame::offscreen() && aurora::training_frame::muted.load();
}
#else
static bool training_bind_surface(SDL_Window*) { return true; }
static void training_release_surface() {}
extern "C" void aurora_training_hide() {}
extern "C" void aurora_training_set_parked(bool, bool) {}
extern "C" bool aurora_training_wait_for_command() { SDL_Delay(30); return false; }
extern "C" void aurora_training_present(bool, bool) {}
extern "C" bool aurora_training_paused_draw(bool, bool) { return true; }
extern "C" bool aurora_training_audio_muted() { return false; }
#endif

#if defined(__APPLE__)
extern "C" void aurora_training_mark_draw(int frame, bool paused) {
#ifdef SDL_PLATFORM_MACOS
  aurora::training_frame::drawn_frame = frame;
  aurora::training_frame::paused = paused;
#endif
}
#endif
