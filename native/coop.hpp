#pragma once
#include "coop_wire.hpp"
#include "arena.hpp"
#include "item_catalog.hpp"
#include "cinematics.hpp"
#include "playtest.hpp"
#include "session.hpp"

namespace bhd::coop {
struct Input {
    double heading = 0, pitch = 0;
    int f = 0, s = 0, turn = 0, lean = 0;
    bool held = false, pressed = false, sight = false;
    bool help = false;
    uint32_t actions = 0;
    void put(Packet &p) const {
        p.real(std::remainder(heading, 360.));
        p.real(pitch);
        p.put((f + 1) | ((s + 1) << 2) | ((turn + 1) << 4) | ((lean + 1) << 6) |
              (int(held) << 8) | (int(pressed) << 9) | (int(sight) << 10) | (int(help) << 11));
        p.put(actions);
    }
    static Input get(Packet &p) {
        Input v;
        v.heading = p.real(-180, 180);
        v.pitch = p.real(-45, 45);
        auto flags = p.get();
        v.actions = p.get();
        require(flags < 4096 && v.actions < (1u << int(Action::View)) && !(v.actions & 1),
                "Invalid co-op controls");
        auto axis = [&] {
            int x = int(flags & 3) - 1;
            require(x <= 1, "Invalid movement");
            flags >>= 2;
            return x;
        };
        v.f = axis(); v.s = axis(); v.turn = axis(); v.lean = axis();
        v.held = flags & 1; v.pressed = flags & 2; v.sight = flags & 4; v.help = flags & 8;
        return v;
    }
};

// A dedicated host owns the clock and simulation but reserves no player slot.
// The policy must outlive the match. Return false to decline an address.
class Match;
struct HostPolicy {
    unsigned rate = 40;
    std::string bindIp = "127.0.0.1";
    virtual bool admit(unsigned slot, const std::string &ip) = 0;
    virtual void validate(unsigned slot, const Input &input) = 0;
    // Reserve trailing roster slots on the authority. Remote clients receive
    // ordinary controls for these players and need no protocol extensions.
    unsigned bots = 0;
    virtual Input bot(const Match &, const Terrain &, unsigned, double) { return {}; }
    virtual void filter(unsigned slot, Input &input) { validate(slot, input); }
    virtual ~HostPolicy() = default;
};

class Match {
    HostPolicy *policy;
    static constexpr unsigned rates[] = {40, 32, 64, 125};
    unsigned cadence = 0, networkSlots = 0;
    double remainderSeconds = 0;
    unsigned firstRemote() const { return policy ? 0 : 1; }
    using Clock = std::chrono::steady_clock;
    Sockets sockets;
    Stream listener;
    std::array<Stream, maxPlayers> peers;
    std::array<Input, maxPlayers> inputs{};
    std::array<bool, maxPlayers> ready{};
    bool submitted = false;
    uint32_t fingerprint = 0;
    double elapsed = 0;
    Clock::time_point progress = Clock::now();

    static unsigned number(const std::string &s, unsigned low, unsigned high) {
        require(s.size() <= 5 && s.find_first_not_of("0123456789") == std::string::npos && !s.empty(),
                "Expected a numeric player count or port");
        auto n = std::stoul(s);
        require(n >= low && n <= high, "Player count or port out of range");
        return unsigned(n);
    }
    void accept() {
        std::string ip;
        while (connected < networkSlots && listener.accept(peers[connected], policy ? &ip : nullptr)) {
            if (policy && !policy->admit(connected, ip)) {
                peers[connected].close();
                return;
            }
            Packet hello(Packet::Hello, 0);
            hello.put(count);
            hello.put(connected);
            hello.put(fingerprint);
            hello.put(unsigned(revive) | (policy ? 2u : 0u) | (cadence << 2) | (arena.mode << 4));
            if (arena.enabled()) {
                hello.put(arena.fragLimit);
                hello.put(arena.minutes);
            }
            if (arena.enabled()) {
                hello.put(uint32_t(arena.name.size()));
                for (char ch : arena.name) hello.put(ch);
            }
            for (char ch : arena.enabled() ? std::string("BH00") : map.code) hello.put(ch);
            peers[connected++].send(hello);
            progress = Clock::now();
        }
        if (connected == networkSlots) listener.close();
    }
    // Only the host chooses the time increment and the input order. Run all
    // players against one world, advancing its AI and mission clocks once.
    bool advance(const Terrain &t, double dt) {
        if (arena.enabled()) arena.advance(players, count, t, dt);
        bool shot = false;
        unsigned lead = 0;
        while (lead + 1 < count && !players[lead].player.alive) ++lead;
        auto &world = players[lead].scene;
        world.leader(lead);
        if (!arena.enabled() && world.missionEvents().result == EventRuntime::Result::BlueWin) {
            // Every session shares this scene. Tick it once, regardless of roster size.
            world.participant(lead);
            players[lead].advanceVictory(t, dt);
            world.participant(local);
            return false;
        }
        for (unsigned n = 0; n < count; ++n) {
            unsigned i = (lead + n) % count;
            auto &s = players[i];
            world.participant(i);
            auto &in = inputs[i];
            if (!s.ended()) {
                if (arena.enabled())
                    in.actions &= (1u << int(Action::Charge)) - 1;
                s.player.heading = std::fmod(360. + in.heading, 360.);
                s.pitch = in.pitch;
                for (int k = 1; k < int(Action::View); ++k) {
                    if (!(in.actions & (1u << k))) continue;
                    if (i && Action(k) == Action::Mount) continue;
                    s.apply(t, s.input(Action(k)));
                }
                s.rifle.held = in.held;
                s.rifle.pressed = in.pressed;
                s.rifle.sight = in.sight;
                bool fired = s.apply(t, s.input(Action::Frame, dt, in.f, in.s, in.turn, in.lean));
                if (i == local) shot = fired;
                if (arena.enabled()) {
                    for (unsigned j = 0; j < count; ++j) {
                        if (players[j].player.alive || arena.respawn[j] > 0) continue;
                        arena.respawn[j] = 3.;
                        ++arena.deaths[j];
                        if (fired && i != j) ++arena.frags[i];
                    }
                }
            }
        }
        for (unsigned i = 0; i < count; ++i)
            if (i != lead) players[i].scene.status = world.status;
        if (arena.enabled()) arena.score(count);
        world.participant(local);
        return shot;
    }
    static void recover(Session &s) {
        auto &p = s.player;
        p.alive = true;
        p.health = 40;
        p.hurt = 0;
        p.hurtHeading = -1;
        s.rifle.release();
        s.rifle.reload = s.rifle.hit = s.rifle.kick = 0;
    }
    // Only the host assigns casualties and accumulates uninterrupted hold
    // time. Clients send one button bit and cannot select a target remotely.
    void treat(const Terrain &terrain, double dt) {
        if (!revive || !authority) return;
        for (unsigned i = 0; i < count; ++i) {
            auto &s = players[i];
            auto &a = aid[i];
            unsigned target = 0;
            double best = 2.25;
            auto &u = s.player;
            if (!s.ended()) {
                for (unsigned j = 0; j < count; ++j) {
                    auto &v = players[j].player;
                    if (v.alive) continue;
                    auto distance = std::hypot(u.x - v.x, u.y - v.y, u.z - v.z);
                    if (distance <= best && s.scene.canRevive(i, j, terrain)) {
                        target = j + 1;
                        best = distance;
                    }
                }
            }
            if (target != a.target) a = {target, 0};
            auto &in = inputs[i];
            if (!target || !in.help || in.held || in.pressed || in.f || in.s ||
                s.rifle.pending || s.rifle.reload > 0 || u.hurt > 0) {
                a.time = 0;
                continue;
            }
            a.time += dt;
            if (a.time + 1.e-9 >= hold) {
                recover(players[target - 1]);
                for (auto &other : aid)
                    if (other.target == target) other = {};
            }
        }
    }
    uint32_t digest() const {
        const auto &scene = players[0].scene;
        auto &events = scene.missionEvents();
        uint32_t h = uint32_t(events.result);
        auto mix = [&](uint32_t n) { h = (h ^ n) * 16777619u; };
        for (size_t i = 0; i < events.triggered.size(); ++i)
            mix(events.triggered[i] + 2 * events.latched(i));
        for (auto &o : scene.positions()) {
            mix(o.alive);
            mix(uint32_t(int32_t(o.x * 100)));
            mix(uint32_t(int32_t(o.y * 100)));
            mix(uint32_t(int32_t(o.z * 100)));
        }
        if (arena.enabled()) {
            mix(arena.winner);
            mix(arena.finished);
            for (unsigned i = 0; i < count; ++i) {
                mix(arena.frags[i]);
                mix(arena.deaths[i]);
            }
        }
        return h;
    }
    void snapshot(Packet &p) {
        if (authority) p.put(digest());
        else require(p.get() == digest(), "Co-op world diverged. Check both installations and builds.");
        for (unsigned i = 0; i < count; ++i) {
            auto &s = players[i];
            auto &u = s.player;
            auto &gun = s.rifle;
            if (authority) {
                p.real(u.x); p.real(u.y); p.real(u.z); p.real(u.heading);
                p.put(u.health); p.put(gun.magazine); p.put(gun.reserve);
                p.put(aid[i].target | (uint32_t(aid[i].time * 1000) << 3));
            } else {
                u.x = p.real(-65536, 65536);
                u.y = p.real(-65536, 65536);
                u.z = p.real(-65536, 65536);
                u.heading = p.real(-720, 720);
                auto hp = p.get(), rounds = p.get(), reserve = p.get();
                require(hp <= 100 && rounds <= unsigned(gun.capacity) && reserve <= 65535,
                        "Invalid co-op snapshot");
                auto state = p.get();
                aid[i] = {state & 7, (state >> 3) * .001};
                require(aid[i].target <= count && aid[i].time <= hold && (revive || !state),
                        "Invalid co-op revive state");
                if (!u.alive && hp && revive) recover(s);
                u.alive = hp > 0;
                u.health = int(hp);
                gun.magazine = int(rounds);
                gun.reserve = int(reserve);
            }
        }
    }
  public:
    Arena arena;
    const bool authority;
    Mission map;
    std::optional<cine::Film> film;
    double introRemaining = 0, frameSeconds = 0;
    bool introFrame = false;
    std::array<Session, maxPlayers> players;
    unsigned count = 0, local = 0, connected = 1;
    uint32_t tick = 0, actions = 0;
    uint16_t port = 17480;
    bool generatedStarts = false;
    bool revive = false;
    static constexpr double hold = 3.;
    struct Aid {
        unsigned target = 0; // HUD slot, one-based. Zero means no casualty in reach.
        double time = 0;
    };
    std::array<Aid, maxPlayers> aid{};

    unsigned camera() const {
        if (arena.enabled()) return local;
        if (!players[local].player.alive)
            for (unsigned i = 0; i < count; ++i)
                if (players[i].player.alive) return i;
        return local;
    }

    Match(const std::filesystem::path &root, bool host, std::vector<std::filesystem::path> args,
          bool loopback = false, HostPolicy *dedicated = nullptr)
        : policy(dedicated), authority(host) {
        require(host || !policy, "Only the host can set a dedicated policy");
        if (policy) {
            connected = 0;
            while (cadence < 4 && rates[cadence] != policy->rate) ++cadence;
            require(cadence < 4, "Unsupported server rate");
        }
        namespace fs = std::filesystem;
        if (auto it = std::find(args.begin(), args.end(), "--revive"); it != args.end()) {
            require(host, "Only the host can enable revives");
            revive = true;
            args.erase(it);
        }
        auto option = [&](const char *key) {
            auto it = std::find(args.begin(), args.end(), key);
            if (it == args.end()) return std::string{};
            require(host && it + 1 != args.end(), "Expected host option value");
            auto value = (it + 1)->string();
            require(!value.empty(), "Missing host option value");
            args.erase(it, it + 2);
            return value;
        };
        auto mode = option("--mode");
        require(mode.empty() || mode == "coop" || mode == "dm" || mode == "tdm",
                "Expected coop, dm or tdm");
        arena.mode = mode == "dm" ? 1 : mode == "tdm" ? 2 : 0;
        if (arena.enabled()) {
            arena.name = option("--arena");
            auto score = option("--frag-limit"), time = option("--time-limit");
            if (!score.empty()) arena.fragLimit = number(score, 1, 100);
            if (!time.empty()) arena.minutes = number(time, 1, 120);
        }
        size_t i = host ? 2 : 1;
        require(args.size() >= i, "Use --host GAME CODE PLAYERS [PORT] or --join GAME IPv4 [PORT]");
        if (i < args.size() && args[i] != "--map")
            port = uint16_t(number(args[i++].string(), 1, 65535));
        std::string code;
        uint32_t expected = 0;
        if (host) {
            count = number(args[1].string(), 2, arena.enabled() ? maxPlayers : 4);
            require(!policy || policy->bots < count, "Reserve at least one slot for a human");
            networkSlots = count - (policy ? policy->bots : 0u);
            code = args[0].string();
        } else {
            auto ip = args[0].string();
            require(!ip.empty(), "Missing host IPv4 address");
            peers[0].open(ip, port);
            Packet hello;
            require(peers[0].receive(hello, 15), "Host did not answer");
            hello.check(Packet::Hello, 0);
            count = hello.get();
            local = hello.get();
            expected = hello.get();
            auto options = hello.get();
            arena.mode = options >> 4;
            require(arena.mode <= 2, "Invalid multiplayer mode");
            if (arena.enabled()) {
                arena.fragLimit = hello.get();
                arena.minutes = hello.get();
                auto length = hello.get();
                require(length <= 8, "Invalid arena name length");
                for (unsigned n = 0; n < length; ++n) {
                    auto ch = hello.get();
                    require(ch < 128, "Invalid arena name");
                    arena.name += char(ch);
                }
            }
            options &= 15;
            require(options <= 15 && ((options & 2) || options < 2), "Invalid co-op rules");
            cadence = options >> 2;
            revive = (options & 1) != 0;
            require(count >= 2 && count <= (arena.enabled() ? maxPlayers : 4) &&
                    (local || (options & 2)) && local < count, "Invalid team assignment");
            for (int k = 0; k < 4; ++k) code += char(hello.get());
        }
        auto codes = catalog(root);
        require(std::find(codes.begin(), codes.end(), code) != codes.end(), "Unknown co-op mission");
        std::string stem = "cc" + code;
        stem[2] += 'a' - 'A';
        stem[3] += 'a' - 'A';
        auto folder = root / "CampaignCoop" / "LAN";
        require(!arena.enabled() || (!revive && i == args.size()),
                "Deathmatch cannot use revive or custom co-op maps");
        if (!arena.name.empty()) {
            require(code == "BH00", "Use BH00 with --arena");
            map = arena.loadMap(root, fingerprint);
        } else if (i < args.size()) {
            require(args[i++] == "--map" && i < args.size() && args.size() <= i + 2,
                    "Expected --map FILE.bms [FILE.wac]");
            Playtest source;
            source.base = code;
            source.bms = args[i++];
            if (i < args.size()) source.wac = args[i];
            map = source.load(&fingerprint);
            auto movie = cine::Film::load(source.bms, map.events.size());
            if (!movie.intro.empty() || !movie.outro.empty() || !movie.cues.empty()) {
                fingerprint = (fingerprint ^ movie.content) * 16777619u;
                for (const auto &shot : movie.intro) introRemaining += shot.duration;
                film.emplace(std::move(movie));
            }
            require(std::count_if(map.objects.begin(), map.objects.end(),
                                  [](const Object &o) { return o.type == 6001; }) >= count,
                    "Custom co-op maps need one start per player");
        } else if (!arena.enabled() && fs::exists(folder / (stem + ".bms"))) {
            Playtest source;
            source.base = code;
            generatedStarts = true;
            source.bms = folder / (stem + ".bms");
            map = source.load(&fingerprint);
        } else {
            map = load(root, code);
            bool ts = code[0] == 'T';
            for (auto b : member(root / (ts ? "EXP1.PFF" : "localres.pff"),
                                 (ts ? "tsbhd_" : "spbhd_") + code.substr(2) + ".bms"))
                fingerprint = (fingerprint ^ b) * 16777619u;
        }
        // Loading the same bytes via --map preserves every authored start.
        // Reject mixed spawn policies before the first lockstep frame.
        if (generatedStarts) fingerprint = (fingerprint ^ 1u) * 16777619u;
        if (arena.enabled()) arena.configure(map, count);
        for (unsigned char b : map.script) fingerprint = (fingerprint ^ b) * 16777619u;
        for (const auto &entry : items::overrides(root)) {
            fingerprint = (fingerprint ^ unsigned(entry.first)) * 16777619u;
            for (unsigned char b : entry.second) fingerprint = (fingerprint ^ b) * 16777619u;
            fingerprint *= 16777619u;
        }
        if (host) listener.open("", port, loopback, policy ? policy->bindIp : "");
        else require(expected == fingerprint, "Host and client mission files differ");
    }

    void begin(const std::filesystem::path &root, const Terrain &t) {
        auto &first = players[0];
        first.begin(root, map, t, false);
        std::vector<Object> starts;
        for (const auto &o : map.objects)
            if (o.type == 6001) starts.push_back(o);
        if (arena.enabled()) starts = {map.start};
        std::vector<Player *> roster{&first.player};
        for (unsigned i = 1; i < count; ++i) {
            auto &s = players[i];
            s.scene = first.scene;
            s.player = Player(i < starts.size() ? starts[i] : starts.front());
            if (i >= starts.size()) {
                // Stock single-player maps and the shared Jungle Airfield
                // helicopter marker have one start. Form a compact second
                // rank relative to the authored heading, preserving deck Z.
                double yaw = s.player.heading * .017453292519943295;
                double side = i == 1 ? -.8 : i == 2 ? .8 : 0.;
                double back = i == 3 ? .95 : .25;
                s.player.x += side * std::cos(yaw) - back * std::sin(yaw);
                s.player.y -= side * std::sin(yaw) + back * std::cos(yaw);
                if (!first.player.carrier)
                    s.player.z = std::max(s.player.z, t.height(s.player.x, s.player.y));
            }
            // Campaign Co-op reserves these IDs for its compact 1.35 m formation.
            const auto &lead = first.player;
            bool automatic = i >= starts.size() ||
                (generatedStarts && starts[i].id == 10000 - int(i) && s.player.z == lead.z &&
                 std::abs(std::hypot(s.player.x - lead.x, s.player.y - lead.y) - 1.35) < .001);
            if (automatic && !arena.enabled() && !lead.carrier &&
                !first.scene.clearFormation(lead, s.player))
                s.player = Player(starts.front());
            s.rifle = Rifle(map.primary);
            roster.push_back(&s.player);
        }
        if (arena.enabled()) {
            first.scene.versus(arena.mode == 2);
            for (unsigned i = 0; i < count; ++i) arena.spawn(players[i], t, i);
        }
        first.scene.team(roster, local, revive);
        first.scene.participant(local);
        progress = Clock::now();
    }

    // Non-blocking receive. A tick cannot advance until the full roster
    // submits input. No player can submit time, coordinates or damage.
    bool update(const Terrain &t, double dt, const Input &control, bool &fired) {
        if (arena.finished) return false;
        elapsed = std::min(.1, elapsed + dt);
        auto now = Clock::now();
        Packet packet;
        if (authority) {
            accept();
            for (unsigned i = firstRemote(); i < connected; ++i)
                if (peers[i].receive(packet)) {
                    require(!ready[i], "Unexpected second co-op input");
                    packet.check(Packet::Input, tick);
                    inputs[i] = Input::get(packet);
                    if (policy) policy->filter(i, inputs[i]);
                    ready[i] = true;
                }
            if (connected != networkSlots || elapsed + remainderSeconds < 1. / rates[cadence]) return false;
            require(now - progress < std::chrono::seconds(30), "Co-op client timed out");
            auto end = ready.begin() + networkSlots;
            if (std::find(ready.begin() + firstRemote(), end, false) != end)
                return false;
            if (!policy) {
                inputs[0] = control;
                inputs[0].actions = actions;
                actions = 0;
            }
            packet = Packet(Packet::Frame, tick, count);
            if (cadence) {
                // Carry timer overshoot for high rates. Do not accumulate a
                // backlog while waiting for a slow guest or loading a map.
                const double period = 1. / rates[cadence];
                const double available = elapsed + remainderSeconds;
                remainderSeconds = std::min(period * .5, available - period);
                elapsed = std::min(.1, available - remainderSeconds);
                elapsed = std::max(period, elapsed);
            }
            for (unsigned i = networkSlots; policy && i < count; ++i) {
                // Run once per simulated frame, after all network inputs arrive.
                // Normalize the angles and apply the same decoder bounds as a peer.
                auto input = policy->bot(*this, t, i, elapsed);
                Packet controls;
                input.put(controls);
                controls.cursor = 0;
                inputs[i] = Input::get(controls);
            }
            packet.real(elapsed);
            for (unsigned i = 0; i < count; ++i) inputs[i].put(packet);
            // Round-trip through the same normalization as client controls.
            inputs[0].heading = std::remainder(inputs[0].heading, 360.);
        } else {
            if (!submitted) {
                Packet request(Packet::Input, tick);
                Input in = control;
                in.actions = actions;
                actions = 0;
                in.put(request);
                peers[0].send(request);
                submitted = true;
            }
            require(!tick || now - progress < std::chrono::seconds(30), "Co-op host timed out");
            if (!peers[0].receive(packet, 0, count)) return false;
            packet.check(Packet::Frame, tick);
            elapsed = packet.real(1. / rates[cadence], .1);
            for (unsigned i = 0; i < count; ++i) inputs[i] = Input::get(packet);
            submitted = false;
        }
        // The lobby starts the camera clock only when every player is ready.
        // Keep exchanging frames so a long introduction cannot time out.
        frameSeconds = elapsed;
        introFrame = introRemaining > 0;
        if (introFrame) {
            introRemaining = std::max(0., introRemaining-elapsed);
            fired = false;
        } else {
            fired = advance(t, elapsed);
            treat(t, elapsed);
        }
        snapshot(packet);
        require(count <= 4 || packet.cursor == packet.length, "Incorrect arena frame size");
        if (authority)
            for (unsigned i = firstRemote(); i < networkSlots; ++i)
                peers[i].send(packet);
        ++tick;
        elapsed = 0;
        ready.fill(false);
        progress = now;
        return true;
    }
};
} // namespace bhd::coop
