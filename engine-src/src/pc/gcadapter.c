/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Wii U / Switch GameCube controller adapter (WUP-028; Mayflash in Wii U
 * mode presents the same device), read directly so the game gets the
 * controller's raw 8-bit values.
 *
 * SDL3's hidapi GameCube driver rescales every axis from an assumed 128+-88
 * range that then grows to whatever it observes (SDL_hidapi_gamecube.c
 * ResetAxisRange / READ_AXIS -> HIDAPI_RemapVal), and aurora divides that back
 * to 8 bits: a stick at raw +80 reaches the game as +116, a trigger reads 0
 * until half travel, and the scale moves mid-session. Melee's dash, tilt and
 * light-shield thresholds are all in raw units, so the adapter is read here:
 * 37-byte 0x21 reports through SDL's hidapi (SDL_hid_*, no new dependency;
 * SDL routes this VID/PID to its libusb backend on every platform, see
 * SDL_hidapi.c SDL_libusb_required[]), drained by a dedicated input worker,
 * origin-relative like the GC SDK's PADRead, published as virtual pad status.
 * Adapter slot N is always PAD port N.
 *
 * MELEE_GC_ADAPTER=0 hands the adapter back to SDL's driver.
 */
#include "pc/pc.h"
#include "pc/input_history.h"

#include <dolphin/pad.h>
/* rumble.h references DiscU16 (on-disc rumble stream); disc.h defines it for
 * this C TU, which is not force-included with compat.h like the game code. */
#include "pc/disc.h"
#include <sysdolphin/baselib/rumble.h>

#include <SDL3/SDL.h>

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#define GC_VID 0x057E
#define GC_PID 0x0337
#define GC_SLOTS 4
#define GC_REPORT 37 /* 0x21 + 4 x 9 slot bytes */
#define GC_SLOT_WIRED 0x10
#define GC_SLOT_WIRELESS 0x20
#define GC_SLOT_RUMBLE_POWER 0x04

/* Game-side motor state (sysdolphin/baselib/rumble.c). last_status is what
 * the game last asked PADControlMotor for: 0 hard stop, 1 stop, 2 rumble.
 * aurora's PADControlMotor only talks to SDL gamepads, so the raw path reads
 * the same state here instead of threading a new hook through aurora. */
extern HSD_RumbleData HSD_Rumble_804C22E0[GC_SLOTS];

static bool s_enabled;
static SDL_hid_device* s_dev;
static SDL_Thread* s_read_thread;
static SDL_Thread* s_write_thread;
static SDL_Mutex* s_device_lock; /* handle lifetime vs writes; never held by reads */
static SDL_Semaphore* s_rumble_changed;
static atomic_bool s_running;
static atomic_bool s_device_open;
static unsigned s_generation; /* protected by s_device_lock */
static _Atomic unsigned char s_rumble_capable;
/* SDL_hid_device_change_count() at the last look for the adapter; 0 = never. */
static Uint32 s_hid_changes;
/* Looks left at an adapter that enumerates but will not open yet. */
static int s_open_retries;
static bool s_warned_open;
static uint8_t s_rumble[1 + GC_SLOTS] = {0x11};

#if !defined(_WIN32) && !defined(__APPLE__)
#include <dirent.h>
#include <stdio.h>
static bool check_usb_device_attached(uint16_t vid, uint16_t pid) {
    DIR* dir = opendir("/sys/bus/usb/devices");
    if (dir == NULL) {
        return false;
    }
    struct dirent* ent;
    char path[256];
    char buf[16];
    char target_vid[8], target_pid[8];
    snprintf(target_vid, sizeof(target_vid), "%04x", vid);
    snprintf(target_pid, sizeof(target_pid), "%04x", pid);
    bool found = false;

    while ((ent = readdir(dir)) != NULL) {
        if (ent->d_name[0] == '.') {
            continue;
        }
        snprintf(path, sizeof(path), "/sys/bus/usb/devices/%s/idVendor", ent->d_name);
        FILE* f = fopen(path, "r");
        if (f == NULL) {
            continue;
        }
        if (fgets(buf, sizeof(buf), f) && strncmp(buf, target_vid, 4) == 0) {
            fclose(f);
            snprintf(path, sizeof(path), "/sys/bus/usb/devices/%s/idProduct", ent->d_name);
            f = fopen(path, "r");
            if (f != NULL && fgets(buf, sizeof(buf), f) && strncmp(buf, target_pid, 4) == 0) {
                found = true;
                fclose(f);
                break;
            }
        }
        if (f != NULL) {
            fclose(f);
        }
    }
    closedir(dir);
    return found;
}
#endif

/* Poll-thread state. */
static PADStatus s_status[GC_SLOTS];
static bool s_present[GC_SLOTS];
static uint8_t s_origin[GC_SLOTS][6];
static uint64_t s_combo_since[GC_SLOTS]; /* X+Y+Start held since (ns), 0 = not held */

/* Publish a complete report under a short copy-only lock. Device I/O and
 * parsing remain worker-owned; virtual pads are written only by the main thread. */
static atomic_flag s_snapshot_lock = ATOMIC_FLAG_INIT;
static PADStatus s_published_status[GC_SLOTS];
static bool s_published_present[GC_SLOTS];
static _Atomic unsigned char s_motor_request[GC_SLOTS];
static uint64_t s_drain_ns, s_sequence; /* input worker */
static uint64_t s_published_drain_ns, s_published_sequence; /* snapshot lock */
static PADStatus s_frame_status[GC_SLOTS]; /* main-thread boundary copy */
static bool s_frame_present[GC_SLOTS];
#define GC_AGE_WINDOW 600
static uint64_t s_drain_age_ns[GC_AGE_WINDOW]; /* main thread only */
static unsigned s_age_count, s_age_index;
static uint64_t s_consumed_sequence, s_repeated_samples;
static _Atomic uint64_t s_batches, s_largest_batch;

static void lock_snapshot(void) {
    while (atomic_flag_test_and_set_explicit(&s_snapshot_lock, memory_order_acquire)) {
    }
}

static void unlock_snapshot(void) {
    atomic_flag_clear_explicit(&s_snapshot_lock, memory_order_release);
}

static void publish_snapshot(void) {
    lock_snapshot();
    memcpy(s_published_status, s_status, sizeof(s_status));
    memcpy(s_published_present, s_present, sizeof(s_present));
    s_published_drain_ns = s_drain_ns;
    s_published_sequence = s_sequence;
    unlock_snapshot();
}

/* Cross-thread snapshot for the HUD: raw[6] | present<<48 | wireless<<49. */
static _Atomic uint64_t s_raw[GC_SLOTS];
static _Atomic uint64_t s_reports;

void pc_gcadapter_init(void) {
    const char* env = getenv("MELEE_GC_ADAPTER");
    s_enabled = !(env != NULL && env[0] == '0');
    if (s_enabled) {
        /* Set before SDL_Init(SDL_INIT_JOYSTICK): SDL's driver must not open
         * the adapter, or its rescaled copy would win the virtual-pad merge. */
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_GAMECUBE, "0");
    }
}

static void clear_slot(int i) {
    s_present[i] = false;
    memset(&s_status[i], 0, sizeof(s_status[i]));
    s_combo_since[i] = 0;
    atomic_store_explicit(&s_raw[i], 0, memory_order_relaxed);
}

#include "training_adapter.inc"

static void try_open(void) {
    SDL_hid_device* candidate;
    /* Serialise against SDL's own hidapi enumeration (same udev/libusb
     * contexts, and the udev monitor the change count drains), which runs
     * under the joystick lock. */
    SDL_LockJoysticks();
    /* Enumerating opens every HID interface on Windows to read its ids: with
     * an Xbox Wireless Adapter controller attached that is ~380 ms a pass, all
     * under the joystick lock PADRead needs while the game thread holds the
     * interrupt lock the audio thread waits on, so a once-a-second retry froze
     * sound and picture every second (issue #90). Look only when a device came
     * or went, plus a few seconds more for an adapter that enumerates but will
     * not open yet (udev may still be applying its permissions), and only
     * enumerate once: SDL_hid_open is a second enumeration of its own. */
    const Uint32 changes = SDL_hid_device_change_count();
    if (changes != s_hid_changes) {
        s_hid_changes = changes;
        s_open_retries = 5;
    } else if (s_open_retries == 0) {
        SDL_UnlockJoysticks();
        return;
    }
    bool attached;
    candidate = lab_open_pad(changes, &attached);
    SDL_UnlockJoysticks();
    s_open_retries = attached ? s_open_retries - 1 : 0;
    if (candidate == NULL) {
        if (attached && !s_warned_open) {
            s_warned_open = true;
            pc_log_line("GC adapter: WUP-028 attached but could not be opened: %s"
#if defined(__APPLE__)
                        " (check GCAdapterDriver / USB permissions if macOS IOHIDFamily claimed "
                        "the adapter)"
#elif !defined(_WIN32)
                        " (udev rule: SUBSYSTEM==\"usb\", ATTRS{idVendor}==\"057e\", "
                        "ATTRS{idProduct}==\"0337\", MODE=\"0666\")"
#endif
                ,
                SDL_GetError());
        }
#if !defined(_WIN32) && !defined(__APPLE__)
        else if (!attached && !s_warned_open && check_usb_device_attached(GC_VID, GC_PID))
        {
            s_warned_open = true;
            pc_log_line(
                "GC adapter: WUP-028 detected on USB bus, but not accessible through hidapi (%s)"
                " (ensure libusb-1.0 is installed and udev rules grant access)",
                SDL_GetError());
        }
#endif
    }
    if (!candidate) return;
    /* Start streaming (same init as SDL's driver). */
    const uint8_t init = 0x13;
    if (SDL_hid_write(candidate, &init, 1) != 1) {
        pc_log_line("GC adapter: init write failed: %s", SDL_GetError());
        SDL_hid_close(candidate);
        candidate = NULL;
        return;
    }
    SDL_LockMutex(s_device_lock);
    s_dev = candidate;
    ++s_generation;
    atomic_store_explicit(&s_device_open, true, memory_order_release);
    SDL_UnlockMutex(s_device_lock);
    SDL_SignalSemaphore(s_rumble_changed);
    s_warned_open = false;
    pc_log_line(
        "GC adapter: WUP-028 opened, raw USB path active (dedicated report reader) (MELEE_GC_ADAPTER=0 to use SDL)");
}

static void close_dev(const char* why) {
    pc_log_line("GC adapter: %s", why);
    SDL_LockMutex(s_device_lock);
    SDL_hid_close(s_dev);
    s_dev = NULL;
    atomic_store_explicit(&s_device_open, false, memory_order_release);
    SDL_UnlockMutex(s_device_lock);
    for (int i = 0; i < GC_SLOTS; i++) {
        clear_slot(i);
    }
    s_drain_ns = 0;
    atomic_store_explicit(&s_rumble_capable, 0, memory_order_relaxed);
    publish_snapshot();
    pc_input_history_record(PC_INPUT_SOURCE_GC, SDL_GetTicksNS(), s_status, 0);
}

static s8 rel8(uint8_t v, uint8_t origin) {
    const int d = (int)v - (int)origin;
    return (s8)(d < -128 ? -128 : d > 127 ? 127 : d);
}

static u8 relu8(uint8_t v, uint8_t origin) {
    return v > origin ? (u8)(v - origin) : 0;
}

/* One 9-byte slot: [status][buttons][buttons][sx][sy][cx][cy][L][R]. */
static void parse_slot(int i, const uint8_t* s, uint64_t now_ns) {
    const bool present = (s[0] & (GC_SLOT_WIRED | GC_SLOT_WIRELESS)) != 0;
    if (!present) {
        if (s_present[i]) {
            pc_log_line("GC adapter: port %d controller removed", i + 1);
            clear_slot(i);
        }
        return;
    }
    if (!s_present[i]) {
        /* A real controller captures its origin at power-on; the adapter does
         * not forward it, so take the first report, as Dolphin does. */
        memcpy(s_origin[i], s + 3, 6);
        s_present[i] = true;
        pc_log_line("GC adapter: port %d %s controller, origin %u,%u c %u,%u L %u R %u", i + 1,
            s[0] & GC_SLOT_WIRELESS ? "wireless" : "wired", s[3], s[4], s[5], s[6], s[7], s[8]);
    }

    u16 b = 0;
    if (s[1] & 0x01)
        b |= PAD_BUTTON_A;
    if (s[1] & 0x02)
        b |= PAD_BUTTON_B;
    if (s[1] & 0x04)
        b |= PAD_BUTTON_X;
    if (s[1] & 0x08)
        b |= PAD_BUTTON_Y;
    if (s[1] & 0x10)
        b |= PAD_BUTTON_LEFT;
    if (s[1] & 0x20)
        b |= PAD_BUTTON_RIGHT;
    if (s[1] & 0x40)
        b |= PAD_BUTTON_DOWN;
    if (s[1] & 0x80)
        b |= PAD_BUTTON_UP;
    if (s[2] & 0x01)
        b |= PAD_BUTTON_START;
    if (s[2] & 0x02)
        b |= PAD_TRIGGER_Z;
    if (s[2] & 0x04)
        b |= PAD_TRIGGER_R;
    if (s[2] & 0x08)
        b |= PAD_TRIGGER_L;

    /* X+Y+Start for 3 s recentres, the combo the controller itself honours. */
    const u16 combo = PAD_BUTTON_X | PAD_BUTTON_Y | PAD_BUTTON_START;
    if ((b & combo) == combo) {
        if (s_combo_since[i] == 0) {
            s_combo_since[i] = now_ns;
        } else if (now_ns - s_combo_since[i] >= 3000000000ull) {
            memcpy(s_origin[i], s + 3, 6);
            s_combo_since[i] = now_ns;
            pc_log_line("GC adapter: port %d recentred", i + 1);
        }
    } else {
        s_combo_since[i] = 0;
    }

    PADStatus* st = &s_status[i];
    st->button = b;
    st->stickX = rel8(s[3], s_origin[i][0]);
    st->stickY = rel8(s[4], s_origin[i][1]);
    st->substickX = rel8(s[5], s_origin[i][2]);
    st->substickY = rel8(s[6], s_origin[i][3]);
    st->triggerLeft = relu8(s[7], s_origin[i][4]);
    st->triggerRight = relu8(s[8], s_origin[i][5]);
    st->err = PAD_ERR_NONE;

    uint64_t snap = 0;
    for (int k = 0; k < 6; k++) {
        snap |= (uint64_t)s[3 + k] << (8 * k);
    }
    snap |= 1ull << 48;
    if (s[0] & GC_SLOT_WIRELESS) {
        snap |= 1ull << 49;
    }
    atomic_store_explicit(&s_raw[i], snap, memory_order_relaxed);
}

/* Only the output worker touches this buffer or performs steady-state writes.
 * The lifetime lock excludes close/open; input reads never take it. */
static void update_rumble(void) {
    static const uint8_t k_motor[3] = {2, 0, 1};
    static unsigned last_generation;
    uint8_t desired[1 + GC_SLOTS] = {0x11};
    unsigned char capable = atomic_load_explicit(&s_rumble_capable, memory_order_relaxed);
    for (int i = 0; i < GC_SLOTS; i++) {
        unsigned char motor = atomic_load_explicit(&s_motor_request[i], memory_order_relaxed);
        if ((capable & (1u << i)) && motor < 3) desired[1 + i] = k_motor[motor];
    }
    SDL_LockMutex(s_device_lock);
    if (s_dev && (s_generation != last_generation || memcmp(desired, s_rumble, sizeof desired))) {
        if (SDL_hid_write(s_dev, desired, sizeof desired) != (int)sizeof desired) {
            pc_log_line("GC adapter: rumble write failed: %s", SDL_GetError());
        } else {
            /* A failed/short transfer has not changed the hardware. Retry on
             * the output worker's next wake, even if the command is unchanged. */
            memcpy(s_rumble, desired, sizeof desired);
            last_generation = s_generation;
        }
    }
    SDL_UnlockMutex(s_device_lock);
}

static void read_reports(void) {
    uint8_t pkt[64];
    uint64_t batch = 0;
    unsigned char capable = 0;
    /* SDL/libusb already receives asynchronously. Wake when its queue gets
     * a report, then drain that queue to the newest complete adapter report.
     * No generic joystick work or rumble transfer runs in this worker. */
    int n = SDL_hid_read_timeout(s_dev, pkt, sizeof pkt, 16);
    while (n > 0) {
        if (n >= GC_REPORT && pkt[0] == 0x21) {
            /* Calibration and detach/reconnect belong to the packet stream.
             * Keep the first connection's origin even if newer reports are
             * already queued. Retain every report for historical frame reads. */
            const uint64_t now = SDL_GetTicksNS();
            capable = 0;
            for (int i = 0; i < GC_SLOTS; i++) {
                const uint8_t* slot = pkt + 1 + 9 * i;
                parse_slot(i, slot, now);
                if ((slot[0] & (GC_SLOT_WIRED | GC_SLOT_RUMBLE_POWER)) ==
                    (GC_SLOT_WIRED | GC_SLOT_RUMBLE_POWER)) capable |= 1u << i;
            }
            unsigned present = 0;
            for (int i = 0; i < GC_SLOTS; ++i) if (s_present[i]) present |= 1u << i;
            pc_input_history_record(PC_INPUT_SOURCE_GC, now, s_status, present);
            pc_input_history_heartbeat(PC_INPUT_SOURCE_GC, now);
            ++batch;
            atomic_fetch_add_explicit(&s_reports, 1, memory_order_relaxed);
        }
        n = SDL_hid_read_timeout(s_dev, pkt, sizeof pkt, 0);
    }
    if (n < 0) {
        close_dev("adapter removed");
        return;
    }
    if (batch) {
        const uint64_t now = SDL_GetTicksNS();
        s_drain_ns = now; /* native dequeue time, NOT USB/hardware event time */
        s_sequence += batch;
        publish_snapshot();
        atomic_fetch_add_explicit(&s_batches, 1, memory_order_relaxed);
        uint64_t peak = atomic_load_explicit(&s_largest_batch, memory_order_relaxed);
        if (batch > peak) atomic_store_explicit(&s_largest_batch, batch, memory_order_relaxed);
        if (atomic_exchange_explicit(&s_rumble_capable, capable, memory_order_relaxed) != capable)
            SDL_SignalSemaphore(s_rumble_changed);
    }
}

static int SDLCALL read_worker(void* unused) {
    (void)unused;
    /* Preserve the process-local HIGH request this work previously inherited
     * from the generic input thread; no new OS/driver scheduling policy. */
    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_HIGH);
    uint64_t next_scan = 0;
    while (atomic_load_explicit(&s_running, memory_order_acquire)) {
        if (!s_dev) {
            uint64_t now = SDL_GetTicksNS();
            if (now >= next_scan) { try_open(); next_scan = now + 1000000000ull; }
            if (!s_dev) { SDL_Delay(10); continue; }
        }
        read_reports();
    }
    return 0;
}

static int SDLCALL write_worker(void* unused) {
    (void)unused;
    while (atomic_load_explicit(&s_running, memory_order_acquire)) {
        SDL_WaitSemaphoreTimeout(s_rumble_changed, 100);
        if (atomic_load_explicit(&s_running, memory_order_acquire)) update_rumble();
    }
    return 0;
}

void pc_gcadapter_start(void) {
    if (!s_enabled || s_read_thread || s_write_thread) return;
    s_open_retries = 5;
    s_device_lock = SDL_CreateMutex();
    s_rumble_changed = SDL_CreateSemaphore(0);
    if (!s_device_lock || !s_rumble_changed) {
        pc_log_line("GC adapter: cannot create raw USB worker synchronization: %s", SDL_GetError());
        pc_gcadapter_shutdown();
        return;
    }
    atomic_store_explicit(&s_running, true, memory_order_release);
    s_write_thread = SDL_CreateThread(write_worker, "Melee-GC-Rumble", NULL);
    if (s_write_thread) s_read_thread = SDL_CreateThread(read_worker, "Melee-GC-Input", NULL);
    if (!s_read_thread || !s_write_thread) {
        pc_log_line("GC adapter: cannot start raw USB workers: %s", SDL_GetError());
        pc_gcadapter_shutdown();
    }
}

void pc_gcadapter_start_training(void) {
    s_enabled = true;
    pc_gcadapter_start();
}

void pc_gcadapter_shutdown(void) {
    atomic_store_explicit(&s_running, false, memory_order_release);
    if (s_rumble_changed) SDL_SignalSemaphore(s_rumble_changed);
    if (s_read_thread) { SDL_WaitThread(s_read_thread, NULL); s_read_thread = NULL; }
    if (s_write_thread) { SDL_WaitThread(s_write_thread, NULL); s_write_thread = NULL; }
    /* Both workers have stopped; no outstanding API user can race this close. */
    if (s_dev) close_dev("raw USB workers stopped");
    if (s_rumble_changed) { SDL_DestroySemaphore(s_rumble_changed); s_rumble_changed = NULL; }
    if (s_device_lock) { SDL_DestroyMutex(s_device_lock); s_device_lock = NULL; }
}

/* Called at the main-thread input boundary before PADRead. Port 1 is merged
 * with keyboard/touch by keyboard.c; this function owns ports 2 through 4. */
void pc_gcadapter_apply(void) {
    PADStatus status[GC_SLOTS];
    bool present[GC_SLOTS];
    lock_snapshot();
    memcpy(status, s_published_status, sizeof(status));
    memcpy(present, s_published_present, sizeof(present));
    uint64_t drain_ns = s_published_drain_ns;
    uint64_t sequence = s_published_sequence;
    unlock_snapshot();
    memcpy(s_frame_status, status, sizeof status);
    memcpy(s_frame_present, present, sizeof present);
    if (drain_ns && (present[0] || present[1] || present[2] || present[3])) {
        uint64_t now = SDL_GetTicksNS();
        s_drain_age_ns[s_age_index] = now > drain_ns ? now - drain_ns : 0;
        s_age_index = (s_age_index + 1) % GC_AGE_WINDOW;
        if (s_age_count < GC_AGE_WINDOW) ++s_age_count;
        if (sequence == s_consumed_sequence) ++s_repeated_samples;
        s_consumed_sequence = sequence;
    }
    bool changed = false;
    for (int i = 0; i < GC_SLOTS; i++) {
        unsigned char motor = HSD_Rumble_804C22E0[i].last_status;
        if (atomic_exchange_explicit(&s_motor_request[i], motor, memory_order_relaxed) != motor)
            changed = true;
        if (i != 0) {
            if (present[i]) {
                PADSetVirtualStatus((u32)i, &status[i]);
            } else {
                PADClearVirtualStatus((u32)i);
            }
        }
    }
    if (changed && s_rumble_changed) SDL_SignalSemaphore(s_rumble_changed);
}

bool pc_gcadapter_frame_status(int port, PADStatus* out) {
    if (port < 0 || port >= GC_SLOTS || out == NULL || !s_frame_present[port]) return false;
    *out = s_frame_status[port];
    return true;
}

void pc_gcadapter_timing(PcGCAdapterTiming* out) {
    if (!out) return;
    *out = (PcGCAdapterTiming){0};
    out->reports = atomic_load_explicit(&s_reports, memory_order_relaxed);
    out->batches = atomic_load_explicit(&s_batches, memory_order_relaxed);
    out->largest_batch = atomic_load_explicit(&s_largest_batch, memory_order_relaxed);
    out->consumed_sequence = s_consumed_sequence;
    out->repeated_samples = s_repeated_samples;
    out->age_samples = s_age_count;
    uint64_t total = 0, maximum = 0;
    for (unsigned i = 0; i < s_age_count; ++i) {
        total += s_drain_age_ns[i];
        if (s_drain_age_ns[i] > maximum) maximum = s_drain_age_ns[i];
    }
    out->drain_age_mean_ms = s_age_count ? (double)total / s_age_count / 1e6 : 0;
    out->drain_age_max_ms = (double)maximum / 1e6;
}

bool pc_gcadapter_status(int port, PADStatus* out) {
    if (port < 0 || port >= GC_SLOTS || out == NULL) {
        return false;
    }
    lock_snapshot();
    const bool present = s_published_present[port];
    if (present) {
        *out = s_published_status[port];
    }
    unlock_snapshot();
    return present;
}

void pc_gcadapter_connection(PcGCAdapterConnection* out) {
    if (!out) return;
    *out = (PcGCAdapterConnection){0};
    out->enabled = s_enabled;
    out->opened = atomic_load_explicit(&s_device_open, memory_order_acquire);
    out->reports = atomic_load_explicit(&s_reports, memory_order_relaxed);
    lock_snapshot();
    memcpy(out->connected, s_published_present, sizeof out->connected);
    out->latest_sequence = s_published_sequence;
    uint64_t drained = s_published_drain_ns;
    unlock_snapshot();
    uint64_t now = SDL_GetTicksNS();
    out->latest_drain_age_ms = drained ? (double)(now > drained ? now - drained : 0) / 1e6 : -1;
}

bool pc_gcadapter_raw(int port, uint8_t raw[6], bool* wireless) {
    if (port < 0 || port >= GC_SLOTS) {
        return false;
    }
    const uint64_t snap = atomic_load_explicit(&s_raw[port], memory_order_relaxed);
    if (!(snap & (1ull << 48))) {
        return false;
    }
    for (int k = 0; k < 6; k++) {
        raw[k] = (uint8_t)(snap >> (8 * k));
    }
    if (wireless != NULL) {
        *wireless = (snap & (1ull << 49)) != 0;
    }
    return true;
}

uint64_t pc_gcadapter_report_count(void) {
    return atomic_load_explicit(&s_reports, memory_order_relaxed);
}
