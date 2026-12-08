#ifndef PC_PORT_MAPPING_SERVICE_HPP
#define PC_PORT_MAPPING_SERVICE_HPP

#include "port_mapping.h"
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <functional>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <thread>

// Internal platform-independent worker. Router is injectable so lifecycle and
// failure tests execute the same code without touching the developer's router.
namespace pc_upnp {
using Clock = std::chrono::steady_clock;
// MiniUPnPc HTTP reads can each take five seconds. Allow all three cleanup
// attempts plus backoff to finish before an orderly quit gives up.
inline constexpr auto DefaultShutdownWait = std::chrono::seconds(20);
struct Mapping {
    std::string client, port, description;
    bool enabled = false;
    unsigned lease_seconds = 0;
};
class Router {
public:
    std::string local_address;
    virtual ~Router() = default;
    virtual bool discover(std::string& external_ip, std::string& error) = 0;
    virtual int external_ip(std::string& address) = 0;
    virtual int query(uint16_t port, Mapping& mapping) = 0;
    virtual int add(uint16_t port, const std::string& description, unsigned lease) = 0;
    virtual int remove(uint16_t port) = 0;
};

inline bool public_ipv4(const std::string& text) {
    unsigned parts[4]{};
    size_t position = 0;
    for (unsigned& part : parts) {
        const size_t begin = position;
        while (position < text.size() && text[position] >= '0' && text[position] <= '9') {
            part = part * 10 + (text[position++] - '0');
            if (position - begin > 3 || part > 255) return false;
        }
        if (position == begin) return false;
        if (&part != &parts[3]) {
            if (position == text.size() || text[position++] != '.') return false;
        }
    }
    if (position != text.size()) return false;
    const auto a = parts[0], b = parts[1], c = parts[2];
    // RFC1918, CGNAT, loopback, link-local, documentation, benchmarking,
    // multicast and reserved space must never be advertised as a public IP.
    return a != 0 && a != 10 && a != 127 && a < 224 &&
        !(a == 100 && b >= 64 && b <= 127) &&
        !(a == 169 && b == 254) && !(a == 172 && b >= 16 && b <= 31) &&
        !(a == 192 && b == 168) && !(a == 192 && b == 0 && (c == 0 || c == 2)) &&
        !(a == 192 && b == 88 && c == 99) &&
        !(a == 198 && (b == 18 || b == 19 || (b == 51 && c == 100))) &&
        !(a == 203 && b == 0 && c == 113);
}

class Worker : public std::enable_shared_from_this<Worker> {
public:
    using Factory = std::function<std::unique_ptr<Router>()>;
    explicit Worker(Factory factory, Clock::duration renewal, Clock::duration shutdown_wait)
        : factory_(std::move(factory)), renewal_(renewal), shutdown_wait_(shutdown_wait) {}

    void start(uint16_t port) {
        std::lock_guard lock(mutex_);
        if (quitting_) return;
        ++generation_;
        requested_port_ = port;
        status_ = {};
        status_.local_port = status_.external_port = port;
        status_.state = port ? PC_PORT_MAPPING_SEARCHING : PC_PORT_MAPPING_FAILED;
        std::snprintf(status_.message, sizeof(status_.message), "%s",
                      port ? "Opening router port..." : "Choose a port from 1 to 65535.");
        if (!running_) {
            running_ = true;
            try {
                auto self = shared_from_this();
                std::thread([self] {
                    self->run();
                    std::lock_guard lock(self->mutex_);
                    self->running_ = false;
                    self->wake_.notify_all();
                }).detach();
            } catch (...) {
                running_ = false;
                status_.state = PC_PORT_MAPPING_FAILED;
                std::snprintf(status_.message, sizeof(status_.message),
                              "UPnP could not start. Use manual port forwarding.");
            }
        }
        wake_.notify_one();
    }
    void stop() {
        std::lock_guard lock(mutex_);
        ++generation_;
        requested_port_ = 0;
        status_ = {};
        wake_.notify_one();
    }
    PcPortMappingStatus snapshot() {
        std::lock_guard lock(mutex_);
        return status_;
    }
    void shutdown() {
        std::unique_lock lock(mutex_);
        if (quitting_) return;
        quitting_ = true;
        ++generation_;
        requested_port_ = 0;
        status_ = {};
        wake_.notify_one();
        // Router HTTP libraries cannot interrupt every in-flight operation.
        // Keep their state alive on the worker, but never hang process exit.
        // A late Add still runs ownership-checked cleanup if the process lives.
        if (!wake_.wait_for(lock, shutdown_wait_, [this] { return !running_; }))
            std::fprintf(stderr, "upnp: shutdown cleanup timed out; router entry may remain (especially a permanent lease)\n");
    }

private:
    static constexpr unsigned LeaseSeconds = 1200;
    Factory factory_;
    Clock::duration renewal_, shutdown_wait_;
    std::mutex mutex_;
    std::condition_variable wake_;
    bool running_ = false;
    uint64_t generation_ = 0;
    uint16_t requested_port_ = 0;
    bool quitting_ = false;
    PcPortMappingStatus status_{};

    bool current(uint64_t generation) {
        std::lock_guard lock(mutex_);
        return !quitting_ && generation == generation_ && requested_port_ != 0;
    }
    void publish(uint64_t generation, PcPortMappingStatus status,
                 PcPortMappingState state, const std::string& message) {
        status.state = state;
        std::snprintf(status.message, sizeof(status.message), "%s", message.c_str());
        std::lock_guard lock(mutex_);
        if (!quitting_ && generation == generation_) status_ = status;
    }
    static void address(PcPortMappingStatus& status, const std::string& ip) {
        std::snprintf(status.external_ip, sizeof(status.external_ip), "%s", ip.c_str());
        status.public_address = public_ipv4(ip);
        status.address[0] = '\0';
        if (status.public_address)
            std::snprintf(status.address, sizeof(status.address), "%s:%u",
                          status.external_ip, status.external_port);
    }
    static bool owns(const Router& router, const Mapping& mapping,
                     uint16_t port, const std::string& description) {
        return mapping.client == router.local_address &&
            mapping.port == std::to_string(port) && mapping.description == description;
    }
    struct Cleanup {
        Router& router;
        uint16_t port;
        const std::string& description;
        bool attempted = false;
        bool permanent = false;
        bool lease_known = false;
        ~Cleanup() {
            if (!attempted) return;
            // Add may have succeeded even when its HTTP reply was lost. Query
            // on every exit, including cancellation and renewal failure. Never
            // delete an entry that another application has replaced.
            int last_error = 0;
            for (unsigned attempt = 0; attempt < 3; ++attempt) {
                if (attempt) std::this_thread::sleep_for(std::chrono::milliseconds(100 * attempt));
                Mapping mapping;
                int result = router.query(port, mapping);
                if (result == 714) return;
                if (result == 0) {
                    if (!owns(router, mapping, port, description)) return;
                    lease_known = true;
                    permanent = mapping.lease_seconds == 0;
                    result = router.remove(port);
                    if (result == 0 || result == 714) {
                        std::fprintf(stderr, "upnp: closed UDP %u\n", port);
                        return;
                    }
                }
                last_error = result;
                // Retry transient HTTP/socket failures. Before retrying a
                // deletion, reread ownership: a lost reply may mean the entry
                // is already gone or another process has claimed the port.
                if (result > 0) break;
            }
            std::fprintf(stderr, "upnp: port %u cleanup failed (%d); %s\n", port, last_error,
                lease_known && !permanent ? "lease expires automatically" : "router entry may remain");
        }
    };
    static std::string description() {
        std::random_device random;
        char text[48];
        std::snprintf(text, sizeof(text), "NativeMelee-%08x%08x", random(), random());
        return text;
    }
    void request(uint64_t generation, uint16_t port) {
        PcPortMappingStatus status{};
        status.local_port = status.external_port = port;
        auto router = factory_();
        if (!router) {
            publish(generation, status, PC_PORT_MAPPING_FAILED,
                    "UPnP unavailable. Use manual port forwarding.");
            return;
        }
        std::string ip, error;
        const bool discovered = router->discover(ip, error);
        address(status, ip);
        if (!current(generation)) return;
        if (!discovered) {
            publish(generation, status, PC_PORT_MAPPING_FAILED, error);
            return;
        }
        if (!status.public_address) {
            publish(generation, status, PC_PORT_MAPPING_FAILED,
                    "UPnP: router has no public IPv4 address. Use manual port forwarding.");
            return;
        }
        publish(generation, status, PC_PORT_MAPPING_SEARCHING, "Opening router port...");
        const auto owner = description();
        Cleanup cleanup{*router, port, owner};
        bool renewal = false;
        unsigned lease = LeaseSeconds;
        for (;;) {
            if (!current(generation)) return;
            Mapping mapping;
            int result = router->query(port, mapping);
            if (!current(generation)) return;
            if (result == 0 && (!renewal || !owns(*router, mapping, port, owner))) {
                publish(generation, status, PC_PORT_MAPPING_FAILED,
                        "UPnP: port is already in use. Choose another port or use manual forwarding.");
                return;
            }
            if (result != 0 && result != 714) {
                publish(generation, status, PC_PORT_MAPPING_FAILED,
                        "UPnP could not check this port. Use manual port forwarding.");
                return;
            }
            cleanup.attempted = true;
            result = router->add(port, owner, lease);
            if (!current(generation)) return;
            if (result == 725 && lease != 0) {
                // IGD v1 routers may support only permanent leases. Recheck
                // after the rejected request before trying its required form.
                mapping = {};
                result = router->query(port, mapping);
                if (!current(generation)) return;
                if (result != 714 && !(result == 0 && owns(*router, mapping, port, owner))) {
                    publish(generation, status, PC_PORT_MAPPING_FAILED,
                            "UPnP could not reserve this port. Choose another port or use manual forwarding.");
                    return;
                }
                lease = 0;
                cleanup.permanent = true;
                result = router->add(port, owner, lease);
                if (!current(generation)) return;
            }
            if (result != 0) {
                if (result == 718) error = "UPnP: port is already in use. Choose another port or use manual forwarding.";
                else error = "UPnP could not open this port (" + std::to_string(result) + "). Use manual port forwarding.";
                publish(generation, status, PC_PORT_MAPPING_FAILED, error);
                return;
            }
            mapping = {};
            result = router->query(port, mapping);
            if (!current(generation)) return;
            if (result != 0 || !owns(*router, mapping, port, owner) || !mapping.enabled) {
                publish(generation, status, PC_PORT_MAPPING_FAILED,
                        "UPnP could not verify the open port. Use manual port forwarding.");
                return;
            }
            cleanup.permanent = mapping.lease_seconds == 0;
            cleanup.lease_known = true;
            if (!renewal)
                std::fprintf(stderr, "upnp: opened UDP %u (%s, %s; granted lease %us)\n", port,
                             owner.c_str(), cleanup.permanent ? "permanent lease; cleanup on exit" : "renewable lease",
                             mapping.lease_seconds);
            if (renewal) {
                ip.clear();
                if (router->external_ip(ip) != 0) {
                    publish(generation, status, PC_PORT_MAPPING_FAILED,
                            "UPnP could not refresh your address. Use manual port forwarding.");
                    return;
                }
                address(status, ip);
                if (!status.public_address) {
                    publish(generation, status, PC_PORT_MAPPING_FAILED,
                            "UPnP: router has no public IPv4 address. Use manual port forwarding.");
                    return;
                }
            }
            publish(generation, status, PC_PORT_MAPPING_MAPPED, "Router port is open.");
            renewal = true;
            auto renew_after = renewal_;
            if (mapping.lease_seconds != 0) {
                const auto half_lease = std::chrono::milliseconds(uint64_t(mapping.lease_seconds) * 500);
                if (half_lease < renew_after) renew_after = half_lease;
            }
            std::unique_lock lock(mutex_);
            if (wake_.wait_for(lock, renew_after, [this, generation] {
                    return quitting_ || generation != generation_;
                })) return;
        }
    }
    void run() {
        uint64_t handled = 0;
        for (;;) {
            uint64_t generation;
            uint16_t port;
            {
                std::unique_lock lock(mutex_);
                wake_.wait(lock, [this, handled] { return quitting_ || generation_ != handled; });
                if (quitting_) return;
                generation = handled = generation_;
                port = requested_port_;
            }
            if (!port) continue;
            try { request(generation, port); }
            catch (...) {
                auto status = snapshot();
                publish(generation, status, PC_PORT_MAPPING_FAILED,
                        "UPnP could not open this port. Use manual port forwarding.");
            }
        }
    }
}; // Worker

class Service {
    std::shared_ptr<Worker> worker_;
public:
    using Factory = Worker::Factory;
    explicit Service(Factory factory,
                     Clock::duration renewal = std::chrono::minutes(10),
                     Clock::duration shutdown_wait = DefaultShutdownWait)
        : worker_(std::make_shared<Worker>(std::move(factory), renewal, shutdown_wait)) {}
    ~Service() { shutdown(); }
    Service(const Service&) = delete;
    Service& operator=(const Service&) = delete;
    void start(uint16_t port) { worker_->start(port); }
    void stop() { worker_->stop(); }
    PcPortMappingStatus snapshot() { return worker_->snapshot(); }
    void shutdown() { worker_->shutdown(); }
};
}
#endif
