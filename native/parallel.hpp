#pragma once
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <system_error>
#include <vector>

namespace bhd {
// Runs one synchronous pass at a time. Workers write disjoint ranges of
// pixels and read an immutable scene. Gameplay stays on the caller thread.
class RenderPool {
    std::vector<std::thread> workers;
    std::mutex lock, submission;
    std::condition_variable go, finished;
    size_t generation = 0, pending = 0;
    bool stopping = false;
    std::atomic<int> next{0};
    int count = 0;
    void *context = nullptr;
    void (*run)(void *, int) = nullptr;
    void drain() {
        for (int i = next.fetch_add(1); i < count; i = next.fetch_add(1))
            run(context, i);
    }
    void worker() {
        std::unique_lock<std::mutex> guard(lock);
        size_t seen = 0;
        for (;;) {
            go.wait(guard, [&] { return seen != generation || stopping; });
            if (stopping)
                return;
            seen = generation;
            guard.unlock();
            drain();
            guard.lock();
            if (!--pending)
                finished.notify_one();
        }
    }
    RenderPool() {
        auto cores = std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
        if (const char *limit = std::getenv("BHD_RENDER_THREADS")) {
            if (limit[0] >= '1' && limit[0] <= '8' && !limit[1])
                cores = std::min(cores, unsigned(limit[0] - '0'));
        }
        workers.reserve(cores - 1);
        for (unsigned i = 1; i < cores; ++i) {
            try {
                workers.emplace_back([this] { worker(); });
            } catch (const std::system_error &) {
                break;
            }
        }
    }
    ~RenderPool() {
        {
            std::lock_guard<std::mutex> guard(lock);
            stopping = true;
        }
        go.notify_all();
        for (auto &t : workers)
            t.join();
    }

  public:
    static RenderPool &instance() {
        static RenderPool pool;
        return pool;
    }
    template <class F> void split(int total, int block, F f) {
        if (total <= block || workers.empty()) {
            f(0, total);
            return;
        }
        std::lock_guard<std::mutex> owner(submission);
        auto range = [&](int i) { f(block * i, std::min(total, block * (i + 1))); };
        std::unique_lock<std::mutex> guard(lock);
        run = [](void *ptr, int i) { (*static_cast<decltype(range) *>(ptr))(i); };
        context = &range;
        count = (total + block - 1) / block;
        next = 0;
        pending = workers.size();
        ++generation;
        guard.unlock();
        go.notify_all();
        drain();
        guard.lock();
        finished.wait(guard, [&] { return !pending; });
    }
};
} // namespace bhd
