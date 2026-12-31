#pragma once
// Native protocol. Never send pointers, raw structs, file paths or mission content.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>

namespace bhd::coop {
inline void require(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}
struct Packet {
    // Fixed size, little-endian. Each stream has at most one outstanding tick.
    std::array<uint8_t, 320> bytes{};
    size_t cursor = 0;
    void put(uint32_t n) {
        for (int i = 0; i < 32; i += 8)
            bytes.at(cursor++) = uint8_t(n >> i);
    }
    uint32_t get() {
        uint32_t n = 0;
        for (int i = 0; i < 32; i += 8)
            n |= uint32_t(bytes.at(cursor++)) << i;
        return n;
    }
    void real(double d) {
        uint64_t n;
        static_assert(sizeof(d) == sizeof(n));
        std::memcpy(&n, &d, sizeof(n));
        put(uint32_t(n));
        put(uint32_t(n >> 32));
    }
    double real(double low, double high) {
        uint64_t n = get();
        n |= uint64_t(get()) << 32;
        double d;
        std::memcpy(&d, &n, sizeof(d));
        require(d >= low && d <= high, "Invalid co-op coordinate");
        return d;
    }
    static constexpr uint32_t version = 0x02444842; // BHD, wire revision 2
    enum Kind { Hello = 1, Input, Frame };
    Packet() = default;
    Packet(Kind kind, uint32_t tick) {
        put(version);
        put(kind);
        put(tick);
    }
    void check(Kind kind, uint32_t tick) {
        cursor = 0;
        require(get() == version && get() == kind && get() == tick,
                "Different co-op version or unexpected frame");
    }
};

struct Sockets {
#ifdef _WIN32
    Sockets() {
        WSADATA data{};
        require(WSAStartup(MAKEWORD(2, 2), &data) == 0, "Cannot start Winsock");
    }
    ~Sockets() { WSACleanup(); }
#endif
};

class Stream {
#ifdef _WIN32
    using Handle = SOCKET;
    static constexpr Handle invalid = INVALID_SOCKET;
#else
    using Handle = int;
    static constexpr Handle invalid = -1;
#endif
    Handle fd = invalid;
    Packet partial;
    size_t read = 0;
    void option(int level, int key, int value) {
        require(setsockopt(fd, level, key, reinterpret_cast<const char *>(&value), sizeof(value)) == 0,
                "Cannot configure LAN socket");
    }
    void setup() {
        option(IPPROTO_TCP, TCP_NODELAY, 1);
#ifdef _WIN32
        option(SOL_SOCKET, SO_SNDTIMEO, 3000);
#else
        timeval timeout{3, 0};
        require(setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) == 0,
                "Cannot set LAN timeout");
#endif
    }
    bool ready(int seconds = 0) const {
#ifndef _WIN32
        require(fd >= 0 && fd < FD_SETSIZE, "Too many open descriptors");
#endif
        fd_set reads;
        FD_ZERO(&reads);
        FD_SET(fd, &reads);
        timeval timeout{seconds, 0};
        int n = select(int(fd + 1), &reads, nullptr, nullptr, &timeout);
        require(n >= 0, "LAN connection error");
        return n != 0;
    }
  public:
    Stream() = default;
    Stream(const Stream &) = delete;
    ~Stream() { close(); }
    void close() {
        if (fd == invalid) return;
#ifdef _WIN32
        closesocket(fd);
#else
        ::close(fd);
#endif
        fd = invalid;
    }
    void open(const std::string &ip, uint16_t port, bool loopback = false, const std::string &bindIp = {}) {
        fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        require(fd != invalid, "Cannot create LAN socket");
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        auto address = reinterpret_cast<sockaddr *>(&addr);
        if (ip.empty()) {
            if (loopback) addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            else if (!bindIp.empty())
                require(inet_pton(AF_INET, bindIp.c_str(), &addr.sin_addr) == 1, "Invalid bind address");
#ifdef _WIN32
            option(SOL_SOCKET, SO_EXCLUSIVEADDRUSE, 1);
#else
            option(SOL_SOCKET, SO_REUSEADDR, 1);
#endif
            require(bind(fd, address, sizeof(addr)) == 0 && listen(fd, 4) == 0,
                    "Cannot host on this port");
        } else {
            require(inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) == 1, "Enter an IPv4 address");
            require(connect(fd, address, sizeof(addr)) == 0, "Cannot connect to co-op host");
            setup();
        }
    }
    bool accept(Stream &peer, std::string *ip = nullptr) {
        if (!ready()) return false;
        sockaddr_in remote{};
#ifdef _WIN32
        int length = sizeof(remote);
#else
        socklen_t length = sizeof(remote);
#endif
        peer.fd = ::accept(fd, reinterpret_cast<sockaddr *>(&remote), &length);
        require(peer.fd != invalid, "Cannot accept co-op connection");
        if (ip) {
            char address[INET_ADDRSTRLEN]{};
            require(inet_ntop(AF_INET, &remote.sin_addr, address, sizeof(address)), "Unknown peer address");
            *ip = address;
        }
        peer.setup();
        return true;
    }
    void send(const Packet &p) {
        size_t sent = 0;
        while (sent < p.bytes.size()) {
            int flags = 0;
#ifdef MSG_NOSIGNAL
            flags = MSG_NOSIGNAL;
#endif
            int n = ::send(fd, reinterpret_cast<const char *>(p.bytes.data() + sent),
                           int(p.bytes.size() - sent), flags);
            require(n > 0, "Co-op peer disconnected while sending");
            sent += n;
        }
    }
    bool receive(Packet &packet, int wait = 0) {
        auto start = std::chrono::steady_clock::now();
        while (ready(wait)) {
            if (wait && std::chrono::steady_clock::now() - start > std::chrono::seconds(wait))
                throw std::runtime_error("Co-op handshake timed out");
            int n = recv(fd, reinterpret_cast<char *>(partial.bytes.data() + read),
                         int(partial.bytes.size() - read), 0);
            require(n > 0, "Co-op peer disconnected");
            read += n;
            if (read == partial.bytes.size()) {
                packet = partial;
                read = 0;
                return true;
            }
        }
        return false;
    }
};
} // namespace bhd::coop
