// Standalone loopback checks. No game files or services required.
#include "coop_wire.hpp"
#include <cassert>
#include <iostream>
#include <thread>
#ifndef _WIN32
#include <csignal>
#include <sys/time.h>
#endif

using namespace bhd::coop;
using namespace std::chrono_literals;
namespace {
#ifdef _WIN32
using Handle = SOCKET;
using Length = int;
constexpr Handle bad = INVALID_SOCKET;
void release(Handle socket) { closesocket(socket); }
#else
using Handle = int;
using Length = socklen_t;
constexpr Handle bad = -1;
void release(Handle socket) { close(socket); }
volatile sig_atomic_t interruptions = 0;
void interrupt(int) { interruptions = 1; }
#endif

struct Pair {
    Stream client;
    Handle source = bad;
    Pair() {
        auto listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        assert(listener != bad);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        Length len = sizeof(addr);
        assert(bind(listener, reinterpret_cast<sockaddr *>(&addr), len) == 0);
        assert(getsockname(listener, reinterpret_cast<sockaddr *>(&addr), &len) == 0);
        assert(listen(listener, 1) == 0);
        client.open("127.0.0.1", ntohs(addr.sin_port));
        source = accept(listener, nullptr, nullptr);
        release(listener);
        assert(source != bad);
    }
    ~Pair() { if (source != bad) release(source); }
    void write(const Packet &p, size_t offset, int count) {
        const char *bytes = reinterpret_cast<const char *>(p.bytes.data() + offset);
        while (count > 0) {
            int n = send(source, bytes, count, 0);
            assert(n > 0);
            count -= n;
            bytes += n;
        }
    }
};
} // namespace

int main() {
    [[maybe_unused]] Sockets sockets;
    Packet frame(Packet::Frame, 5), next(Packet::Frame, 6), result;
    for (size_t i = 12; i < frame.length; ++i)
        frame.bytes[i] = uint8_t(i);
    Stream listener, peer, guest;
    // Use a non-privileged loopback port and tolerate parallel runners.
    int port = 0;
    for (int i = 0; i < 30; ++i) {
        try {
            listener.open("", uint16_t(33000 + i), true);
            port = 33000 + i;
            break;
        } catch (const std::runtime_error &) { listener.close(); }
    }
    assert(port && !listener.accept(peer));
    guest.open("127.0.0.1", uint16_t(port));
    std::string address;
    for (int i = 0; i < 100 && !listener.accept(peer, &address); ++i)
        std::this_thread::sleep_for(1ms);
    assert(address == "127.0.0.1");
    assert(!peer.receive(result));
    peer.send(next);
    assert(guest.receive(result, 2) && result.bytes == next.bytes);
    guest.send(frame);
    assert(peer.receive(result, 2) && result.bytes == frame.bytes);
    assert(frame.length == 320 && Packet::frameBytes(4) == 320);
    bool rejected = false;
    try { Packet::frameBytes(maxPlayers + 1); }
    catch (const std::runtime_error &) { rejected = true; }
    assert(rejected);
    Pair large;
    for (unsigned size = 5; size <= maxPlayers; ++size) {
        Packet extended(Packet::Frame, 7, size);
        assert(extended.length == 24 + 72 * size);
        extended.bytes[extended.length - 1] = uint8_t(size);
        large.write(extended, 0, 320);
        assert(!large.client.receive(result, 0, size));
        large.write(extended, 320, int(extended.length - 320));
        assert(large.client.receive(result, 2, size));
        assert(result.length == extended.length && result.bytes == extended.bytes);
    }
    Pair stalled, active;
    stalled.write(frame, 0, 1);
    assert(!stalled.client.receive(result));
    for (int i = 0; i < 319; ++i) {
        active.write(frame, i, 1);
        assert(!active.client.receive(result));
    }
    active.write(frame, 319, 1);
    active.write(next, 0, 320);
    assert(active.client.receive(result, 2) && result.bytes == frame.bytes);
    assert(active.client.receive(result, 2) && result.bytes == next.bytes);
    active.client.send(frame);
    Packet echoed;
    int offset = 0;
    while (offset < 320) {
        int n = recv(active.source, reinterpret_cast<char *>(echoed.bytes.data()) + offset, 320 - offset, 0);
        assert(n > 0);
        offset += n;
    }
    assert(echoed.bytes == frame.bytes);

    // Interrupt the handshake wait and trickle a second fragment well
    // before expiry. The remaining budget must not restart at the fragment.
    std::thread trickle([&] {
        std::this_thread::sleep_for(600ms);
        stalled.write(frame, 1, 7);
    });
#ifndef _WIN32
    struct sigaction action{};
    action.sa_handler = interrupt;
    sigemptyset(&action.sa_mask);
    assert(sigaction(SIGALRM, &action, nullptr) == 0);
    itimerval alarm{{0, 0}, {0, 200000}};
    assert(setitimer(ITIMER_REAL, &alarm, nullptr) == 0);
#endif
    auto start = std::chrono::steady_clock::now();
    assert(!stalled.client.receive(result, 1));
    auto elapsed = std::chrono::steady_clock::now() - start;
    trickle.join();
#ifndef _WIN32
    assert(interruptions);
#endif
    assert(elapsed >= 900ms && elapsed < 1500ms);
    stalled.write(frame, 8, 312);
    assert(stalled.client.receive(result, 2) && result.bytes == frame.bytes);
    stalled.write(frame, 0, 5);
    release(stalled.source);
    stalled.source = bad;
    bool disconnected = false;
    try { stalled.client.receive(result, 2); }
    catch (const std::runtime_error &) { disconnected = true; }
    assert(disconnected);
    std::cout << "Fragmentation, peer isolation, handshake deadline and disconnect passed\n";
}
