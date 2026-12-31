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
#include <cerrno>
#include <fcntl.h>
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
inline constexpr unsigned maxPlayers = 32;

struct Packet {
    // Hello, inputs and small rosters retain the revision 2 packet size.
    // Larger frames contain header, clock, digest, then 24 bytes of input
    // and 48 of snapshot per participant. No length is supplied by a peer.
    static constexpr size_t legacy = 320;
    static size_t frameBytes(unsigned count) {
        require(count <= maxPlayers, "Invalid frame roster");
        return count <= 4 ? legacy : 24 + 72 * size_t(count);
    }
    std::array<uint8_t, 24 + 72 * maxPlayers> bytes{};
    size_t length = legacy;
    size_t cursor = 0;
    void put(uint32_t n) {
        require(cursor + 4 <= length, "Frame overflow");
        for (int i = 0; i < 32; i += 8)
            bytes.at(cursor++) = uint8_t(n >> i);
    }
    uint32_t get() {
        require(cursor + 4 <= length, "Truncated frame");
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
    Packet(Kind kind, uint32_t tick, unsigned count = 0) {
        if (kind == Frame) length = frameBytes(count);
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
    using Clock = std::chrono::steady_clock;
    size_t read = 0;
    Packet outgoing;
    size_t sent = outgoing.length;
    Clock::time_point sendDeadline{}, partialDeadline{};
    static bool interrupted() {
#ifdef _WIN32
        return WSAGetLastError() == WSAEINTR;
#else
        return errno == EINTR;
#endif
    }
    static bool wouldBlock() {
#ifdef _WIN32
        return WSAGetLastError() == WSAEWOULDBLOCK;
#else
        return errno == EWOULDBLOCK || errno == EAGAIN;
#endif
    }
    void nonblocking() {
#ifdef _WIN32
        u_long on = 1;
        require(ioctlsocket(fd, FIONBIO, &on) == 0, "Cannot configure LAN polling");
#else
        int flags = fcntl(fd, F_GETFL);
        require(flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0,
                "Cannot configure LAN polling");
#endif
    }
    void option(int level, int key, int value) {
        require(setsockopt(fd, level, key, reinterpret_cast<const char *>(&value), sizeof(value)) == 0,
                "Cannot configure LAN socket");
    }
    void setup() {
        option(IPPROTO_TCP, TCP_NODELAY, 1);
        nonblocking();
    }
    // Only handshakes wait. A signal or a partial read never renews the budget.
    bool ready(Clock::time_point deadline) const {
#ifndef _WIN32
        require(fd >= 0 && fd < FD_SETSIZE, "Too many open descriptors");
#endif
        for (;;) {
            auto left = std::chrono::duration_cast<std::chrono::microseconds>(deadline - Clock::now());
            if (left.count() <= 0) return false;
            fd_set reads;
            FD_ZERO(&reads);
            FD_SET(fd, &reads);
            timeval timeout{long(left.count() / 1000000), long(left.count() % 1000000)};
            int n = select(int(fd + 1), &reads, nullptr, nullptr, &timeout);
            if (n < 0 && interrupted()) continue;
            require(n >= 0, "LAN connection error");
            return n != 0;
        }
    }
    bool flush() {
        while (sent < outgoing.length) {
            require(Clock::now() < sendDeadline, "Co-op peer stopped reading");
            int flags = 0;
#ifdef MSG_NOSIGNAL
            flags = MSG_NOSIGNAL;
#endif
            int n = ::send(fd, reinterpret_cast<const char *>(outgoing.bytes.data() + sent),
                           int(outgoing.length - sent), flags);
            if (n < 0 && interrupted()) continue;
            if (n < 0 && wouldBlock()) return false;
            require(n > 0, "Co-op peer disconnected while sending");
            sent += n;
        }
        return true;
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
        read = 0;
        sent = outgoing.length;
    }
    void open(const std::string &ip, uint16_t port, bool loopback = false, const std::string &bindIp = {}) {
        close();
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
            require(bind(fd, address, sizeof(addr)) == 0 && listen(fd, maxPlayers) == 0,
                    "Cannot host on this port");
            nonblocking();
        } else {
            require(inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) == 1, "Enter an IPv4 address");
            require(connect(fd, address, sizeof(addr)) == 0, "Cannot connect to co-op host");
            setup();
        }
    }
    bool accept(Stream &peer, std::string *ip = nullptr) {
        require(peer.fd == invalid, "Co-op slot is already occupied");
        sockaddr_in remote{};
#ifdef _WIN32
        int length = sizeof(remote);
#else
        socklen_t length = sizeof(remote);
#endif
        peer.fd = ::accept(fd, reinterpret_cast<sockaddr *>(&remote), &length);
        if (peer.fd == invalid && (wouldBlock() || interrupted())) return false;
        require(peer.fd != invalid, "Cannot accept co-op connection");
        if (ip) {
            char address[INET_ADDRSTRLEN]{};
            require(inet_ntop(AF_INET, &remote.sin_addr, address, sizeof(address)), "Unknown peer address");
            *ip = address;
        }
        peer.setup();
        return true;
    }
    // Both endpoints poll receive between sends. Keep at most one frame
    // queued so a stalled peer cannot block other slots or grow memory.
    void send(const Packet &p) {
        require(flush(), "Previous co-op frame still pending");
        outgoing = p;
        sent = 0;
        sendDeadline = Clock::now() + std::chrono::seconds(3);
        flush();
    }
    bool receive(Packet &packet, int wait = 0, unsigned framePlayers = 0) {
        size_t length = Packet::frameBytes(framePlayers);
        require(!read || partial.length == length, "Roster changed during a frame");
        partial.length = length;
        const auto deadline = Clock::now() + std::chrono::seconds(wait);
        if (!flush()) return false;
        for (;;) {
            auto now = Clock::now();
            if (wait > 0 && now >= deadline) return false;
            require(!read || now < partialDeadline, "Incomplete co-op frame timed out");
            int n = recv(fd, reinterpret_cast<char *>(partial.bytes.data() + read),
                         int(partial.length - read), 0);
            if (n < 0 && interrupted()) continue;
            if (n < 0 && wouldBlock()) {
                if (wait <= 0) return false;
                if (!ready(read ? std::min(deadline, partialDeadline) : deadline)) return false;
                continue;
            }
            require(n > 0, "Co-op peer disconnected");
            if (!read) partialDeadline = now + std::chrono::seconds(15);
            read += n;
            if (read == partial.length) {
                packet = partial;
                read = 0;
                return true;
            }
        }
    }
};
} // namespace bhd::coop
