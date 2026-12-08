/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "pc/google_probe.h"
#include <chrono>
#include <cstring>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <unistd.h>
#endif

namespace pc::health {
namespace {
constexpr uint8_t Question[] = {7,'e','x','a','m','p','l','e',3,'c','o','m',0,0,1,0,1};
using Clock = std::chrono::steady_clock;
#ifdef _WIN32
using Socket = SOCKET;
constexpr Socket Invalid = INVALID_SOCKET;
void close_socket(Socket socket) { closesocket(socket); }
#else
using Socket = int;
constexpr Socket Invalid = -1;
void close_socket(Socket socket) { close(socket); }
#endif
}
size_t google_probe_query(uint8_t* out, size_t capacity, uint16_t id) {
    constexpr size_t size = 12 + sizeof(Question);
    if (!out || capacity < size) return 0;
    std::memset(out, 0, size);
    out[0] = uint8_t(id >> 8); out[1] = uint8_t(id);
    out[2] = 1; out[5] = 1; // recursion desired, one question
    std::memcpy(out + 12, Question, sizeof(Question));
    return size;
}
bool google_probe_response(const uint8_t* bytes, size_t size, uint16_t id) {
    // A valid response to our exact question is useful even with DNS rcode
    // failure: this measures path/service response time, not DNS correctness.
    return bytes && size >= 12 + sizeof(Question) &&
        bytes[0] == uint8_t(id >> 8) && bytes[1] == uint8_t(id) &&
        (bytes[2] & 0xf8) == 0x80 && bytes[4] == 0 && bytes[5] == 1 &&
        std::memcmp(bytes + 12, Question, sizeof(Question)) == 0;
}
ProbeResult google_probe(const std::atomic<bool>& stop, uint16_t id, uint64_t& elapsed_ns) {
    elapsed_ns = 0;
    if (stop.load(std::memory_order_relaxed)) return ProbeResult::Canceled;
#ifdef _WIN32
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa)) return ProbeResult::Error;
    struct WsaCleanup { ~WsaCleanup() { WSACleanup(); } } cleanup;
#endif
    const Socket socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (socket == Invalid) return ProbeResult::Error;
    struct Close { Socket socket; ~Close() { close_socket(socket); } } closer{socket};
    sockaddr_in server{};
    server.sin_family = AF_INET; server.sin_port = htons(53);
    server.sin_addr.s_addr = htonl(0x08080808u);
    if (::connect(socket, reinterpret_cast<const sockaddr*>(&server), sizeof(server)))
        return ProbeResult::Error;
    uint8_t query[64];
    const int length = int(google_probe_query(query, sizeof(query), id));
    const auto started = Clock::now();
    if (::send(socket, reinterpret_cast<const char*>(query), length, 0) != length)
        return ProbeResult::Error;
    const auto deadline = started + std::chrono::milliseconds(800);
    while (!stop.load(std::memory_order_relaxed) && Clock::now() < deadline) {
        fd_set set; FD_ZERO(&set); FD_SET(socket, &set);
        timeval timeout{}; timeout.tv_usec = 50000;
        const int available = select(int(socket + 1), &set, nullptr, nullptr, &timeout);
        if (available < 0) return ProbeResult::Error;
        if (!available) continue;
        uint8_t response[512];
        const int count = int(recv(socket, reinterpret_cast<char*>(response), sizeof(response), 0));
        if (count < 0) return ProbeResult::Error;
        if (!google_probe_response(response, size_t(count), id)) continue;
        elapsed_ns = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-started).count());
        return ProbeResult::Success;
    }
    return stop.load(std::memory_order_relaxed) ? ProbeResult::Canceled : ProbeResult::Timeout;
}
}
