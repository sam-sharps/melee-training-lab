/* Persist a rollback snapshot relative to this match's initialized frame.
 * Runtime handles at unchanged locations are inherited from the fresh match.
 * Object pointers in this decomp address MEM1 and the static game image.
 * A native module binding is encoded by its source in the initialized match. The cache owner separately authenticates executable, disc, setup
 * and executed input history. */
#ifdef _WIN32
extern size_t training_disk_heap_capacity(const char*, const void*);
extern void training_disk_address_map(void);
extern void training_disk_layout(uint64_t*);
extern bool training_disk_external(uintptr_t);
_Static_assert(sizeof(uintptr_t) == 8, "Windows checkpoint ABI is 64-bit");

#define LAB_DISK_MAX_BYTES (384u * 1024u * 1024u)
#define LAB_DISK_END UINT32_MAX
typedef struct { uint64_t value; uint32_t source; } LabDiskPointer;
typedef struct { FILE* file; uint64_t hash; } LabDiskStream;

static void lab_disk_hash(LabDiskStream* io, const void* p, size_t size)
{
    const uint8_t* data = p;
    for (size_t i = 0; i < size; ++i) io->hash = (io->hash ^ data[i]) * UINT64_C(1099511628211);
}

static bool lab_disk_put(LabDiskStream* io, const void* p, size_t size)
{
    lab_disk_hash(io, p, size);
    return fwrite(p, 1, size, io->file) == size;
}

static bool lab_disk_get(LabDiskStream* io, void* p, size_t size)
{
    if (fread(p, 1, size, io->file) != size) return false;
    lab_disk_hash(io, p, size);
    return true;
}

static uint64_t lab_disk_word(const uint8_t* data, size_t size, size_t offset)
{
    uint64_t word = 0;
    if (offset < size) {
        size_t n = size - offset;
        memcpy(&word, data + offset, n < sizeof word ? n : sizeof word);
    }
    return word;
}

static int lab_disk_by_value(const void* a, const void* b)
{
    const LabDiskPointer* first = a;
    const LabDiskPointer* second = b;
    return first->value < second->value ? -1 : first->value != second->value;
}

static bool lab_disk_pointer_index(const Snapshot* initial, LabDiskPointer** entries, size_t* count)
{
    size_t capacity = 0, total = 0;
    for (int r = 0; r < initial->nregions; ++r) {
        size_t len = initial->regions[r].len;
        for (size_t i = 0; i + 8 <= len; i += 8) {
            uint64_t value = lab_disk_word(initial->buf + total, len, i);
            if (!training_disk_external(value)) continue;
            if (*count == capacity) {
                capacity = capacity ? capacity * 2 : 256;
                void* grown = realloc(*entries, capacity * sizeof **entries);
                if (!grown) return false;
                *entries = grown;
            }
            (*entries)[(*count)++] = (LabDiskPointer){value, (uint32_t)(i + total)};
        }
        total += len;
    }
    qsort(*entries, *count, sizeof **entries, lab_disk_by_value);
    return true;
}

typedef struct {
    char magic[8];
    int32_t first, frame, scene, barrier, regions;
    uint32_t seed_location, seed_value;
    uint64_t initial_size, size;
    uint64_t layout[5], initial_graph;
} LabDiskHeader;
typedef struct {
    char name[16];
    uint64_t address;
    uint32_t initial_length, length;
} LabDiskRegion;
typedef struct { uint32_t offset, length; } LabDiskRun;

/* Disc and gameplay object references are absolute in this native build.
 * The content-addressed setup binds the boot state; also check the live GC
 * object/resource layout before any checkpoint can replace simulator bytes. */
static uint64_t lab_disk_initial_graph(const Snapshot* initial, const uint64_t* layout)
{
    uint64_t hash = UINT64_C(14695981039346656037);
    size_t at = 0;
    for (int r = 0; r < initial->nregions; ++r) {
        size_t len = initial->regions[r].len;
        for (size_t i = 0; i + 8 <= len; i += 8) {
            uint64_t word;
            memcpy(&word, initial->buf + at + i, 8);
            if ((word >= layout[0] && word < layout[1]) || (word >= layout[2] && word < layout[3])) {
                hash = (hash ^ (at + i)) * UINT64_C(1099511628211);
                hash = (hash ^ word) * UINT64_C(1099511628211);
            }
        }
        at += len;
    }
    return hash;
}

/* One immutable game-world bootstrap per native process. Record the main
 * thread stack and collect loader mappings here, before launching the writer.
 * Main-thread reads and worker writes both only read the prepared metadata. */
static struct {
    const uint8_t* initial;
    uint64_t layout[5], graph;
    LabDiskPointer* bindings;
    size_t count;
} lab_disk_boot;

static void lab_disk_prepare_writer(const Snapshot* initial)
{
    if (!initial->buf || initial->used > LAB_DISK_MAX_BYTES || lab_disk_boot.initial) return;
    training_disk_layout(lab_disk_boot.layout);
    training_disk_address_map();
    lab_disk_boot.graph = lab_disk_initial_graph(initial, lab_disk_boot.layout);
    if (!lab_disk_pointer_index(initial, &lab_disk_boot.bindings, &lab_disk_boot.count)) {
        free(lab_disk_boot.bindings);
        memset(&lab_disk_boot, 0, sizeof lab_disk_boot);
        return;
    }
    lab_disk_boot.initial = initial->buf;
}

/* A zero length means relocate the pointer at offset using a uint32_t initial
 * byte index immediately after this entry. All other records copy literals. */
static bool lab_disk_region_write(LabDiskStream* io, const uint8_t* base, size_t base_len,
                                  const uint8_t* target, size_t len)
{
    for (size_t i = 0; i < len;) {
        uint64_t value = lab_disk_word(target, len, i);
        if (value == lab_disk_word(base, base_len, i)) { i += 8; continue; }
        if (i + 8 <= len && training_disk_external(value)) {
            LabDiskPointer key = {value, 0};
            const LabDiskPointer* pointer = lab_disk_boot.count ? bsearch(&key, lab_disk_boot.bindings,
                                         lab_disk_boot.count, sizeof key, lab_disk_by_value) : NULL;
            if (!pointer) {
                fprintf(stderr, "Training checkpoint has an unbound external value at +%zu (%llx)\n",
                        i, (unsigned long long)value);
                return false;
            }
            LabDiskRun run = {(uint32_t)i, 0};
            if (!lab_disk_put(io, &run, sizeof run) || !lab_disk_put(io, &pointer->source, 4)) return false;
            i += 8;
        } else {
            size_t first = i;
            do {
                i += 8;
                if (i >= len) break;
                value = lab_disk_word(target, len, i);
            } while (value != lab_disk_word(base, base_len, i) && (i+8 > len || !training_disk_external(value)));
            size_t n = (i < len ? i : len) - first;
            LabDiskRun run = {(uint32_t)first, (uint32_t)n};
            if (!lab_disk_put(io, &run, sizeof run) || !lab_disk_put(io, target + first, n)) return false;
        }
    }
    LabDiskRun end = {LAB_DISK_END, 0};
    return lab_disk_put(io, &end, sizeof end);
}

static bool lab_disk_write(FILE* f, const Snapshot* initial, const Snapshot* target)
{
    if (!lab_disk_boot.initial || !initial->buf || !target->buf || initial->used > LAB_DISK_MAX_BYTES || target->used > LAB_DISK_MAX_BYTES ||
        initial->scene != target->scene || initial->nregions != target->nregions) return false;
    LabDiskStream io = {f, UINT64_C(14695981039346656037)};
    LabDiskHeader head = {"MLABDS2", initial->frame, target->frame, target->scene, target->barrier,
                          target->nregions, LAB_DISK_END, target->seed_val, initial->used, target->used};
    memcpy(head.layout, lab_disk_boot.layout, sizeof head.layout);
    head.initial_graph = lab_disk_boot.graph;
    if (target->seed_ptr != initial->seed_ptr) {
        uint64_t p = (uintptr_t)target->seed_ptr;
        size_t total = 0;
        for (int r = 0; r < target->nregions; ++r) {
            uint64_t lo = (uintptr_t)target->regions[r].ptr, len = target->regions[r].len;
            if (p >= lo && p+4 <= lo+len) {head.seed_location = (uint32_t)(total+p-lo); break;}
            total += len;
        }
        if (head.seed_location == LAB_DISK_END) return false;
    }
    if (!lab_disk_put(&io, &head, sizeof head)) return false;
    bool ok = true;
    size_t old_at = 0, new_at = 0;
    for (int r = 0; r < head.regions && ok; ++r) {
        const Region *a = &initial->regions[r], *b = &target->regions[r];
        if (a->ptr != b->ptr || strcmp(a->name, b->name) || strlen(a->name) >= 16) { ok = false; break; }
        LabDiskRegion info = {{0}, (uintptr_t)a->ptr, (uint32_t)a->len, (uint32_t)b->len};
        strcpy(info.name, a->name);
        ok = lab_disk_put(&io, &info, sizeof info) && lab_disk_region_write(&io, initial->buf+old_at, a->len,
                target->buf+new_at, b->len);
        if (!ok) fprintf(stderr, "Training checkpoint could not encode region %s\n", a->name);
        old_at += a->len;
        new_at += b->len;
    }
    return ok && fwrite(&io.hash, sizeof io.hash, 1, f) == 1;
}

static bool lab_disk_read(FILE* f, const Snapshot* initial, Snapshot* target)
{
    LabDiskStream io = {f, UINT64_C(14695981039346656037)};
    LabDiskHeader head;
    if (!initial->buf || !lab_disk_get(&io, &head, sizeof head) || memcmp(head.magic, "MLABDS2", 8) ||
        head.first != initial->frame || head.frame < head.first || head.scene != initial->scene ||
        head.regions != initial->nregions || head.regions < 4 || head.regions > MAX_REGIONS ||
        head.initial_size != initial->used || !head.size || head.size > LAB_DISK_MAX_BYTES) return false;
    if (initial->buf != lab_disk_boot.initial || memcmp(head.layout, lab_disk_boot.layout, sizeof head.layout) ||
        head.initial_graph != lab_disk_boot.graph) return false;
    Snapshot next = {.frame=head.frame, .scene=head.scene, .nregions=head.regions, .seed_val=head.seed_value,
                     .barrier=head.barrier, .cap=head.size, .used=head.size, .faulted=head.size};
    next.buf = malloc(next.used);
    if (!next.buf) return false;
    next.seed_ptr = head.seed_location == LAB_DISK_END ? initial->seed_ptr : NULL;
    size_t from = 0, to = 0;
    bool ok = true;
    for (int r = 0; r < head.regions && ok; ++r) {
        const Region* a = &initial->regions[r];
        LabDiskRegion info;
        if (!lab_disk_get(&io, &info, sizeof info) || !memchr(info.name, 0, sizeof info.name) ||
            strcmp(info.name, a->name) || info.address != (uintptr_t)a->ptr ||
            info.initial_length != a->len || info.length > next.used-to ||
            (r < 4 ? info.length != a->len : info.length > training_disk_heap_capacity(a->name, a->ptr))) {
            ok = false; break;
        }
        size_t len = info.length;
        next.regions[r] = *a;
        next.regions[r].len = len;
        if (head.seed_location != LAB_DISK_END && head.seed_location >= to && (uint64_t)head.seed_location+4 <= to+len)
            next.seed_ptr = (u32*)((uint8_t*)a->ptr + (head.seed_location-to));
        uint8_t* dest = next.buf + to;
        memcpy(dest, initial->buf + from, a->len < len ? a->len : len);
        if (len > a->len) memset(dest+a->len, 0, len-a->len);
        size_t cursor = 0;
        for (;;) {
            LabDiskRun run;
            if (!lab_disk_get(&io, &run, sizeof run)) { ok = false; break; }
            if (run.offset == LAB_DISK_END) { ok = run.length == 0; break; }
            if (run.offset < cursor || (run.offset & 7) || run.offset >= len) { ok = false; break; }
            if (run.length) {
                if (run.length > len-run.offset || !lab_disk_get(&io, dest+run.offset, run.length)) { ok = false; break; }
                cursor = (size_t)run.offset + run.length;
            } else {
                uint32_t source;
                if (len-run.offset < 8 || !lab_disk_get(&io, &source, sizeof source) ||
                    source > initial->used || initial->used-source < 8) { ok = false; break; }
                uint64_t binding;
                memcpy(&binding, initial->buf+source, 8);
                if (!training_disk_external(binding)) { ok = false; break; }
                memcpy(dest+run.offset, &binding, 8);
                cursor = (size_t)run.offset + 8;
            }
        }
        from += a->len;
        to += len;
    }
    uint64_t expected;
    if (!ok || !next.seed_ptr || to != next.used || fread(&expected, sizeof expected, 1, f) != 1 ||
        expected != io.hash || snapshot_unusable(&next)) { free(next.buf); return false; }
    free(target->buf);
    *target = next;
    return true;
}
#else
static void lab_disk_prepare_writer(const Snapshot* initial) {}
static bool lab_disk_write(FILE* f, const Snapshot* initial, const Snapshot* target) { return false; }
static bool lab_disk_read(FILE* f, const Snapshot* initial, Snapshot* target) { return false; }
#endif
