/* Included by Aurora OSAlloc.cpp. Snapshot bytes can only be written back into
 * the initialized match's own heaps. A process address outside MEM1/the game
 * image must refer back to a resource supplied by the new process. */
extern "C" size_t lb_training_resource_capacity(const char*, const void*);
extern "C" size_t training_disk_heap_capacity(const char* name, const void* base) {
    if (strncmp(name, "labres", 6) == 0) return lb_training_resource_capacity(name, base);
    int h = 0, consumed = 0;
    if (sscanf(name, "heap%d%n", &h, &consumed) != 1 || name[consumed] != 0 || !validHeapHandle(h))
        return 0;
    const auto& hd = sHeapArray[h];
    uintptr_t lo = UINTPTR_MAX, hi = 0;
    for (auto head : {hd.allocated, hd.freeList}) {
        for (auto cell = head; cell; cell = cell->next) {
            auto start = reinterpret_cast<uintptr_t>(cell);
            lo = std::min(lo, start);
            hi = std::max(hi, start + static_cast<size_t>(cell->size));
        }
    }
    return reinterpret_cast<uintptr_t>(base) == lo && hi > lo ? hi - lo : 0;
}

#ifdef _WIN32
extern void* MEM1Start;
extern void* MEM1End;

/* Simulation pointers live in the 32-bit executable and GC arena. The stack
 * address is also recorded because grAnime keeps temporary stack addresses in
 * its scratch storage after a stage animation traversal. */
extern "C" void training_disk_layout(uint64_t* layout) {
    const auto image = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(image + dos->e_lfanew);
    MEMORY_BASIC_INFORMATION stack{};
    VirtualQuery(&stack, &stack, sizeof stack);
    layout[0] = reinterpret_cast<uintptr_t>(image);
    layout[1] = layout[0] + nt->OptionalHeader.SizeOfImage;
    layout[2] = reinterpret_cast<uintptr_t>(MEM1Start);
    layout[3] = reinterpret_cast<uintptr_t>(MEM1End);
    layout[4] = reinterpret_cast<uintptr_t>(stack.AllocationBase);
}
struct TrainingAddressSpan { uintptr_t lo, hi; };
static std::vector<TrainingAddressSpan> training_external_spans;

extern "C" void training_disk_address_map(void) {
    training_external_spans.clear();
    uintptr_t address = 0;
    const auto image = GetModuleHandleW(nullptr);
    MEMORY_BASIC_INFORMATION m;
    while (VirtualQuery(reinterpret_cast<void*>(address), &m, sizeof m) == sizeof m) {
        uintptr_t lo = reinterpret_cast<uintptr_t>(m.BaseAddress), hi = lo + m.RegionSize;
        if (hi <= address) break;
        /* The snapshotted decomp/HSD TUs allocate gameplay through OSAlloc.
         * Private Windows heaps (renderer, trainer, caches) and disc mappings
         * do not own gameplay objects. Packed floats/input masks frequently
         * happen to equal addresses in those large unrelated allocations.
         * A native callback into another loaded module is a separate ABI
         * binding and must have a corresponding bootstrap reference. */
        if (m.State == MEM_COMMIT && m.Type == MEM_IMAGE &&
            reinterpret_cast<uintptr_t>(m.AllocationBase) > UINT32_MAX && m.AllocationBase != image &&
            m.AllocationBase != MEM1Start && !(m.Protect & (PAGE_NOACCESS | PAGE_GUARD))) {
            if (!training_external_spans.empty() && training_external_spans.back().hi == lo)
                training_external_spans.back().hi = hi;
            else training_external_spans.push_back({lo, hi});
        }
        address = hi;
    }
}

extern "C" bool training_disk_external(uintptr_t value) {
    if (value <= UINT32_MAX || value > UINT64_C(0x00007fffffffffff)) return false;
    auto it = std::lower_bound(training_external_spans.begin(), training_external_spans.end(), value,
                               [](TrainingAddressSpan span, uintptr_t p){ return span.hi <= p; });
    return it != training_external_spans.end() && value >= it->lo;
}
#endif
