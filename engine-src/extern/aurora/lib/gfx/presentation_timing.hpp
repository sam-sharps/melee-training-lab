#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <aurora/aurora.h>

namespace aurora::gfx {

// CPU timestamps only. A successful Present return is not a display timestamp.
// These frames can still contain earlier inputs from the game's input-delay ring.
struct PresentationTiming {
  uint64_t frameId = 0;
  uint64_t pacingWaitNs = 0;
  uint64_t frameSlotWaitNs = 0;
  uint64_t stagingWaitNs = 0;
  uint64_t inputNs = 0;
  uint64_t endQueuedNs = 0;
  uint64_t workerStartNs = 0;
  uint64_t acquireStartNs = 0;
  uint64_t acquireEndNs = 0;
  uint64_t submitStartNs = 0;
  uint64_t submitEndNs = 0;
  uint64_t presentStartNs = 0;
  uint64_t presentEndNs = 0;
  uint32_t occupiedCpuSlots = 0;
  AuroraFrameContext context{-1, -1, -1, 0, -1};
  bool presented = false;
};

enum PresentationMetric : std::size_t {
  PacingWait, FrameSlotWait, StagingWait, InputToEndQueue, EndQueueWait,
  InputToAcquire, Acquire, InputToSubmit, Submit, PresentCall, InputToPresentReturn,
  PresentationMetricCount
};

struct PresentationStat {
  uint64_t count = 0;
  uint64_t totalNs = 0;
  uint64_t maxNs = 0;
  void add(uint64_t ns) { ++count; totalNs += ns; maxNs = std::max(maxNs, ns); }
  double mean_ms() const { return count ? static_cast<double>(totalNs) / count / 1e6 : 0; }
  double max_ms() const { return static_cast<double>(maxNs) / 1e6; }
};

// One bounded batch, updated only by the render worker (or after it stops).
struct PresentationBatch {
  std::array<PresentationStat, PresentationMetricCount> metrics{};
  uint64_t frames = 0, unmarkedFrames = 0, presentedFrames = 0;
  uint64_t firstFrame = 0, lastFrame = 0;
  uint32_t maxOccupiedCpuSlots = 0;

  void interval(PresentationMetric m, uint64_t start, uint64_t end) {
    if (start != 0 && end >= start) metrics[m].add(end - start);
  }
  void add(const PresentationTiming& t) {
    // Menu/connection-only presentations have no physical input publication.
    if (t.inputNs == 0) { ++unmarkedFrames; return; }
    if (!frames++) firstFrame = t.frameId;
    lastFrame = t.frameId;
    presentedFrames += t.presented;
    maxOccupiedCpuSlots = std::max(maxOccupiedCpuSlots, t.occupiedCpuSlots);
    metrics[PacingWait].add(t.pacingWaitNs);
    metrics[FrameSlotWait].add(t.frameSlotWaitNs);
    metrics[StagingWait].add(t.stagingWaitNs);
    interval(InputToEndQueue, t.inputNs, t.endQueuedNs);
    interval(EndQueueWait, t.endQueuedNs, t.workerStartNs);
    interval(InputToAcquire, t.inputNs, t.acquireStartNs);
    interval(Acquire, t.acquireStartNs, t.acquireEndNs);
    interval(InputToSubmit, t.inputNs, t.submitStartNs);
    interval(Submit, t.submitStartNs, t.submitEndNs);
    interval(PresentCall, t.presentStartNs, t.presentEndNs);
    if (t.presented) interval(InputToPresentReturn, t.inputNs, t.presentEndNs);
  }
};

bool presentation_timing_enabled() noexcept;
PresentationTiming* presentation_timing_current() noexcept;
void note_input_publication(uint64_t pacingWaitNs) noexcept;

} // namespace aurora::gfx
