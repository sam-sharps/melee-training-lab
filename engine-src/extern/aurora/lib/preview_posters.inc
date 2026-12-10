// Read the game's resolved color buffer for preview posters and scrub frames.
// The desktop, other windows, and the composited swapchain are never captured.
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>

namespace aurora::training_poster {
namespace fs = std::filesystem;
static const fs::path& directory() {
  static const fs::path result = []() -> fs::path {
    const char* dir = std::getenv("MELEE_LAB_DIR");
    return dir && std::getenv("MELEE_LAB_POSTERS") ? fs::path(dir) : fs::path{};
  }();
  return result;
}
static std::atomic<bool> copying{false};
struct Request {
  int frame;
  bool scrub;
  uint64_t viewport_generation = 0;
};
enum class ScrubState { Idle, Requested, Submitted, Complete, Failed };
static std::atomic<ScrubState> scrub_state{ScrubState::Idle};
static int scrub_frame; // written and read on the main thread

static void finish(Request request, bool success) {
  copying.store(false);
  if (request.scrub)
    scrub_state.store(success ? ScrubState::Complete : ScrubState::Failed);
}

static bool pending() {
  if (directory().empty()) return false;
  if (copying.load() || scrub_state.load() == ScrubState::Requested) return true;
  std::error_code ec;
  return fs::exists(directory() / "poster.request", ec);
}

#ifdef AURORA_ENABLE_GX
// This runs on the main thread after game draw recording, before the packet is queued.
// Reading the request on the render worker could label an older queued frame as the target.
static std::optional<Request> take_request() {
  if (copying.load()) return {};
#ifdef SDL_PLATFORM_MACOS
  auto viewport_request = []() -> std::optional<Request> {
    if (!training_frame::ready.load() || !training_frame::shared_buffer() ||
        training_frame::drawn_frame == INT32_MIN) return {};
    const auto generation = training_frame::generation.load();
    if (training_frame::paused || !training_frame::published.load()) {
      // The GPU records two asynchronous draw slots. Check several draws of
      // the *same* paused picture after its pipelines have finished compiling.
      static uint64_t last_generation, last_misses;
      static unsigned quiet_draws;
      const auto diagnostic = gfx::pipeline_diagnostics();
      if (last_generation != generation || diagnostic.pending || last_misses != diagnostic.missingDraws)
        quiet_draws = 0;
      else
        ++quiet_draws;
      last_generation = generation;
      last_misses = diagnostic.missingDraws;
      if (quiet_draws < 4) return {};
    }
    copying.store(true);
    return Request{training_frame::drawn_frame, false, generation};
  };
#else
  auto viewport_request = []() -> std::optional<Request> { return {}; };
#endif
  if (directory().empty()) return viewport_request();
  bool scrub = scrub_state.load() == ScrubState::Requested;
  int frame = scrub_frame;
  if (!scrub) {
    std::ifstream in(directory() / "poster.request");
    if (!(in >> frame)) return viewport_request();
  }
  static int last = -2147483647;
  static uint64_t misses;
  static unsigned repeats;
  auto diagnostics = gfx::pipeline_diagnostics();
  if (frame != last || misses != diagnostics.missingDraws) {
    last = frame;
    misses = diagnostics.missingDraws;
    repeats = 0;
  }
  // The offline scrub worker compiles missing pipelines synchronously during
  // draw recording. The interactive preview waits for asynchronous compiles.
  static const bool synchronous = [] {
    auto value = std::getenv("MELEE_PIPELINE_SYNC");
    return value && *value && *value != '0';
  }();
  if (!(scrub && synchronous) && (++repeats < 4 || diagnostics.pending != 0)) return {};
  std::error_code ec;
  if (scrub) {
    scrub_state.store(ScrubState::Submitted);
  } else if (!fs::remove(directory() / "poster.request", ec)) return {};
  copying.store(true);
  repeats = 0;
  return Request{frame, scrub};
}

static void encode(Request request, wgpu::CommandEncoder& encoder,
                   std::vector<gfx::AfterSubmitCallback>& callbacks) {
  const auto& source = webgpu::present_source();
  const auto w = source.size.width, h = source.size.height;
  const auto format = source.format;
  bool bgra = format == wgpu::TextureFormat::BGRA8Unorm || format == wgpu::TextureFormat::BGRA8UnormSrgb;
  if (!w || !h || w > 8192 || h > 8192 ||
      (!bgra && format != wgpu::TextureFormat::RGBA8Unorm && format != wgpu::TextureFormat::RGBA8UnormSrgb)) {
    finish(request, false);
    return;
  }
  const uint32_t stride = (w * 4 + 255) & ~255u;
  wgpu::BufferDescriptor desc{.label="Training poster", .usage=wgpu::BufferUsage::CopyDst | wgpu::BufferUsage::MapRead,
                              .size=static_cast<uint64_t>(h)*stride};
  auto pixels = webgpu::g_device.CreateBuffer(&desc);
  wgpu::TexelCopyTextureInfo from{.texture=source.texture};
  wgpu::TexelCopyBufferInfo to{.layout={.bytesPerRow=stride,.rowsPerImage=h}, .buffer=pixels};
  encoder.CopyTextureToBuffer(&from, &to, &source.size);
  callbacks.push_back([pixels, request, w, h, stride, bgra] {
    pixels.MapAsync(wgpu::MapMode::Read, 0, static_cast<size_t>(h)*stride, wgpu::CallbackMode::AllowProcessEvents,
      [pixels,request,w,h,stride,bgra](wgpu::MapAsyncStatus status, wgpu::StringView) {
        bool saved = false;
        if (status == wgpu::MapAsyncStatus::Success) {
          const auto* raw = static_cast<const uint8_t*>(pixels.GetConstMappedRange());
#ifdef SDL_PLATFORM_MACOS
          if (request.viewport_generation) {
            training_frame::publish(request.viewport_generation, request.frame, raw, w, h, stride, bgra);
            pixels.Unmap();
            finish(request, true);
            return;
          }
#endif
          const uint32_t outW = std::min(w, request.scrub ? 384u : 640u), outH = std::max(1u, h*outW/w);
          auto dest = directory() / ((request.scrub ? "scrub-" : "poster-") + std::to_string(request.frame) + ".ppm");
          auto temp = directory() / "poster.ppm.part";
          std::ofstream out(temp,std::ios::binary);
          out << "P6\n" << outW << " " << outH << "\n255\n";
          std::vector<uint8_t> row(outW*3);
          for (uint32_t y=0; y<outH && out; ++y) {
            const auto* line = raw + static_cast<size_t>(y*h/outH)*stride;
            for (uint32_t x=0; x<outW; ++x) {
              const auto* p = line + (x*w/outW)*4;
              row[x*3]=p[bgra?2:0]; row[x*3+1]=p[1]; row[x*3+2]=p[bgra?0:2];
            }
            out.write(reinterpret_cast<const char*>(row.data()),row.size());
          }
          out.close();
          if (out) {
            std::error_code ec;
            fs::rename(temp,dest,ec);
            saved = !ec;
          }
          pixels.Unmap();
        }
        finish(request, saved);
      });
  });
}
#endif
} // namespace aurora::training_poster
extern "C" bool aurora_training_poster_pending(void) {
  return aurora::training_poster::pending();
}
extern "C" void aurora_training_request_scrub(int frame) {
  using namespace aurora::training_poster;
  scrub_frame = frame;
  scrub_state.store(ScrubState::Requested);
}
extern "C" int aurora_training_scrub_result(void) {
  using namespace aurora::training_poster;
  auto state = scrub_state.load();
  return state == ScrubState::Complete ? 1 : state == ScrubState::Failed ? -1 : 0;
}
