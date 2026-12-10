#pragma once

#include <SDL3/SDL_platform_defines.h>
#include <cstdlib>

namespace aurora::training_frame {
inline bool offscreen() {
#ifdef SDL_PLATFORM_MACOS
  static const bool enabled = std::getenv("MELEE_LAB_EMBEDDED") != nullptr;
  return enabled;
#else
  return false;
#endif
}
}

#ifdef SDL_PLATFORM_MACOS
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

namespace aurora::training_frame {
// Cross-process Cocoa windows cannot be reparented. Publish the resolved GPU
// image to the trainer's private mmap. An odd sequence marks a write in progress.
struct Header {
  char magic[8];
  uint64_t sequence;
  uint32_t width, height, stride;
  int32_t frame;
};
static_assert(sizeof(Header) == 32 && offsetof(Header, sequence) == 8);
constexpr size_t max_edge = 640;
constexpr size_t mapping_size = sizeof(Header) + max_edge * max_edge * 3;

inline Header* shared_buffer() {
  static Header* buffer = []() -> Header* {
    const char* path = std::getenv("MELEE_LAB_SURFACE");
    if (!path || !offscreen()) return nullptr;
    int fd = open(path, O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0) { std::perror("Opening the training viewport"); return nullptr; }
    void* mapped = MAP_FAILED;
    if (ftruncate(fd, mapping_size) == 0)
      mapped = mmap(nullptr, mapping_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (mapped == MAP_FAILED) { std::perror("Mapping the training viewport"); return nullptr; }
    auto header = static_cast<Header*>(mapped);
    std::atomic_ref<uint64_t>(header->sequence).store(0);
    std::memcpy(header->magic, "MLABRGB1", 8);
    return header;
  }();
  return buffer;
}

inline std::atomic_uint64_t generation{1}, published{0};
inline std::atomic_bool ready{false}, muted{true};
inline int32_t drawn_frame = INT32_MIN; // captured on the main thread with the draw packet
inline bool paused = false; // main simulation thread only

inline void invalidate() {
  generation.fetch_add(1);
}
inline void hide() {
  ready.store(false);
  muted.store(true);
  invalidate();
}

inline void publish(uint64_t version, int32_t frame, const uint8_t* input, uint32_t w,
                    uint32_t h, uint32_t input_stride, bool bgra) {
  auto header = shared_buffer();
  if (!header || !ready.load() || version != generation.load()) return;
  const uint32_t longest = std::max(w,h);
  const uint32_t width = std::max(1u, w * std::min<uint32_t>(max_edge, longest) / longest);
  const uint32_t height = std::max(1u, h * std::min<uint32_t>(max_edge, longest) / longest);
  uint32_t stride = width*3;
  std::atomic_ref<uint64_t> sequence(header->sequence);
  sequence.fetch_add(1, std::memory_order_acq_rel);
  header->width=width; header->height=height; header->stride=stride; header->frame=frame;
  auto* dest = reinterpret_cast<uint8_t*>(header+1);
  for (uint32_t y=0; y<height; ++y) {
    auto src = input + size_t(y*h/height)*input_stride;
    auto row = dest + y*stride;
    for (uint32_t x=0; x<width; ++x) {
      const auto pixel = src + (width == w ? x : x*w/width)*4;
      row[3*x]=pixel[bgra?2:0]; row[3*x+1]=pixel[1]; row[3*x+2]=pixel[bgra?0:2];
    }
  }
  sequence.fetch_add(1, std::memory_order_release);
  published.store(version);
}
}
#endif
