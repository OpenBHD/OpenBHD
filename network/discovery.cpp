#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#include "discovery.hpp"
#include <chrono>
#include <stdexcept>

namespace bhd::lan {
namespace {
#ifdef _WIN32
struct Winsock {
    Winsock() {
        WSADATA info{};
        if (WSAStartup(MAKEWORD(2, 2), &info))
            throw std::runtime_error("Winsock initialization failed");
    }
    ~Winsock() { WSACleanup(); }
};
struct Socket {
    SOCKET fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    ~Socket() {
        if (fd != INVALID_SOCKET)
            closesocket(fd);
    }
};
#else
struct Socket {
    int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    ~Socket() {
        if (fd >= 0)
            close(fd);
    }
};
#endif
} // namespace

std::vector<Server> discover(const std::string &host, bool coopOnly) {
#ifdef _WIN32
    Winsock startup;
#endif
    sockaddr_in target{};
    target.sin_family = AF_INET;
    target.sin_port = htons(port);
    if (host.empty())
        target.sin_addr.s_addr = htonl(INADDR_BROADCAST);
    else if (inet_pton(AF_INET, host.c_str(), &target.sin_addr) != 1 ||
             target.sin_addr.s_addr == INADDR_ANY ||
             ntohl(target.sin_addr.s_addr) >= 0xe0000000u)
        throw std::invalid_argument("Expected one IPv4 host address");

    Socket socket;
#ifdef _WIN32
    if (socket.fd == INVALID_SOCKET)
#else
    if (socket.fd < 0 || socket.fd >= FD_SETSIZE)
#endif
        throw std::runtime_error("Cannot open UDP socket");
    int enabled = 1;
    if (host.empty() &&
        setsockopt(socket.fd, SOL_SOCKET, SO_BROADCAST,
                   reinterpret_cast<const char *>(&enabled), sizeof(enabled)) != 0)
        throw std::runtime_error("Cannot enable LAN broadcast");

    using Clock = std::chrono::steady_clock;
    using namespace std::chrono;
    Results results;
    auto start = Clock::now();
    if (sendto(socket.fd, reinterpret_cast<const char *>(query.data()), int(query.size()), 0,
               reinterpret_cast<const sockaddr *>(&target), sizeof(target)) != int(query.size()))
        throw std::runtime_error("Cannot send LAN request");
    auto deadline = start + milliseconds(1300);
    while (results.servers().size() < Results::capacity) {
        auto remaining = duration_cast<microseconds>(deadline - Clock::now()).count();
        if (remaining <= 0)
            break;
        timeval timeout{long(remaining / 1000000), long(remaining % 1000000)};
        fd_set ready;
        FD_ZERO(&ready);
        FD_SET(socket.fd, &ready);
#ifdef _WIN32
        int count = select(0, &ready, nullptr, nullptr, &timeout);
#else
        int count = select(socket.fd + 1, &ready, nullptr, nullptr, &timeout);
        if (count < 0 && errno == EINTR)
            continue;
#endif
        if (!count)
            break;
        if (count < 0)
            throw std::runtime_error("Cannot wait for LAN replies");

        // One extra byte lets POSIX distinguish a truncated datagram from
        // a well-formed one. Winsock reports WSAEMSGSIZE instead.
        std::array<uint8_t, replySize + 1> packet{};
        sockaddr_in from{};
#ifdef _WIN32
        int length = sizeof(from);
#else
        socklen_t length = sizeof(from);
#endif
        auto n = recvfrom(socket.fd, reinterpret_cast<char *>(packet.data()), int(packet.size()), 0,
                          reinterpret_cast<sockaddr *>(&from), &length);
        if (n < 0) {
#ifdef _WIN32
            int error = WSAGetLastError();
            if (error == WSAEMSGSIZE || error == WSAEINTR)
                continue;
            if (error == WSAECONNRESET && !host.empty())
                break;
#else
            if (errno == EINTR)
                continue;
#endif
            throw std::runtime_error("Cannot receive LAN reply");
        }
        if (from.sin_family != AF_INET ||
            (!host.empty() && from.sin_addr.s_addr != target.sin_addr.s_addr))
            continue;
        char ip[INET_ADDRSTRLEN]{};
        if (!inet_ntop(AF_INET, &from.sin_addr, ip, sizeof(ip)))
            continue;
        auto elapsed = duration_cast<milliseconds>(Clock::now() - start).count();
        if (results.accept(ip, ntohs(from.sin_port), packet.data(), size_t(n), unsigned(elapsed),
                           coopOnly) && !host.empty())
            break;
    }
    return results.servers();
}
} // namespace bhd::lan
