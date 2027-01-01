#include "wac.hpp"
#include "routes.hpp"
#include "actors.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <limits>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <string_view>

namespace bhd {
namespace {
using Words = std::vector<std::string>;
using Number = std::optional<int>;
using Color = WacRuntime::Color;
using Weather = WacRuntime::Weather;
using Channel = Color Weather::*;
const std::map<std::string, Channel> colors = {
    {"sky", &Weather::sky},        {"sun", &Weather::sun},      {"ground", &Weather::ground},
    {"cloud", &Weather::cloud},    {"fogcolor", &Weather::fog}, {"skyfogcolor", &Weather::skyFog},
    {"ceiling", &Weather::ceiling}};

// Keep quoted text intact. Retail scripts use both set(v1, 0) and set v1 0.
Words lex(const std::string &line) {
    Words out;
    for (size_t i = 0; i < line.size();) {
        char c = line[i++];
        if (c == ';' || (c == '/' && (out.empty() || (i < line.size() && line[i] == '/'))))
            break;
        if (c == ' ' || c == '\t' || c == '\r')
            continue;
        if (c == '"') {
            auto end = line.find('"', i);
            if (end == std::string::npos)
                return {"?"};
            out.push_back(line.substr(i - 1, end - i + 2));
            i = end + 1;
        } else if (c == '(' || c == ')' || c == ',')
            out.emplace_back(1, c);
        else {
            size_t start = i - 1;
            while (i < line.size() &&
                   std::string_view(" \t\r(),;\"/").find(line[i]) == std::string_view::npos)
                ++i;
            auto word = line.substr(start, i - start);
            for (char &ch : word)
                if (ch >= 'A' && ch <= 'Z')
                    ch += 'a' - 'A';
            out.push_back(std::move(word));
        }
    }
    return out;
}

Number number(const std::string &s) {
    int n = 0;
    auto r = std::from_chars(s.data(), s.data() + s.size(), n);
    if (r.ec != std::errc{} || r.ptr != s.data() + s.size())
        return {};
    return n;
}
Number variable(const std::string &s) {
    if (s.empty() || s[0] != 'v')
        return {};
    auto v = number(s.substr(1));
    return v && *v >= 0 && *v <= 511 ? v : Number{};
}
bool isQuoted(const std::string &s) { return s.size() >= 2 && s.front() == '"' && s.back() == '"'; }
std::string unquote(const std::string &s) { return isQuoted(s) ? s.substr(1, s.size() - 2) : s; }

bool voice(const std::string &op) {
    return op == "ssnradio" || op == "ssnwave" || op == "nearwave";
}

// PFF names are case-insensitive basenames.
std::string voiceName(std::string name) {
    if (name.size() <= 4 || name.size() > 16 || name.find('.') != name.size() - 4)
        return {};
    for (auto &c : name)
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
    if (name.substr(name.size() - 4) != ".wav" ||
        name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_.-") != std::string::npos)
        return {};
    return name;
}

// Only accept the mono 22 kHz RIFF layouts found in the retail dialogue.
// Compressed clip lengths come from the sample count, not padded block bytes.
double seconds(const Bytes &b) {
    auto tag = [&](size_t i, const char *s) { return !std::memcmp(b.data() + i, s, 4); };
    auto u16 = [&](size_t i) { return b[i] | unsigned(b[i + 1]) << 8; };
    auto u32 = [&](size_t i) { return u16(i) | u16(i + 2) << 16; };
    if (b.size() < 44 || !tag(0, "RIFF") || u32(4) != b.size() - 8 || !tag(8, "WAVE") ||
        !tag(12, "fmt ") || u16(22) != 1 || u32(24) != 22050)
        return 0;
    if (u32(16) == 16 && u16(20) == 1 && tag(36, "data") && (u16(34) == 8 || u16(34) == 16) &&
        u16(32) == u16(34) / 8 && u32(40) <= b.size() - 44)
        return (u32(40) / u16(32)) / 22050.;
    if (b.size() >= 60 && u32(16) == 20 && u16(20) == 17 && u16(32) == 512 && u16(34) == 4 &&
        u16(36) == 2 && u16(38) == 1017 && tag(40, "fact") && u32(44) == 4 && tag(52, "data") &&
        u32(56) <= b.size() - 60 && !(u32(56) % 512) && u32(48) <= u32(56) / 512 * 1017)
        return u32(48) / 22050.;
    return 0;
}

struct Call {
    std::string op;
    Words args;
    bool invert = false;
    std::string join;
};

bool decode(Call &call, const Words &w, size_t i, size_t end, bool test) {
    if (test && i < end && w[i] == "not") {
        ++i;
        call.invert = true;
    }
    if (i == end)
        return false;
    call.op = w[i++];
    bool parens = i < end && w[i] == "(";
    if (parens) {
        ++i;
        if (i == end || w[--end] != ")")
            return false;
    }
    // BH10 closes the speaker argument early in the event 30 follow-up.
    // Accept that spelling only for a positive SSN and quoted PFF voice.
    if (!test && parens && call.op == "ssnradio" && end - i == 4 && w[i + 1] == ")" &&
        w[i + 2] == "," && number(w[i]).value_or(0) > 0 && isQuoted(w[i + 3]) &&
        !voiceName(unquote(w[i + 3])).empty()) {
        call.args = {w[i], w[i + 3]};
        return true;
    }
    while (i < end) {
        if (w[i] == "(" || w[i] == ")" || w[i] == ",")
            return false;
        call.args.push_back(w[i++]);
        if (i < end && w[i] == ",") {
            if (++i == end)
                return false;
        } else if (parens && i < end)
            return false;
    }
    // The BH13 WAC header uses location(1501) for entering area 1501.
    if (test && call.op == "location") {
        if (call.args.size() != 1 || number(call.args[0]).value_or(0) <= 0)
            return false;
        call.op = "area";
    }
    const auto &op = call.op;
    size_t count = call.args.size();
    if (test) {
        if (op == "meride" || op == "ssngun" || op == "ssnalive" || op == "ssndead" ||
            op == "random")
            return count == 1 && (number(call.args[0]).value_or(0) > 0 || variable(call.args[0]));
        if (op == "ssnride" || op == "ssnridessn")
            return count == (op == "ssnride" ? 1u : 2u) &&
                   std::all_of(call.args.begin(), call.args.end(), [](const auto &arg) {
                       return number(arg).value_or(0) > 0 || variable(arg);
                   });
        if (op == "link")
            return count == 2 && number(call.args[0]).value_or(0) < 0 &&
                   number(call.args[1]).value_or(-1) >= 0;
        if (op == "ssnarea" || op == "ssnarea3d")
            return count == 2 && (number(call.args[0]).value_or(0) > 0 || variable(call.args[0])) &&
                   number(call.args[1]).value_or(0) > 0;
        if (op == "area3d")
            return count == 1 && number(call.args[0]).value_or(0) > 0;
        if (op == "never" || op == "waveready" || op == "previous")
            return count == 0;
        if (op == "past" || op == "chain" || op == "area" || op == "event" || op == "elapse")
            return count == 1 && number(call.args[0]).value_or(-1) >= 0;
        return count == 2 &&
               (op == "eq" || op == "ne" || op == "ge" || op == "le" || op == "gt" || op == "lt");
    }
    // BH17 uses Wave for the player and SSNwave for squad replies.
    if ((op == "wave" || op == "nearwave") && count == 2 && isQuoted(call.args[0])) {
        // Resolve NearWave at execution against the live enemy roster.
        if (op == "wave")
            call.op = "ssnwave";
        call.args.insert(call.args.begin(), op == "nearwave" ? "0" : "10000");
        return true;
    }
    if (op == "ammoarea")
        return count == 2 && call.args[0] == "ammo_ai_mortar";
    if (op == "ammo2tgt")
        return count == 2 && (call.args[0] == "ammo_largelandmine" ||
                              call.args[0] == "ammo_grenadefb" || call.args[0] == "ammo_grenadesm");
    if (op == "ssntowp" || op == "telessn")
        return count == 2;
    if (op == "ssnanim")
        return count == 2 && (call.args[1] == "anim_idle_8" || call.args[1] == "anim_idle_2");
    if (op == "ssnrelease")
        return count == 1;
    if (op == "removessn" || op == "targetfx" || op == "killssn" || op == "kill" || op == "quake")
        return count == 1;
    if (op == "ssnguard" || op == "ssncspd" || op == "ssnpspd" || op == "ssnturn" || op == "ssnhp")
        return count == 2;
    if (colors.count(op) || op == "ssnwave")
        return count == 3;
    if (op == "set" || op == "add" || op == "sunfade" || op == "ssnradio" || op == "sound2tgt" ||
        op == "ss2ssn")
        return count == 2;
    if (op == "text")
        return count == 1 && isQuoted(call.args[0]);
    return count == 1 && (op == "inc" || op == "fogdist" || op == "fogtype" || op == "colorfade" ||
                          op == "skyheight");
}

struct Statement {
    Call action;
    size_t child = 0;
};
struct Block {
    std::vector<Call> condition;
    std::vector<Statement> yes, no;
    double previous = -1;
    size_t predecessor = 0;
    bool disabled = false, changesUnits = false;
};
bool condition(Block &block, const Words &w, size_t &failed) {
    if (w.size() < 3 || w.back() != "then")
        return false;
    size_t start = 1;
    for (size_t i = 1; i < w.size(); ++i) {
        if (i + 1 != w.size() && w[i] != "and" && w[i] != "or" && w[i] != "xor")
            continue;
        Call call;
        if (!decode(call, w, start, i, true)) {
            failed = start + (start < i && w[start] == "not");
            return false;
        }
        call.join = w[start - 1];
        block.condition.push_back(std::move(call));
        start = i + 1;
    }
    return !block.condition.empty();
}
} // namespace

struct WacRuntime::Program {
    std::vector<Block> blocks{1};
    std::map<int, Record> areas;
    struct Fade {
        Channel channel;
        Color from, to;
        double start, duration;
    };
    std::vector<Fade> fades;
    std::map<std::string, AudioRequest> samples;
    bool useSamples = false;
    double busyUntil = 0, quakeUntil = 0;
    size_t actorStart = 0;
    struct Subject {
        size_t index;
        bool vehicle;
        int carrier;
    };
    std::map<int, Subject> subjects;
    std::map<int, size_t> portals;
    std::map<int, std::array<double, 3>> targets;
    // Keep shell placement independent of WAC random and RND.
    std::minstd_rand scatter{1789};
    std::map<std::pair<int, int>, size_t> markers;
    // The retail scripts specify one chance in N and use RND=2..N for
    // alternatives (BH14). A repeatable stream keeps replay tests stable.
    std::minstd_rand rng{1};
    Number rnd;

    void voices(const std::filesystem::path &root) {
        if (root.empty())
            return;
        useSamples = true;
        for (auto &block : blocks) {
            if (block.disabled)
                continue;
            for (auto branch : {&block.yes, &block.no}) {
                for (auto &s : *branch) {
                    if (!voice(s.action.op))
                        continue;
                    auto name = voiceName(unquote(s.action.args[1]));
                    if (name.empty() || samples.count(name))
                        continue;
                    auto &sample = samples[name];
                    for (auto archive : {"EXP1.PFF", "localres.pff", "resource.pff"}) {
                        try {
                            auto data = member(root / archive, name);
                            sample.duration = seconds(data);
                            if (sample.duration > 0)
                                sample.bytes = std::make_shared<Bytes>(std::move(data));
                            break;
                        } catch (const std::runtime_error &) {
                        }
                    }
                }
            }
        }
    }

    int duration = 0;
    double clock = 0;
    unsigned long long nextTick = 0;

    bool compile(const Mission &mission, std::vector<Diagnostic> *issues = nullptr) {
        size_t row = 0;
        std::array<size_t, 32> opening{};
        auto fail = [&](const char *reason, size_t at = 0) {
            // Structural errors disable the entire script, including previous blocks.
            if (issues)
                issues->assign(1, Diagnostic{at ? at : row, 0, reason, {}});
            return false;
        };
        auto reject = [&](size_t line, size_t block, const char *reason, const std::string &op) {
            if (!issues || issues->size() >= 8192)
                return;
            // Never print arbitrary script text or terminal controls.
            auto safe = op.size() <= 40 && op.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos;
            issues->push_back({line, block, reason, safe ? op : "?"});
        };
        actorStart = mission.actorStart;

        for (const auto &a : mission.areas) {
            if (a[7] == 0 || a[7] == 1 || a[7] == 2) {
                if (!areas.emplace(a[0], a).second)
                    areas[a[0]] = {};
            }
        }
        if (mission.script.size() > 1024 * 1024)
            return fail("script exceeds 1 MiB", 1);
        std::istringstream input(mission.script);
        std::vector<std::pair<size_t, bool>> stack{{0, false}};
        std::string line;
        while (std::getline(input, line)) {
            ++row;
            if (line.size() > 4096 || line.find(char(0)) != std::string::npos)
                return fail("line exceeds 4096 bytes or contains a NUL byte");
            auto w = lex(line);
            if (w.empty())
                continue;
            if (w.front() == "endif") {
                if (w.size() != 1 || stack.size() == 1)
                    return fail("unexpected endif or trailing text");
                stack.pop_back();
                continue;
            }
            if (w.front() == "else") {
                if (stack.size() == 1 || stack.back().second)
                    return fail("unmatched or repeated else");
                stack.back().second = true;
                w.erase(w.begin());
                if (w.empty())
                    continue;
                if (w[0] != "if")
                    return fail("expected if after else");
            }
            auto [index, alternate] = stack.back();
            auto &b = blocks[index];
            auto &branch = alternate ? b.no : b.yes;
            if (w[0] == "if") {
                if (stack.size() >= 32 || blocks.size() >= 4096)
                    return fail("script exceeds nesting or block limit");
                // BH11 continues the final boarding test after an AND,
                // with a line of comments between the two passenger lists.
                opening[stack.size()] = row;
                std::vector<std::pair<size_t, size_t>> spans;
                while (w.back() == "and" || w.back() == "or" || w.back() == "xor") {
                    if (!std::getline(input, line))
                        return fail("incomplete continued condition", opening[stack.size()]);
                    ++row;
                    if (line.size() > 4096 || line.find(char(0)) != std::string::npos)
                        return fail("line exceeds 4096 bytes or contains a NUL byte");
                    auto more = lex(line);
                    if (issues && !more.empty())
                        spans.emplace_back(w.size(), row);
                    if (w.size() + more.size() > 4096)
                        return fail("continued condition exceeds token limit");
                    w.insert(w.end(), more.begin(), more.end());
                }
                size_t child = blocks.size();
                size_t predecessor = branch.empty() ? 0 : branch.back().child;
                branch.push_back({{}, child});
                stack.emplace_back(child, false);
                auto &nested = blocks.emplace_back();
                nested.predecessor = predecessor;
                size_t failed = 0;
                nested.disabled = !condition(nested, w, failed);
                if (issues && nested.disabled) {
                    size_t at = opening[stack.size() - 1];
                    for (auto [offset, physical] : spans)
                        if (offset <= failed)
                            at = physical;
                    reject(at, child, "invalid or unsupported condition", w[failed]);
                }
            } else {
                Statement statement;
                // Jungle Raid omits the range on two lines. All 13 explicit
                // calls for these speakers use 1000. Keep other scripts strict.
                if (mission.code == "TS03" && mission.profile == SimulationProfile::Current &&
                    w.size() == 6 && w[0] == "ssnwave" && w[1] == "(" && w[3] == "," &&
                    isQuoted(w[4]) && w[5] == ")") {
                    auto clip = voiceName(unquote(w[4]));
                    if ((w[2] == "443" && clip == "tdltc103.wav") ||
                        (w[2] == "1722" && clip == "tdltb117.wav"))
                        w.insert(w.end() - 1, {",", "1000"});
                }
                if (!decode(statement.action, w, 0, w.size(), false)) {
                    b.disabled = true;
                    if (issues)
                        reject(row, index, "unknown command or invalid arguments", w.front());
                } else {
                    const auto &op = statement.action.op;
                    if (op == "removessn" || op == "ssnguard" || op == "kill" || op == "killssn")
                        for (const auto &frame : stack)
                            blocks[frame.first].changesUnits = true;
                    branch.push_back(std::move(statement));
                }
            }
        }
        // People and Patrol use these same BMS indices and fixed passenger
        // assignments until the scene confirms a successful exit.
        for (size_t i = 0; i < mission.objects.size(); ++i) {
            const auto &o = mission.objects[i];
            if (o.type == 6088) {
                if (portals.emplace(o.waypoint, i).second)
                    targets[o.waypoint] = {o.x, o.y, o.z};
                else {
                    portals[o.waypoint] = SIZE_MAX;
                    targets.erase(o.waypoint);
                }
            }
            if (o.type == 6005 && o.route > 0 && o.route < 125 &&
                !markers.emplace(std::make_pair(o.route, o.waypoint), i).second)
                markers[{o.route, o.waypoint}] = SIZE_MAX;
            if (i >= actorStart && o.type != 1550 && !actorModel(o.type).empty())
                subjects.emplace(o.id, Subject{i, false, initialCarrier(mission, o)});
            else if (RouteRuntime::vehicle(o, mission.patrolBoatRules()))
                subjects.emplace(o.id, Subject{i, true, -1});
        }
        return stack.size() == 1 || fail("missing endif", opening[stack.size() - 1]);
    }

    Number value(const std::string &s, const EventRuntime &events) const {
        if (s == "rnd")
            return rnd;
        if (s == "gameover")
            return events.result != EventRuntime::Result::Running;
        if (auto id = variable(s)) {
            auto found = events.variables.find(*id);
            // The retail WAC language preamble defines V0..V511 as cleared on load.
            if (found == events.variables.end())
                return 0;
            return found->second;
        }
        return number(s);
    }

    // Unknown input is distinct from false, even under NOT and ELSE.
    std::optional<bool> test(const Call &c, size_t index, const Player &player,
                             const EventRuntime &events, const std::vector<Object> *positions,
                             bool killed) {
        const auto &b = blocks[index];
        if (c.op == "link") {
            // BH14 alternates speakers with link -2 N. The offset counts
            // nested IF statements too. A timed link pulses once per firing.
            int64_t target = int64_t(index) + *number(c.args[0]);
            if (target < 1 || blocks[target].disabled || blocks[target].previous < 0)
                return {};
            auto delay = *number(c.args[1]);
            return delay == 0 || clock == blocks[target].previous + delay;
        }
        if (c.op == "never")
            return b.previous < 0;
        if (c.op == "waveready")
            return clock >= busyUntil;
        if (c.op == "previous" || c.op == "chain") {
            if (!b.predecessor)
                return {};
            // A failed, unsupported or not-yet-evaluated predecessor cannot
            // unlock either branch of a dependent dialogue block.
            double previous = blocks[b.predecessor].previous;
            if (previous < 0)
                return {};
            if (c.op == "previous")
                return true;
            // BH19 chains have no NEVER guard. Consume each predecessor
            // firing once, allowing WaveReady to defer a reply in TS04.
            auto delay = *number(c.args[0]);
            return clock >= previous + delay && b.previous < previous + delay;
        }
        auto x = value(c.args[0], events);
        if (!x)
            return {};
        if (c.op == "random") {
            if (*x <= 0)
                return {};
            rnd = std::uniform_int_distribution<int>(1, *x)(rng);
            return *rnd == 1;
        }
        if (c.op == "ssngun") {
            if (*x == 10000)
                return player.usingGun;
            return {};
        }
        if (c.op == "ssnride" || c.op == "ssnridessn") {
            auto vehicle = [&](int ssn) {
                auto it = subjects.find(ssn);
                return it != subjects.end() && it->second.vehicle && events.life.alive(ssn);
            };
            bool playerAboard = player.alive && !killed && player.carrier > 0;
            if (c.op == "ssnride") {
                if (!vehicle(*x))
                    return {};
                if (playerAboard && player.carrier == *x)
                    return true;
                for (const auto &[id, actor] : subjects)
                    if (actor.carrier == *x && events.life.alive(id))
                        return true;
                return false;
            }
            // The WAC reference explicitly allows either argument order.
            auto y = value(c.args[1], events);
            if (!y)
                return {};
            int ride = *x, rider = *y;
            if (!vehicle(ride))
                std::swap(ride, rider);
            if (!vehicle(ride))
                return {};
            if (rider == 10000)
                return playerAboard && player.carrier == ride;
            auto it = subjects.find(rider);
            if (it == subjects.end() || it->second.vehicle || !events.life.active(rider))
                return {};
            return events.life.alive(rider) && it->second.carrier == ride;
        }
        if (c.op == "meride") {
            if (*x <= 0)
                return {};
            return player.carrier == *x;
        }
        if (c.op == "ssnalive" || c.op == "ssndead") {
            if (*x != 10000 && !events.life.active(*x))
                return {};
            bool alive = *x == 10000 ? player.alive && !killed : events.life.alive(*x);
            return c.op == "ssnalive" ? alive : !alive;
        }
        if (c.op == "past")
            return clock >= *x;
        if (c.op == "elapse")
            return clock - std::max(0., b.previous) >= *x;
        if (c.op == "event") {
            size_t i = size_t(*x);
            if (i >= events.implemented.size() || !events.implemented[i])
                return {};
            return events.triggered[i];
        }
        if (c.op == "area" || c.op == "area3d" || c.op == "ssnarea" || c.op == "ssnarea3d") {
            const bool actor = c.args.size() == 2;
            const bool volume = c.op == "area3d" || c.op == "ssnarea3d";
            auto it = areas.find(actor ? *number(c.args[1]) : *x);
            if (it == areas.end())
                return {};
            auto &a = it->second;
            // BH10 and BH17 area3D references have flag 2 and bounds in
            // words 5 and 6, on the same 16.16 grid as their XY rectangle.
            // BH20 area(11) uses a 3D box but Area ignores height.
            if (a[1] >= a[2] || a[3] >= a[4] || (actor && !volume && a[7] == 2) ||
                (volume && (a[7] != 2 || a[5] >= a[6])))
                return {};
            double px = player.x, py = player.y, pz = player.z;
            if (actor && *x != 10000) {
                if (!positions || !events.life.active(*x))
                    return {};
                const Object *unit = nullptr;
                for (const auto &o : *positions)
                    if (o.id == *x) {
                        if (unit)
                            return {};
                        unit = &o;
                    }
                if (!unit)
                    return {};
                px = unit->x;
                py = unit->y;
                pz = unit->z;
            }
            if (!std::isfinite(px) || !std::isfinite(py) || (volume && !std::isfinite(pz)))
                return {};
            auto within = [](double v, int lo, int hi) {
                return lo <= v * 65536 && v * 65536 <= hi;
            };
            if (!actor || *x == 10000)
                for (auto *member : events.members)
                    if (member->alive && within(member->x, a[1], a[2]) &&
                        within(member->y, a[3], a[4]) &&
                        (!volume || within(member->z, a[5], a[6])))
                        return true;
            return within(px, a[1], a[2]) && within(py, a[3], a[4]) &&
                   (!volume || within(pz, a[5], a[6]));
        }
        auto y = value(c.args[1], events);
        if (!y)
            return {};
        if (c.op == "eq")
            return *x == *y;
        if (c.op == "ne")
            return *x != *y;
        if (c.op == "ge")
            return *x >= *y;
        if (c.op == "le")
            return *x <= *y;
        if (c.op == "gt")
            return *x > *y;
        if (c.op == "lt")
            return *x < *y;
        return {};
    }

    void interpolate(Weather &weather, double now) {
        for (auto &f : fades) {
            double t = std::clamp((now - f.start) / f.duration, 0., 1.);
            for (int i = 0; i < 3; ++i)
                (weather.*f.channel)[i] = f.from[i] + t * (f.to[i] - f.from[i]);
        }
        fades.erase(std::remove_if(fades.begin(), fades.end(),
                                   [now](const Fade &f) { return now >= f.start + f.duration; }),
                    fades.end());
    }

    bool command(const Call &c, WacRuntime &w, EventRuntime &e, const Player &p,
                 const std::vector<Object> *positions) {
        auto &a = c.args;
        if (c.op == "text") {
            w.message = unquote(a[0]);
            return true;
        }
        if (c.op == "ammoarea" || c.op == "ammo2tgt") {
            auto id = value(a[1], e);
            if (!id || *id <= 0 || w.strikes.size() >= 4096)
                return false;
            if (c.op == "ammoarea") {
                auto it = areas.find(*id);
                if (it == areas.end() || !validArea(it->second) || it->second[7] != 0)
                    return false;
                auto coordinate = [&](int axis) {
                    auto &box = it->second;
                    double f = double(scatter() - scatter.min()) /
                               (double(scatter.max()) - scatter.min() + 1.);
                    return (box[axis] + (double(box[axis + 1]) - box[axis]) * f) / 65536.;
                };
                w.strikes.push_back({Strike::Mortar, *id, clock, coordinate(1), coordinate(3), 0});
            } else {
                auto it = targets.find(*id);
                if (it == targets.end())
                    return false;
                auto [x, y, z] = it->second;
                if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))
                    return false;
                auto kind = a[0] == "ammo_grenadefb" ? Strike::Flashbang
                          : a[0] == "ammo_grenadesm" ? Strike::Smoke
                                                      : Strike::LargeMine;
                w.strikes.push_back({kind, *id, clock, x, y, z});
            }
            return true;
        }
        if (voice(c.op) || c.op == "sound2tgt" || c.op == "ss2ssn") {
            int i = voice(c.op) ? 0 : 1;
            auto id = value(a[i], e);
            if (c.op == "nearwave") {
                // BH15 radio encounters. The WAC preamble specifies the
                // nearest enemy as speaker, and distance as the hearing limit.
                if (!positions)
                    return false;
                double closest = std::numeric_limits<double>::infinity();
                for (size_t n = actorStart; n < positions->size(); ++n) {
                    const auto &unit = positions->at(n);
                    if (unit.team != 2 || !unit.alive || !e.life.alive(unit.id))
                        continue;
                    double d = std::hypot(unit.x - p.x, unit.y - p.y, unit.z - p.z);
                    if (d < closest) {
                        id = unit.id;
                        closest = d;
                    }
                }
            }
            auto sound = unquote(a[1 - i]);
            if (!id || *id < 0 || sound.empty() || sound.size() > 64 ||
                sound.find_first_not_of(
                    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") !=
                    std::string::npos)
                return false;
            AudioRequest request;
            if (voice(c.op)) {
                auto name = voiceName(sound);
                if (*id <= 0 || name.empty())
                    return false;
                if (c.op == "ssnwave" || c.op == "nearwave") {
                    auto distance = value(a[2], e);
                    if (!distance || *distance <= 0)
                        return false;
                    request.distance = *distance;
                }
                if (useSamples) {
                    auto it = samples.find(name);
                    if (it == samples.end() || !it->second.bytes)
                        return false;
                    request.bytes = it->second.bytes;
                    request.duration = it->second.duration;
                }
                busyUntil = std::max(busyUntil, clock + request.duration);
            }
            request.command = c.op;
            request.sound = sound;
            request.target = *id;
            request.time = clock;
            w.audio.push_back(std::move(request));
            return true;
        }
        if (c.op == "set" || c.op == "inc" || c.op == "add") {
            auto x = c.op == "inc" ? Number{1} : value(a[1], e);
            if (!x)
                return false;
            if (a[0] == "seatbelt" && c.op == "set" && (*x == 0 || *x == 1)) {
                w.seatbelt = *x;
                return true;
            }
            auto id = variable(a[0]);
            if (!id)
                return false;
            if (c.op == "set") {
                e.variables[*id] = *x;
                return true;
            }
            auto base = value(a[0], e);
            if (!base)
                return false;
            int64_t result = int64_t(*base) + *x;
            if (result < std::numeric_limits<int>::min() ||
                result > std::numeric_limits<int>::max())
                return false;
            e.variables[*id] = int(result);
            return true;
        }
        auto x = value(a[0], e);
        if (!x || *x < 0)
            return false;
        if (c.op == "quake") {
            // The retail WAC help specifies tenths of a second.
            quakeUntil = clock + *x / 10.;
            return true;
        }
        if (c.op == "killssn" && *x == 10000) {
            w.killPlayer = true;
            return true;
        }
        if (c.op == "kill" || c.op == "killssn")
            return e.life.apply({0, c.op == "kill" ? 2 : 20, 0, *x, -1, -1, -1, 0});
        if (c.op == "ssntowp" || c.op == "telessn") {
            auto it = subjects.find(*x);
            auto destination = value(a[1], e);
            if (it == subjects.end() || it->second.vehicle || !destination || *destination < 0 ||
                !e.life.alive(*x))
                return false;
            const auto &actor = it->second;
            EventRuntime::Command order{actor.index, *x, false};
            if (c.op == "telessn") {
                // BH03 uses the target number, not the marker's own SSN.
                auto portal = portals.find(*destination);
                if (actor.carrier >= 0 || portal == portals.end() || portal->second == SIZE_MAX)
                    return false;
                order.teleport = portal->second;
            } else if (*destination == 0) {
                order.clearRoute = true;
            } else {
                if (actor.carrier >= 0)
                    return false;
                order.route = *destination;
                if (order.route < 125) {
                    // BH03 list 101 starts at point 1, list 93 at point 0.
                    auto first = markers.lower_bound({order.route, 0});
                    if (first == markers.end() || first->first.first != order.route ||
                        first->second == SIZE_MAX)
                        return false;
                    order.point = first->first.second;
                } else if (order.route != 126 && order.route != 127)
                    return false;
            }
            w.movementOrders.push_back(order);
            return true;
        }
        if (c.op == "ssnanim" || c.op == "ssnrelease") {
            auto it = subjects.find(*x);
            if (it == subjects.end() || it->second.vehicle || it->second.carrier < 0 ||
                !e.life.active(*x))
                return false;
            if (e.life.alive(*x)) {
                if (c.op == "ssnrelease")
                    w.releaseOrders.push_back(*x);
                else
                    w.idleOrders.emplace_back(it->second.index, a[1] == "anim_idle_8" ? 8 : 2);
            }
            return true;
        }
        if (c.op == "ssnhp" || c.op == "ssnturn") {
            auto it = subjects.find(*x);
            auto amount = value(a[1], e);
            if (!amount || it == subjects.end() || it->second.vehicle || !e.life.active(*x))
                return false;
            bool health = c.op == "ssnhp";
            // BH11 raises and lowers the escort's HP. BH02 gives the ship
            // crew 10000 HP. No retail example assigns zero to kill a unit.
            if (health ? (*amount <= 0 || *amount > 10000) : (*amount < 0 || *amount > 360))
                return false;
            if (e.life.alive(*x))
                (health ? w.healthOrders : w.turnOrders).emplace_back(it->second.index, *amount);
            return true;
        }
        if (c.op == "ssncspd" || c.op == "ssnpspd") {
            auto speed = value(a[1], e);
            auto it = subjects.find(*x);
            if (!speed || *speed < 0 || it == subjects.end() || it->second.carrier >= 0 ||
                !e.life.active(*x) || (!it->second.vehicle && *speed > 25))
                return false;
            EventRuntime::Command order{it->second.index, *x, it->second.vehicle};
            if (c.op == "ssncspd")
                order.combat = *speed;
            else
                order.patrol = *speed;
            w.movementOrders.push_back(order);
            return true;
        }
        if (c.op == "targetfx") {
            if (!*x)
                return false;
            e.particleRequests.push_back(*x);
            return true;
        }
        if (c.op == "removessn")
            return e.life.apply({0, 22, 0, *x, -1, -1, -1, 0});
        if (c.op == "ssnguard") {
            auto on = value(a[1], e);
            return on && e.life.apply({0, 21, 2, *x, *on, -1, -1, 0});
        }
        auto channel = colors.find(c.op);
        if (channel != colors.end()) {
            auto y = value(a[1], e), z = value(a[2], e);
            if (!y || !z || *x > 255 || *y < 0 || *y > 255 || *z < 0 || *z > 255)
                return false;
            Color target{double(*x), double(*y), double(*z)};
            auto &current = w.weather.*channel->second;
            fades.erase(std::remove_if(fades.begin(), fades.end(),
                                       [&](const Fade &f) { return f.channel == channel->second; }),
                        fades.end());
            if (duration && current[0] >= 0)
                fades.push_back({channel->second, current, target, clock, double(duration)});
            else
                current = target;
        } else if (c.op == "colorfade" && *x <= 3600)
            duration = *x;
        else if (c.op == "sunfade" && *x <= 100) {
            auto seconds = value(a[1], e);
            if (!seconds || *seconds < 0 || *seconds > 3600)
                return false;
            w.weather.sunIntensity = *x;
            w.weather.sunFadeSeconds = *seconds;
        } else if (c.op == "fogtype" && *x <= 3)
            w.weather.fogType = *x;
        else if (c.op == "fogdist" && *x <= 65535)
            w.weather.fogDistance = *x;
        else if (c.op == "skyheight" && *x <= 65535)
            w.weather.skyHeight = *x;
        else
            return false;
        return true;
    }

    void run(size_t index, WacRuntime &w, const Player &p, EventRuntime &events,
             const std::vector<Object> *positions) {
        auto &b = blocks[index];
        if (b.disabled)
            return;
        // The included retail WAC reference specifies left-to-right evaluation.
        bool yes = true;
        for (const auto &c : b.condition) {
            auto result = test(c, index, p, events, positions, w.killPlayer);
            if (!result)
                return;
            const bool term = *result != c.invert;
            if (c.join == "or")
                yes |= term;
            else if (c.join == "xor")
                yes ^= term;
            else
                yes &= term;
        }
        auto &branch = yes ? b.yes : b.no;
        if (branch.empty()) {
            // Retail scripts use empty IFs as chain timing markers.
            if (yes)
                b.previous = clock;
            return;
        }
        // Keep commands in source order. A bad argument rolls back the
        // selected branch, including its child blocks and pending fades.
        bool direct =
            std::any_of(branch.begin(), branch.end(), [](const Statement &s) { return !s.child; });
        if (direct) {
            auto variables = events.variables;
            auto particles = events.particleRequests.size();
            std::optional<Lifecycle> life;
            if (b.changesUnits)
                life = events.life;
            auto savedScatter = scatter;
            auto strikes = w.strikes.size();
            auto savedRandom = rng;
            auto savedDraw = rnd;
            auto weather = w.weather;
            auto active = fades;
            auto previous = w.message, last = w.last;
            auto count = w.audio.size(), fired = w.fired;
            int belt = w.seatbelt, fade = duration;
            double busy = busyUntil, quake = quakeUntil;
            bool killed = w.killPlayer;
            size_t orders = w.movementOrders.size();
            size_t idles = w.idleOrders.size(), releases = w.releaseOrders.size();
            size_t health = w.healthOrders.size(), turns = w.turnOrders.size();
            std::vector<std::pair<size_t, double>> saved;
            if (std::any_of(branch.begin(), branch.end(),
                            [](const Statement &s) { return s.child != 0; }))
                for (size_t i = index + 1; i < blocks.size(); ++i)
                    saved.emplace_back(i, blocks[i].previous);
            for (const auto &s : branch) {
                if (s.child)
                    run(s.child, w, p, events, positions);
                else if (command(s.action, w, events, p, positions))
                    w.last = s.action.op;
                else {
                    events.variables = std::move(variables);
                    events.particleRequests.resize(particles);
                    if (life)
                        events.life = std::move(*life);
                    scatter = savedScatter;
                    w.strikes.resize(strikes);
                    rng = savedRandom;
                    rnd = savedDraw;
                    w.weather = weather;
                    fades = std::move(active);
                    w.message = std::move(previous);
                    w.last = std::move(last);
                    w.seatbelt = belt;
                    duration = fade;
                    busyUntil = busy;
                    quakeUntil = quake;
                    w.killPlayer = killed;
                    w.movementOrders.resize(orders);
                    w.healthOrders.resize(health);
                    w.turnOrders.resize(turns);
                    w.idleOrders.resize(idles);
                    w.releaseOrders.resize(releases);
                    w.audio.resize(count);
                    w.fired = fired;
                    for (auto [i, t] : saved)
                        blocks[i].previous = t;
                    return;
                }
            }
            ++w.fired;
        } else {
            for (const auto &s : branch)
                run(s.child, w, p, events, positions);
        }
        if (yes)
            b.previous = clock;
    }
};

WacRuntime::WacRuntime(const Mission &mission, const std::filesystem::path &root)
    : code(std::make_unique<Program>()) {
    if (!code->compile(mission)) {
        code->blocks.resize(1);
        code->blocks.front().disabled = true;
    }
    code->voices(root);
    unsupported = std::count_if(code->blocks.begin(), code->blocks.end(),
                                [](const Block &b) { return b.disabled; });
}
std::vector<WacRuntime::Diagnostic> WacRuntime::diagnose(const Mission &mission) {
    std::vector<Diagnostic> issues;
    Program probe;
    probe.compile(mission, &issues);
    return issues;
}

size_t WacRuntime::blockCount() const { return code->blocks.size(); }

// Check every branch before enabling BMS outcomes. Reuse command validation on an isolated state,
// including marker uniqueness and finite coordinates. Never infer that a
// parsed script with dynamic orders is safe from its disabled count alone.
bool WacRuntime::validatedEffects(const Mission &mission, const EventRuntime &initial) {
    WacRuntime probe(mission);
    if (probe.unsupported)
        return false;
    EventRuntime scratch(initial);
    Player player(mission.start);
    const auto &blocks = probe.code->blocks;
    auto area = [&](const Call &c) {
        auto it = probe.code->areas.find(number(c.args[0]).value_or(-1));
        return it != probe.code->areas.end() && validArea(it->second);
    };
    // Last Stand starts with a four-block fog ramp. The two local variables
    // have no other writers. The area latch enables increments from 35 to
    // 151, then LINK to the entry block closes the latch in that same tick.
    // Match the complete control flow, never accept arbitrary fogdist(Vn).
    auto fogRamp = [&] {
        if (blocks.size() < 5 || blocks[0].yes.size() < 4)
            return false;
        for (size_t i = 1; i <= 4; ++i)
            if (blocks[0].yes[i - 1].child != i || !blocks[i].no.empty())
                return false;
        auto match = [](const Block &b, std::vector<Words> tests, std::vector<Words> commands) {
            if (b.condition.size() != tests.size() || b.yes.size() != commands.size())
                return false;
            auto same = [](const Call &c, const Words &fields) {
                return !c.invert && c.op == fields.front() &&
                       std::equal(c.args.begin(), c.args.end(), fields.begin() + 1, fields.end());
            };
            for (size_t i = 0; i < tests.size(); ++i)
                if (b.condition[i].join != (i ? "and" : "if") || !same(b.condition[i], tests[i]))
                    return false;
            for (size_t i = 0; i < commands.size(); ++i)
                if (b.yes[i].child || !same(b.yes[i].action, commands[i]))
                    return false;
            return true;
        };
        for (const auto &event : mission.events)
            for (const auto &a : event.actions)
                if (a[1] == 5 && (a[3] == 50 || a[3] == 51))
                    return false;
        return match(blocks[1], {{"never"}}, {{"set", "v50", "35"}}) &&
               match(blocks[2], {{"area", "50"}, {"never"}}, {{"set", "v51", "1"}}) &&
               area(blocks[2].condition[0]) &&
               match(blocks[3], {{"eq", "v51", "1"}}, {{"fogdist", "v50"}, {"add", "v50", "2"}}) &&
               match(blocks[4], {{"ge", "v50", "150"}, {"link", "-2", "0"}, {"eq", "v51", "1"}},
                     {{"set", "v51", "2"}});
    };
    // A speaker can come from an unconditional startup assignment. Index all
    // writers first so even a later or conditional reassignment disqualifies it.
    const bool current = mission.profile == SimulationProfile::Current;
    std::map<int, int> speakers, writers;
    std::set<int> readers;
    if (current) {
        for (size_t i = 0; i < mission.events.size(); ++i) {
            const auto &e = mission.events[i];
            for (const auto &a : e.actions) {
                if (a[1] != 5)
                    continue;
                ++writers[a[3]];
                if (initial.implemented[i] && e.triggers.empty() && !e.flags && !e.interval &&
                    !e.delay && a == Record{0, 5, 1, a[3], a[4], -1, -1, 0})
                    speakers[a[3]] = a[4];
            }
            for (const auto &t : e.triggers)
                if (initial.implemented[i] && t == Record{0, 4, 1, t[3], 1, -1, -1, 0})
                    readers.insert(t[3]);
        }
        for (const auto &b : blocks)
            for (const auto *branch : {&b.yes, &b.no})
                for (const auto &s : *branch) {
                    const auto &c = s.action;
                    if (c.op == "set" || c.op == "inc" || c.op == "add")
                        if (auto v = variable(c.args[0]))
                            ++writers[*v];
                }
    }
    bool ramp = fogRamp();
    for (size_t i = 0; i < blocks.size(); ++i) {
        if (ramp && i >= 1 && i <= 4)
            continue;
        const auto &b = blocks[i];
        // The garage music cue in BH04 watches an absent soldier. The
        // interpreter returns before either branch on an unknown SSN.
        // Only isolate this single music write, never a gameplay order.
        if (current && b.condition.size() == 2 && b.condition[0].op == "never" &&
            !b.condition[0].invert && b.condition[1].op == "ssndead" &&
            !b.condition[1].invert && b.condition[1].join == "and" &&
            b.no.empty() && b.yes.size() == 1 && !b.yes[0].child &&
            b.yes[0].action.op == "set" && b.yes[0].action.args == Words{"m11", "1"}) {
            int id = number(b.condition[1].args[0]).value_or(-1);
            if (id > 0 && id < 10000 &&
                std::none_of(mission.objects.begin(), mission.objects.end(),
                             [&](const Object &o) { return o.id == id; }))
                continue;
        }
        for (const auto &c : b.condition) {
            if (c.op == "area") {
                if (area(c))
                    continue;
                // BH18 tests an absent area 85. A positive AREA AND NEVER
                // with no ELSE cannot dispatch. Still validate its strike.
                if (!c.invert && &c == &b.condition.front() && b.condition.size() == 2 &&
                    b.condition[1].join == "and" && b.condition[1].op == "never" &&
                    !b.condition[1].invert && b.no.empty() &&
                    std::none_of(mission.areas.begin(), mission.areas.end(), [&](const auto &a) {
                        return a[0] == number(c.args[0]).value_or(-1);
                    }))
                    continue;
            }
            if (mission.profile == SimulationProfile::Current && c.op == "meride") {
                int id = number(c.args[0]).value_or(-1);
                auto subject = probe.code->subjects.find(id);
                if (id <= 0 || !initial.life.active(id) || subject == probe.code->subjects.end() ||
                    !subject->second.vehicle)
                    return false;
                continue;
            }
            if (current && (c.op == "elapse" || c.op == "random") &&
                number(c.args[0]).value_or(0) > 0)
                continue;
            if (current && c.op == "area3d" && area(c) &&
                probe.code->areas.at(*number(c.args[0]))[7] == 2)
                continue;
            if (c.op == "waveready" || (c.op == "previous" && b.predecessor))
                continue;
            if (c.op == "event") {
                auto event = number(c.args[0]);
                if (!event || *event < 0 || size_t(*event) >= initial.implemented.size() ||
                    !initial.implemented[*event])
                    return false;
                continue;
            }
            if (c.op == "ssnalive") {
                auto id = number(c.args[0]);
                if (!id || (*id != 10000 && !initial.life.active(*id)))
                    return false;
                continue;
            }
            if (c.op == "never" || c.op == "past" || (c.op == "chain" && b.predecessor))
                continue;
            // The Radio Aidid flyby watches a moving helicopter. Check
            // the actor and rectangle now, then use live positions at runtime.
            if (!mission.slotRules() && (c.op == "ssnarea" || c.op == "ssnarea3d")) {
                auto id = number(c.args[0]);
                auto region = number(c.args[1]);
                if (!id || !region || !initial.life.known(*id) || !probe.code->subjects.count(*id))
                    return false;
                auto it = probe.code->areas.find(*region);
                if (it == probe.code->areas.end() || !validArea(it->second) ||
                    (it->second[7] == 2) != (c.op == "ssnarea3d"))
                    return false;
                continue;
            }
            if (!mission.slotRules() && c.op == "eq" && c.args[0] == "gameover" &&
                (c.args[1] == "0" || c.args[1] == "1"))
                continue;
            if (c.op != "eq" || !variable(c.args[0]) || !number(c.args[1]))
                return false;
        }
        for (const auto *branch : {&b.yes, &b.no})
            for (const auto &s : *branch) {
                if (s.child)
                    continue;
                const auto &c = s.action;
                // Verify speaker IDs, file names and hearing distances.
                // Nearest-speaker requests still require a live scene.
                if (c.op == "ssnradio" || c.op == "ssnwave") {
                    auto id = number(c.args[0]);
                    if (!id && current && c.op == "ssnwave") {
                        auto v = variable(c.args[0]);
                        if (!v || writers[*v] != 1 || !speakers.count(*v))
                            return false;
                        id = speakers.at(*v);
                        scratch.variables[*v] = *id;
                    }
                    if (!id || (*id != 10000 && !initial.life.active(*id)) ||
                        (c.op == "ssnwave" && !number(c.args[2])) ||
                        !probe.code->command(c, probe, scratch, player, nullptr))
                        return false;
                    continue;
                }
                // BH17 signals the rescue escort after the last reply finishes.
                if (current && c.op == "set" && c.args[1] == "1" && branch == &b.yes &&
                    b.yes.size() == 1 && b.no.empty() && b.predecessor &&
                    b.condition.size() == 2 && b.condition[0].op == "previous" &&
                    !b.condition[0].invert && b.condition[1].op == "waveready" &&
                    !b.condition[1].invert && b.condition[1].join == "and") {
                    const auto &reply = blocks[b.predecessor];
                    auto v = variable(c.args[0]);
                    if (!v || writers[*v] != 1 || !readers.count(*v) || !reply.no.empty() ||
                        reply.yes.size() != 1 || reply.yes.front().action.op != "ssnwave" ||
                        !probe.code->command(c, probe, scratch, player, nullptr))
                        return false;
                    continue;
                }
                if (current && c.op == "ss2ssn") {
                    int id = number(c.args[1]).value_or(-1);
                    if ((id != 10000 && (!initial.life.active(id) || !probe.code->subjects.count(id))) ||
                        !probe.code->command(c, probe, scratch, player, nullptr))
                        return false;
                    continue;
                }
                // The escort health orders use constant SSNs and values.
                // Run the same range and actor checks as the live command.
                if (current && c.op == "ssnhp" && number(c.args[0]) && number(c.args[1])) {
                    if (!probe.code->command(c, probe, scratch, player, nullptr))
                        return false;
                    continue;
                }
                // BH01 uses a BMS flag and a carrier check for both the
                // jeep reminder and the penalty for leaving the helicopter.
                if (current && branch == &b.yes && b.condition.size() == 2 &&
                    b.no.empty() && b.yes.size() == 1 && b.condition[0].op == "eq" &&
                    !b.condition[0].invert && b.condition[0].args[1] == "1" &&
                    b.condition[1].op == "meride" && b.condition[1].join == "and") {
                    auto gate = variable(b.condition[0].args[0]);
                    bool lost = b.condition[1].invert && c.op == "killssn" && c.args[0] == "10000";
                    bool signal = !b.condition[1].invert && c.op == "set" && c.args[1] == "1" &&
                                  readers.count(variable(c.args[0]).value_or(-1));
                    if (!gate || !writers.count(*gate) || (!lost && !signal) ||
                        !probe.code->command(c, probe, scratch, player, nullptr))
                        return false;
                    continue;
                }
                // Ride flags are literal writes, visible to the next BMS
                // step. Only accept variables tested by a compiled rule.
                if (current && c.op == "set" && b.condition.size() == 1) {
                    const auto &test = b.condition.front();
                    auto v = variable(c.args[0]);
                    bool ride = test.op == "meride" && b.no.empty() && b.yes.size() == 1 &&
                                v && readers.count(*v) && (c.args[1] == "0" || c.args[1] == "1");
                    bool belt = test.op == "eq" && !test.invert && test.args[1] == "1" &&
                                variable(test.args[0]) && writers.count(*variable(test.args[0])) &&
                                b.yes.size() == 1 && b.no.size() == 1 &&
                                b.yes.front().action.op == "set" && b.no.front().action.op == "set" &&
                                b.yes.front().action.args == Words{"seatbelt", "1"} &&
                                b.no.front().action.args == Words{"seatbelt", "0"};
                    if (ride || belt) {
                        if (!probe.code->command(c, probe, scratch, player, nullptr))
                            return false;
                        continue;
                    }
                }
                // TS04 locks the player aboard and releases the belt
                // within the landing area. Require literal switches.
                if (mission.profile == SimulationProfile::Current && c.op == "set" &&
                    c.args[0] == "seatbelt" && (c.args[1] == "0" || c.args[1] == "1") &&
                    branch == &b.yes && b.condition.size() == 1 && !b.condition[0].invert &&
                    (b.condition[0].op == "meride" || b.condition[0].op == "area")) {
                    if (!probe.code->command(c, probe, scratch, player, nullptr))
                        return false;
                    continue;
                }
                // The boundary warning in TS01 consumes its own variable.
                // Do not infer that other assignments are harmless.
                if (c.op == "text" ||
                    (c.op == "set" && branch == &b.yes && b.condition.size() == 1 &&
                     !b.condition.front().invert && b.condition.front().op == "eq" &&
                     b.condition.front().args == Words{c.args[0], "1"} && variable(c.args[0]) &&
                     c.args[1] == "0")) {
                    if (!probe.code->command(c, probe, scratch, player, nullptr))
                        return false;
                    continue;
                }
                bool targeted = c.op == "ammo2tgt" || c.op == "ammoarea" || c.op == "sound2tgt";
                // Sound requests retain the target number. BH04 has two
                // emitters numbered 20. Artillery still needs one position.
                if (c.op == "sound2tgt" &&
                    !(current ? probe.code->portals.count(number(c.args[1]).value_or(-1))
                              : probe.code->targets.count(number(c.args[1]).value_or(-1))))
                    return false;
                if (!targeted && !colors.count(c.op) && c.op != "colorfade" && c.op != "sunfade" &&
                    c.op != "fogtype" && c.op != "fogdist" && c.op != "skyheight")
                    return false;
                for (size_t i = targeted ? 1 : 0; i < c.args.size(); ++i)
                    if (!number(c.args[i]))
                        return false;
                if (!probe.code->command(c, probe, scratch, player, nullptr))
                    return false;
            }
    }
    return true;
}

WacRuntime::~WacRuntime() = default;
WacRuntime::WacRuntime(WacRuntime &&) noexcept = default;
WacRuntime &WacRuntime::operator=(WacRuntime &&) noexcept = default;

void WacRuntime::passengerExit(int ssn) {
    auto it = code->subjects.find(ssn);
    if (it != code->subjects.end() && !it->second.vehicle)
        it->second.carrier = -1;
}

void WacRuntime::reserveVoice(double until) {
    if (code && std::isfinite(until))
        code->busyUntil = std::max(code->busyUntil, until);
}

void WacRuntime::step(double dt, const Player &p, EventRuntime &events,
                      const std::vector<Object> *positions) {
    audio.clear();
    movementOrders.clear();
    healthOrders.clear();
    turnOrders.clear();
    idleOrders.clear();
    releaseOrders.clear();
    strikes.clear();
    killPlayer = false;
    if (!code || !std::isfinite(dt) || dt < 0 || dt > 3600 || !std::isfinite(p.x) ||
        !std::isfinite(p.y))
        return;
    // Use whole mission seconds for conditions and integrate colour ramps
    // every render frame. WAC state is independent of monitor refresh rate.
    double end = code->clock + dt;
    while (double(code->nextTick) <= end + 1e-9) {
        code->clock = double(code->nextTick++);
        code->interpolate(weather, code->clock);
        code->run(0, *this, p, events, positions);
    }
    code->clock = end;
    quakeSeconds = std::max(0., code->quakeUntil - end);
    code->interpolate(weather, end);
}
} // namespace bhd
