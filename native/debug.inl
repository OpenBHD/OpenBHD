// Persistent trace mode. The helper accepts bounded numeric commands on stdin.
namespace {
struct Probe final : EventRuntime::Observer {
    struct State {
        int sampled = -1;
        std::string tests;
        double due = -1;
    };
    std::vector<State> seen;
    unsigned tick = 0, omitted = 0;
    int breakpoint = -1;
    bool hit = false;
    std::vector<std::pair<unsigned, size_t>> log;

    explicit Probe(size_t count) : seen(count) { EventRuntime::observer = this; }
    ~Probe() override { EventRuntime::observer = nullptr; }
    void predicate(size_t event, size_t index, bool pass) override {
        auto &s = seen.at(event);
        s.sampled = tick;
        if (!index)
            s.tests.clear();
        if (index < 128)
            s.tests += pass ? '1' : '0';
    }
    void pending(size_t event, double due) override { seen.at(event).due = due; }
    void fired(size_t event) override {
        seen.at(event).due = -1;
        hit |= int(event) == breakpoint;
        if (log.size() < 512)
            log.emplace_back(tick, event);
        else
            ++omitted;
    }
};

int debugSession(Session &session, const Terrain &terrain, Probe &probe) {
    const auto &events = session.scene.missionEvents();
    std::vector<int> old(events.triggered.size());
    int count, watch, focus;
    while (std::cin >> count >> watch >> focus >> probe.breakpoint) {
        if (count == -1) {
            capture(session, terrain);
            std::cout.flush();
            continue;
        }
        auto valid = [&](int n) { return n == -1 || (n >= 0 && size_t(n) < old.size()); };
        if (count < 0 || count > 600 || watch < 0 || watch > 65535 || !valid(focus) ||
            !valid(probe.breakpoint))
            throw std::runtime_error("Invalid debug command");
        probe.hit = false;
        for (int i = 0; i < count && !probe.hit && !session.ended() && probe.tick < 72000; ++i) {
            ++probe.tick;
            session.apply(terrain, session.input(Action::Frame, .05));
        }
        report(session, probe.tick, old, unsigned(watch));
        std::cout << probe.tick << ' ' << probe.hit << ' ' << session.ended() << ' '
                  << (watch ? session.scene.health(watch) : -1) << ' ' << probe.omitted << ' ';
        if (focus >= 0) {
            const auto &s = probe.seen[focus];
            std::cout << s.sampled << ' ' << s.due << ' ' << (s.tests.empty() ? "-" : s.tests);
        } else {
            std::cout << "0 -1 -";
        }
        std::cout << " .";
        for (size_t i = 0; i < old.size(); ++i)
            std::cout << (!events.implemented[i] ? 'x' : char('0' + old[i]));
        for (const auto &[tick, event] : probe.log)
            std::cout << ' ' << tick << ':' << event;
        std::cout << '\n' << std::flush;
        probe.omitted = 0;
        probe.log.clear();
    }
    return 0;
}
}
