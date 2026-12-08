#pragma once

#include "types.hpp"

namespace aurora::gfx::clear {
struct PipelineConfig;
} // namespace aurora::gfx::clear

namespace aurora::gx {
struct PipelineConfig;
} // namespace aurora::gx

namespace aurora::rmlui {
struct PipelineConfig;
} // namespace aurora::rmlui

namespace aurora::gfx {

enum class ShaderType : uint8_t {
  Clear = 0,
  GX = 1,
  Rml = 2,
};

struct CompiledPipeline {
  wgpu::RenderPipeline main;
  wgpu::RenderPipeline prepass;

  [[nodiscard]] uint32_t pipeline_count() const {
    return static_cast<uint32_t>(static_cast<bool>(main)) + static_cast<uint32_t>(static_cast<bool>(prepass));
  }
};

/* Process-cumulative counters for the presentation flight recorder. Reading
 * these never waits for a pipeline or takes the compilation queue mutex. */
struct PipelineDiagnostics {
  uint64_t configsNew = 0;
  uint64_t pipelinesBuilt = 0;
  uint64_t missingDraws = 0;
  uint64_t blockingWaitNs = 0;
  uint64_t blockingWaits = 0;
  uint64_t warmupWaitNs = 0;
  uint64_t warmupWaits = 0;
  uint32_t pending = 0;
};
PipelineDiagnostics pipeline_diagnostics() noexcept;

void initialize_pipeline_cache();
void shutdown_pipeline_cache();
void begin_pipeline_frame();
void end_pipeline_frame();
void rebuild_pipeline_cache();
uint32_t set_pipeline_scene(uint64_t sceneId, uint32_t maxWaitMs);

PipelineRef find_pipeline(const gx::PipelineConfig& config, const RenderTargetLayout& layout);
PipelineRef find_pipeline(const clear::PipelineConfig& config, const RenderTargetLayout& layout);
PipelineRef find_pipeline(const rmlui::PipelineConfig& config);

void record_hybrid_draw(bool generic, bool ready);
void select_hybrid_pipeline(gx::PipelineConfig& config, const RenderTargetLayout& layout);
bool get_pipeline(PipelineRef ref, CompiledPipeline& pipeline);
/* Blocks up to maxWaitMs while queued pipelines compile; returns how many are
 * still pending (queued or mid-compile). */
uint32_t wait_pipelines(uint32_t maxWaitMs);

} // namespace aurora::gfx
