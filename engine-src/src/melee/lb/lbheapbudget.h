#ifndef MELEE_LB_HEAPBUDGET_H
#define MELEE_LB_HEAPBUDGET_H

#include <Runtime/platform.h>

/* Scene-owned menu data and editor geometry use this working area. CSS keeps
 * its compressed portrait bank and four decode buffers resident so selection
 * never waits for a disc read; edited geometry also needs transient packet
 * headroom. Reassign space from the optional DVD cache before either heap is
 * created, without increasing physical RAM or render cache limits. Cache
 * misses retain the ordinary scene-owned loading path. */
#define LB_HEAP_SCENE_WORKING_BYTES (9U * 1024U * 1024U)

static inline u32 lbHeap_AllMCapacity(u32 shared_bytes, u32 preferred_bytes)
{
    u32 available = shared_bytes > LB_HEAP_SCENE_WORKING_BYTES ?
        shared_bytes - LB_HEAP_SCENE_WORKING_BYTES : 0;
    available &= ~31U;
    return available < preferred_bytes ? available : preferred_bytes;
}

/* Both allocations use 32-byte cache alignment. Include the archive before
 * admitting the raw allocation so a miss never leaves half an entry live. */
static inline bool lbHeap_CacheEntryBytes(u32 raw_bytes, u32 archive_bytes,
                                        u32* result)
{
    u32 raw_aligned;
    u32 archive_aligned;
    if (raw_bytes > 0xFFFFFFE0U || archive_bytes > 0xFFFFFFE0U) {
        return false;
    }
    raw_aligned = (raw_bytes + 31U) & ~31U;
    archive_aligned = (archive_bytes + 31U) & ~31U;
    if (raw_aligned > 0xFFFFFFFFU - archive_aligned) {
        return false;
    }
    *result = raw_aligned + archive_aligned;
    return true;
}

#endif
