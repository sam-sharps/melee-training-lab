/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "async_log.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <signal.h>
#include <pthread.h>
#endif
#if defined(__APPLE__)
#include <os/log.h>
#elif defined(__ANDROID__)
#include <android/log.h>
#endif

namespace {
constexpr size_t Capacity = 1024;
constexpr size_t MessageBytes = 2048;
struct Record {
    double time_ms;
    int level;
    bool game, raw;
    char module[128];
    char message[MessageBytes];
};
struct State {
    std::mutex mutex, shutdown_mutex;
    std::condition_variable wake, initialized;
    std::array<Record, Capacity> records;
    size_t head = 0, tail = 0, count = 0;
    bool stop = false, ready = false;
    std::atomic<bool> accepting{false};
    std::thread worker;
    std::string path;
#ifdef PC_ASYNC_LOG_TESTING
    PcAsyncLogTestSink test_sink = nullptr;
    void* test_context = nullptr;
#endif
};
/* Retain queue storage until process exit: late shutdown callbacks can safely
 * reject a record after the worker joins, without touching destroyed mutexes. */
std::atomic<State*> g_state{nullptr};
std::once_flag g_initialize;
std::atomic<uint64_t> g_dropped{0};
std::atomic<int> g_file{-1};
std::atomic<int> g_stdout{-1}, g_stderr{-1};
std::atomic<int64_t> g_epoch{0};
#ifdef PC_ASYNC_LOG_TESTING
PcAsyncLogTestSink g_test_sink = nullptr;
void* g_test_context = nullptr;
#endif

void raw_write(int fd, const char* bytes, size_t length) {
    while (fd >= 0 && length != 0) {
#if defined(_WIN32)
        const int n = _write(fd, bytes, static_cast<unsigned>(length));
#else
        const ssize_t n = write(fd, bytes, length);
#endif
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        bytes += n;
        length -= static_cast<size_t>(n);
    }
}

/* Console descriptors are owned for the rest of the process, including fatal
 * output after normal shutdown. Do not close/reuse handles visible to a crash
 * path. These are not inherited by child processes.
 *
 * POSIX dup shares file status flags: O_NONBLOCK applies to this process's
 * redirected stdout/stderr too. That is intentional best-effort diagnostic
 * output; regular files are unaffected. Windows anonymous pipe writes cannot
 * be bounded portably, so skip that console sink and retain the file/native
 * sink. The file is authoritative, including under PowerShell redirection. */
int console_descriptor(int original) {
#if defined(_WIN32)
    const intptr_t handle = _get_osfhandle(original);
    if (handle == -1 || handle == -2 || GetFileType(reinterpret_cast<HANDLE>(handle)) == FILE_TYPE_PIPE)
        return -1;
    const int fd = _dup(original);
    if (fd >= 0) SetHandleInformation(reinterpret_cast<HANDLE>(_get_osfhandle(fd)), HANDLE_FLAG_INHERIT, 0);
    return fd;
#else
    const int fd = dup(original);
    if (fd < 0) return -1;
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    struct stat status{};
    if (fstat(fd, &status) != 0) { close(fd); return -1; }
    if (S_ISFIFO(status.st_mode) || S_ISSOCK(status.st_mode)) {
        const int flags = fcntl(fd, F_GETFL, 0);
        if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) { close(fd); return -1; }
    }
    return fd;
#endif
}

/* Before logger initialization, never block an emergency on an inherited pipe.
 * After initialization use the stable nonblocking duplicate, even after join. */
int emergency_console() {
    const int owned = g_stderr.load(std::memory_order_acquire);
    if (owned >= 0) return owned;
#if defined(_WIN32)
    const intptr_t handle = _get_osfhandle(2);
    if (handle == -1 || handle == -2 || GetFileType(reinterpret_cast<HANDLE>(handle)) == FILE_TYPE_PIPE)
        return -1;
#else
    struct stat status{};
    if (fstat(2, &status) != 0) return -1;
    if (S_ISFIFO(status.st_mode) || S_ISSOCK(status.st_mode)) return -1;
#endif
    return 2;
}

double now_ms() {
    const auto now = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    int64_t epoch = g_epoch.load(std::memory_order_relaxed);
    if (epoch == 0) {
        int64_t empty = 0;
        g_epoch.compare_exchange_strong(empty, now, std::memory_order_relaxed);
        epoch = g_epoch.load(std::memory_order_relaxed);
    }
    return static_cast<double>(now - epoch) / 1e6;
}

void output(State& state, const Record& record) {
    static const char* const names[] = {"DEBUG", "INFO", "WARN", "ERROR", "FATAL"};
    char line[MessageBytes + 192];
    const int level = std::clamp(record.level, 0, 4);
    const int used = record.raw ? std::snprintf(line, sizeof line, "%s", record.message)
        : record.game
        ? std::snprintf(line, sizeof line, "[%9.3f] %s\n", record.time_ms, record.message)
        : std::snprintf(line, sizeof line, "[%9.3f] [%s] %s: %s\n", record.time_ms,
              names[level], record.module, record.message);
    const size_t length = used > 0 ? std::min(static_cast<size_t>(used), sizeof line - 1) : 0;
#ifdef PC_ASYNC_LOG_TESTING
    if (state.test_sink != nullptr) {
        state.test_sink(line, length, state.test_context);
        return;
    }
#else
    (void)state;
#endif
#if defined(__APPLE__)
    if (record.game) {
        os_log_with_type(OS_LOG_DEFAULT, OS_LOG_TYPE_DEFAULT, "[Melee] %{public}s", record.message);
    } else {
        os_log_with_type(OS_LOG_DEFAULT, level >= 3 ? OS_LOG_TYPE_ERROR : OS_LOG_TYPE_DEFAULT,
            "[Aurora:%{public}s] %{public}s", record.module, record.message);
    }
#elif defined(__ANDROID__)
    static const int priorities[] = {ANDROID_LOG_DEBUG, ANDROID_LOG_INFO, ANDROID_LOG_WARN,
                                    ANDROID_LOG_ERROR, ANDROID_LOG_FATAL};
    __android_log_print(priorities[level], record.game ? "Melee" : "Aurora", "%s", line);
#endif
    raw_write((record.game && !record.raw) || level >= 3
        ? g_stderr.load(std::memory_order_relaxed) : g_stdout.load(std::memory_order_relaxed), line, length);
    raw_write(g_file.load(std::memory_order_relaxed), line, length);
}

void report_drops(State& state, uint64_t& reported) {
    const uint64_t total = g_dropped.load(std::memory_order_relaxed);
    if (total == reported) return;
    Record record{};
    record.game = true;
    record.level = 2;
    record.time_ms = now_ms();
    std::snprintf(record.message, sizeof record.message,
        "async-log: dropped %llu diagnostic records (queue full/busy/closed), total %llu",
        static_cast<unsigned long long>(total - reported), static_cast<unsigned long long>(total));
    output(state, record);
    reported = total;
}

void run(State* state) {
#if !defined(_WIN32)
    // A closed pipe must not terminate the game from this diagnostic worker.
    sigset_t blocked;
    sigemptyset(&blocked);
    sigaddset(&blocked, SIGPIPE);
    pthread_sigmask(SIG_BLOCK, &blocked, nullptr);
#endif
    int fd = -1;
    if (!state->path.empty()) {
#if defined(_WIN32)
        fd = _open(state->path.c_str(), _O_WRONLY | _O_CREAT | _O_TRUNC | _O_APPEND | _O_BINARY | _O_NOINHERIT,
            _S_IREAD | _S_IWRITE);
#else
        fd = open(state->path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_APPEND | O_CLOEXEC, 0666);
#endif
    }
    g_file.store(fd, std::memory_order_release);
    {
        std::lock_guard lock(state->mutex);
        state->ready = true;
    }
    state->initialized.notify_one();
    uint64_t reported = 0;
    for (;;) {
        Record record;
        {
            std::unique_lock lock(state->mutex);
            if (state->count == 0) {
                lock.unlock();
                report_drops(*state, reported);
                lock.lock();
            }
            state->wake.wait(lock, [&] { return state->count != 0 || state->stop; });
            if (state->count == 0 && state->stop) break;
            record = state->records[state->head];
            state->head = (state->head + 1) % Capacity;
            --state->count;
        }
        /* The queue lock is never held during a filesystem/console/platform sink. */
        output(*state, record);
    }
    report_drops(*state, reported);
    /* Raw writes have no userspace buffer to flush. Retain this descriptor
     * until process exit: a concurrent or later fatal handler must never see
     * a closed/reused descriptor. O_CLOEXEC/_O_NOINHERIT prevents leakage. */
}
} // namespace

extern "C" bool pc_async_log_initialize(const char* path) {
    std::call_once(g_initialize, [path] {
        try {
            auto* state = new State;
            g_state.store(state, std::memory_order_release);
            state->path = path != nullptr ? path : "";
            g_stdout.store(console_descriptor(1), std::memory_order_release);
            g_stderr.store(console_descriptor(2), std::memory_order_release);
#ifdef PC_ASYNC_LOG_TESTING
            state->test_sink = g_test_sink;
            state->test_context = g_test_context;
#endif
            state->worker = std::thread(run, state);
            std::unique_lock lock(state->mutex);
            state->initialized.wait(lock, [&] { return state->ready; });
            state->accepting.store(true, std::memory_order_release);
            std::atexit(pc_async_log_shutdown);
        } catch (...) {
            static const char failure[] = "async-log: worker unavailable; ordinary diagnostics disabled\n";
            pc_async_log_emergency(failure, sizeof failure - 1);
        }
    });
    State* state = g_state.load(std::memory_order_acquire);
    return state != nullptr && state->accepting.load(std::memory_order_acquire);
}

static bool enqueue(int level, const char* module, const char* message, size_t length, bool raw) {
    /* Timestamp belongs to the producer, not eventual file/pipe drain time. */
    const double timestamp = now_ms();
    State* state = g_state.load(std::memory_order_acquire);
    if (state == nullptr || !state->accepting.load(std::memory_order_acquire)) {
        g_dropped.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    std::unique_lock lock(state->mutex, std::try_to_lock);
    if (!lock.owns_lock() || !state->accepting.load(std::memory_order_relaxed) || state->count == Capacity) {
        g_dropped.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    Record& record = state->records[state->tail];
    record.time_ms = timestamp;
    record.level = level;
    record.game = module == nullptr;
    record.raw = raw;
    if (module != nullptr) {
        size_t n = 0;
        while (n + 1 < sizeof record.module && module[n] != '\0') ++n;
        std::memcpy(record.module, module, n);
        record.module[n] = '\0';
    }
    length = message != nullptr ? std::min(length, sizeof record.message - 1) : 0;
    if (length != 0) std::memcpy(record.message, message, length);
    record.message[length] = '\0';
    state->tail = (state->tail + 1) % Capacity;
    ++state->count;
    lock.unlock();
    state->wake.notify_one();
    return true;
}

extern "C" bool pc_async_log_write(int level, const char* module, const char* message, size_t length) {
    return enqueue(level, module, message, length, false);
}

extern "C" bool pc_async_log_report(const char* message, size_t length) {
    return enqueue(1, nullptr, message, length, true);
}

extern "C" double pc_async_log_now_ms(void) { return now_ms(); }

extern "C" uint64_t pc_async_log_dropped(void) {
    return g_dropped.load(std::memory_order_relaxed);
}

extern "C" void pc_async_log_shutdown(void) {
    State* state = g_state.load(std::memory_order_acquire);
    if (state == nullptr) return;
    std::lock_guard shutdown_lock(state->shutdown_mutex);
    state->accepting.store(false, std::memory_order_release);
    {
        std::lock_guard lock(state->mutex);
        state->stop = true;
    }
    state->wake.notify_one();
    if (state->worker.joinable() && state->worker.get_id() != std::this_thread::get_id()) {
        state->worker.join();
    }
}

extern "C" void pc_async_log_emergency(const char* line, size_t length) {
    /* File first: a broken/blocked console pipe cannot prevent the crash file.
     * No stdio or queue mutex can be held by the thread we are unwinding. */
    raw_write(g_file.load(std::memory_order_acquire), line, length);
    raw_write(emergency_console(), line, length);
}
#ifdef PC_ASYNC_LOG_TESTING
extern "C" void pc_async_log_test_sink(PcAsyncLogTestSink sink, void* context) {
    g_test_sink = sink;
    g_test_context = context;
}
#endif
