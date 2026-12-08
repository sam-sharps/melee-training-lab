/* Melee's writable archive/file heaps live separately from the HSD object
 * heap. Include their live contents when taking a trainer checkpoint. */
#include <string.h>

static struct Heap* lb_training_resource(unsigned index)
{
    static const LbHeapKind kinds[] = {LbHeapKind_Seq, LbHeapKind_Stay, LbHeapKind_AllM};
    if (index >= sizeof kinds / sizeof kinds[0]) return NULL;
    struct Heap* heap = &lbHeap_80431FA0.heap_array[kinds[index]];
    if (heap->status != LbHeapStatus_Create || (heap->type != 1 && heap->type != 2) ||
        !heap->handle || heap->handle == (Handle*) -1 || !heap->size) return NULL;
    uintptr_t lo = (uintptr_t) lbHeap_80431FA0.arena_lo;
    uintptr_t hi = (uintptr_t) lbHeap_80431FA0.arena_hi;
    if (heap->start < lo || heap->start >= hi || heap->size > hi - heap->start ||
        (uintptr_t) heap->handle->lo != heap->start ||
        (uintptr_t) heap->handle->hi != heap->start + heap->size) return NULL;
    return heap;
}

bool lb_training_resource_extent(unsigned index, void** base, size_t* size)
{
    struct Heap* heap = lb_training_resource(index);
    if (!heap) return false;
    size_t extent = 0;
    for (const HSD_AllocEntry* block = heap->handle->blocks; block; block = block->next) {
        uintptr_t address = (uintptr_t) block->addr;
        if (address < heap->start || address - heap->start > heap->size) return false;
        size_t offset = address - heap->start;
        if (offset < extent || block->size > heap->size - offset) return false;
        extent = offset + block->size;
    }
    *base = (void*) heap->start;
    *size = extent;
    return true;
}

size_t lb_training_resource_capacity(const char* name, const void* base)
{
    if (strncmp(name, "labres", 6) != 0 || name[6] < '0' || name[6] > '2' || name[7]) return 0;
    struct Heap* heap = lb_training_resource((unsigned) (name[6] - '0'));
    return heap && heap->start == (uintptr_t) base ? heap->size : 0;
}
