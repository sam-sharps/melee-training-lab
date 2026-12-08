#ifndef AURORA_AURORA_H
#define AURORA_AURORA_H

#ifdef __cplusplus
#include <cstddef>
#include <cstdint>

extern "C" {
#else
#include "stdbool.h"
#include "stddef.h"
#include "stdint.h"
#endif

typedef enum {
  SAMPLER_BILINEAR,
  SAMPLER_AREA,
  SAMPLER_CRT,
  SAMPLER_VIBRANT,
} AuroraSampler;

typedef enum {
  BACKEND_AUTO,
  BACKEND_D3D11,
  BACKEND_D3D12,
  BACKEND_METAL,
  BACKEND_VULKAN,
  BACKEND_OPENGL,
  BACKEND_OPENGLES,
  BACKEND_WEBGPU,
  BACKEND_NULL,
} AuroraBackend;

typedef enum {
  LOG_DEBUG,
  LOG_INFO,
  LOG_WARNING,
  LOG_ERROR,
  LOG_FATAL,
} AuroraLogLevel;

typedef struct {
  int32_t x;
  int32_t y;
} AuroraWindowPos;

typedef struct {
  uint32_t width;
  uint32_t height;

  /**
   * Width of the main GX framebuffer.
   */
  uint32_t fb_width;

  /**
   * Height of the main GX framebuffer.
   */
  uint32_t fb_height;

  /**
   * The size of the framebuffer used to present to the operating system.
   * May differ from fb_width if Aurora is instructed to force an aspect ratio or resolution configuration.
   */
  uint32_t native_fb_width;

  /**
   * The size of the framebuffer used to present to the operating system.
   * May differ from fb_height if Aurora is instructed to force an aspect ratio or resolution configuration.
   */
  uint32_t native_fb_height;
  float scale;
} AuroraWindowSize;

typedef struct SDL_Window SDL_Window;
typedef struct AuroraEvent AuroraEvent;

typedef void (*AuroraLogCallback)(AuroraLogLevel level, const char* module, const char* message, unsigned int len);
typedef void (*AuroraImGuiInitCallback)(const AuroraWindowSize* size);

#define MEM1_DEFAULT_SIZE (24 * 1024 * 1024)
#define ARAM_DEFAULT_SIZE (16 * 1024 * 1024)

typedef struct {
  const char* appName;
  const char* userPath;
  const char* cachePath;
  const char* resourcesPath;
  AuroraBackend desiredBackend;
  uint32_t msaa;
  uint16_t maxTextureAnisotropy;
  bool vsync;
  bool startFullscreen;
  bool allowJoystickBackgroundEvents;
  bool pauseOnFocusLost;
  bool allowTextureDumps;
  bool allowCpuAdapter;
  int32_t windowPosX;
  int32_t windowPosY;
  uint32_t windowWidth;
  uint32_t windowHeight;
  void* iconRGBA8;
  uint32_t iconWidth;
  uint32_t iconHeight;
  AuroraLogCallback logCallback;
  AuroraLogLevel logLevel;
  AuroraImGuiInitCallback imGuiInitCallback;

  /*
   * The size of the GameCube's main memory, or MEM1 on the Wii.
   * Note that it will not be allocated at the exact 0x80000000 address, as that cannot be guaranteed.
   * This can be set to 0 to disable allocating this region.
   */
  uint32_t mem1Size;

  /*
   * The size of the GameCube's ARAM, or MEM2 on the Wii.
   * This can be set to 0 to disable allocating this region.
   */
  uint32_t mem2Size;
} AuroraConfig;

typedef struct {
  AuroraBackend backend;
  /* Adapter the backend landed on: WebGPU device name, driver description,
   * PCI vendor/device id. Empty strings / 0 without a GPU backend. */
  const char* adapterName;
  const char* adapterDriver;
  uint32_t adapterVendorId;
  uint32_t adapterDeviceId;
  const char* userPath;
  const char* cachePath;
  SDL_Window* window;
  AuroraWindowSize windowSize;
} AuroraInfo;

AuroraInfo aurora_initialize(int argc, char* argv[], const AuroraConfig* config);
void aurora_shutdown();
const AuroraEvent* aurora_update();
/* Optional main-thread event observations. Poll includes SDL's Cocoa/event
 * maintenance work and any paused wait; it does not identify an internal SDL
 * cause. Dispatch and reconciliation preserve the ordinary event order. */
typedef struct {
  uint64_t poll_ns, dispatch_ns, reconcile_ns, event_count;
} AuroraEventTiming;
const AuroraEvent* aurora_update_profiled(AuroraEventTiming* timing);
bool aurora_begin_frame();
/** Main-thread input boundary after frame-slot waits and before recording.
 * The callback may run on a frame that is subsequently paused/minimized;
 * publish consumable input only after this function returns true. */
bool aurora_begin_frame_with_input(void (*input_callback)(void));
/** Main-thread, nonblocking query between end_frame and begin_frame.
 * True when no CPU renderer work can still access game-owned memory. This
 * does not wait for GPU completion; defer an idle-time rewind when false. */
bool aurora_can_rewind_game_state(void);
/** Main-thread CPU fence for a required rewind before the next game tick.
 * An open frame must contain only initial viewport/scissor setup. Returns
 * false for an open display list or other recorded work. Never waits for
 * GPU completion or presents the current frame. */
bool aurora_prepare_game_state_rewind(void);
/** Optional CPU frame-pipeline measurements; never physical display latency. */
bool aurora_presentation_timing_enabled(void);
void aurora_note_input_publication(uint64_t pacing_wait_ns);
/* Bounded diagnostic sink, called only by the render worker. These are CPU
 * timestamps and successful Present returns, not physical display latency.
 * The callback must not block. Setting NULL stops future delivery. */
typedef struct AuroraFrameContext {
  int32_t sim_frame, scene, stage;
  uint32_t flags;
  int32_t custom_asset; /* -1 when unavailable; catalog asset, not an edited-copy ID. */
} AuroraFrameContext;
typedef struct AuroraFrameTiming {
  uint64_t frame_id, input_ns, end_queued_ns, worker_start_ns;
  uint64_t frame_slot_wait_ns, staging_wait_ns, pacing_wait_ns;
  uint64_t acquire_start_ns, acquire_end_ns, submit_start_ns, submit_end_ns;
  uint64_t present_start_ns, present_end_ns, completed_ns;
  uint64_t pipeline_configs_total, pipelines_built_total, pipeline_misses_total;
  uint64_t pipeline_wait_ns_total, pipeline_warmup_ns_total;
  AuroraFrameContext context;
  uint32_t occupied_cpu_slots, pipeline_pending;
  bool presented;
} AuroraFrameTiming;
typedef void (*AuroraFrameTimingSink)(const AuroraFrameTiming* timing);
void aurora_set_frame_timing_sink(AuroraFrameTimingSink sink);
uint64_t aurora_recording_frame_id(void);
void aurora_set_frame_context(AuroraFrameContext context);
void aurora_end_frame();

void aurora_set_log_level(AuroraLogLevel level);
void aurora_set_pause_on_focus_lost(bool value);
void aurora_set_background_input(bool value);
void aurora_set_resampler(AuroraSampler sampler);
/** Keeps the previous frame instead of clearing, for hosts that pause the
 *  game: with nothing drawing, a cleared framebuffer presents as black. */
void aurora_preserve_frame_buffer(bool preserve);
/** Sets the clock timescale. Default 1.0f. 0.0f is paused. Range 0.0f-16.0f. */
void aurora_set_timescale(float scale);

SDL_Window* aurora_get_window();
AuroraWindowSize aurora_get_window_size();

AuroraBackend aurora_get_backend();
const AuroraBackend* aurora_get_available_backends(size_t* count);
float aurora_get_timescale();

#ifdef __cplusplus
}
#endif

#endif
