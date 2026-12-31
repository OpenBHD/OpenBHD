// Offline authoring checks. Never step the simulation or resolve installed assets.
#include "../event_dialogue.hpp"
#include "../wac.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
namespace {
using namespace bhd;
namespace fs = std::filesystem;

Bytes readFile(const fs::path &path, size_t limit) {
    if (!fs::is_regular_file(path))
        throw std::runtime_error("Expected a regular file");
    auto size = fs::file_size(path);
    if (size > limit)
        throw std::runtime_error("File exceeds inspection limit of " + std::to_string(limit) +
                                 " bytes");
    std::ifstream in(path, std::ios::binary);
    Bytes bytes(size);
    if (!in || (size && !in.read(reinterpret_cast<char *>(bytes.data()), size)))
        throw std::runtime_error("Unable to read file");
    return bytes;
}

// Recover byte locations after the engine has validated the event table.
size_t eventTable(const Bytes &b, const Mission &m) {
    auto word = [&](size_t i) { return b.at(i) + (unsigned(b.at(i + 1)) << 8); };
    size_t end = 616 + word(578) + word(582) + 176 * m.objects.size();
    return end + 20096 + 32 * m.areas.size() + 12;
}

std::string reason(const Mission &m, const EventRuntime &runtime, size_t index) {
    const Event &e = m.events[index];
    if (e.delay < 0 || e.interval < 0 || e.flags < 0 || e.flags > 2 ||
        (e.flags == 1 && !e.interval) || (e.flags == 2 && (e.interval || !e.triggers.empty())))
        return "invalid schedule, check flags, delay and repeat interval";
    for (const auto &t : e.triggers) {
        if (t[1] == 3 && !((t[0] == 1) && t[3] == int(index) && !e.flags)) {
            if (t[3] < 0 || size_t(t[3]) >= m.events.size())
                return "missing event " + std::to_string(t[3]);
            if (!runtime.implemented[t[3]])
                return "disabled prerequisite event " + std::to_string(t[3]);
        }
        if ((t[1] == 1 || t[1] == 2) && t[2] == 10 &&
            std::none_of(m.areas.begin(), m.areas.end(),
                         [&](const auto &a) { return a[0] == t[4]; }))
            return "missing area " + std::to_string(t[4]);
    }
    for (auto &a : e.actions)
        if (a[1] == 7 && a[2] == 0 && a[3] != 0 && !validDialogue(m, a[3]))
            return "dialogue " + std::to_string(a[3]) + " unavailable for " + m.code;
    if (std::any_of(e.actions.begin(), e.actions.end(),
                    [](const auto &a) { return a[1] == 8 || a[1] == 9; }))
        return "outcome unavailable, check disabled events and WAC preflight";
    return "rule unavailable, inspect operands and object references";
}

void reportEvents(const Bytes &bytes, const Mission &m, const EventRuntime &runtime) {
    size_t table = eventTable(bytes, m);
    size_t trigger = table + 24 * m.events.size(), action = trigger;
    for (auto &e : m.events)
        action += 32 * e.triggers.size();
    for (size_t i = 0; i < m.events.size(); ++i) {
        const auto &e = m.events[i];
        bool disabled = !runtime.implemented[i] && (!e.actions.empty() || !e.triggers.empty());
        if (disabled)
            std::cout << "BMS event " << i << " at byte " << table + 24 * i << ": "
                      << reason(m, runtime, i) << "\n";
        auto rows = [&](const char *label, const std::vector<Record> &records, size_t &pos) {
            for (auto &row : records) {
                if (disabled) {
                    std::cout << "  " << label << " at byte " << pos << ":";
                    for (auto v : row)
                        std::cout << ' ' << v;
                    std::cout << "\n";
                }
                pos += 32;
            }
        };
        rows("trigger", e.triggers, trigger);
        rows("action", e.actions, action);
    }
}

// Remove comments only outside quoted arguments. Ask the actual WAC compiler
// about each logical statement so new commands need no second opcode list.
std::string clean(std::string line) {
    bool quoted = false;
    size_t first = line.find_first_not_of(" \t\r");
    if (first == std::string::npos || line[first] == '/')
        return {};
    line.erase(0, first);
    for (size_t i = 0; i < line.size(); ++i) {
        if (line[i] == '"')
            quoted = !quoted;
        if (quoted)
            continue;
        if (line[i] == ';' || line.compare(i, 2, "//") == 0) {
            line.resize(i);
            break;
        }
        if (line[i] >= 'A' && line[i] <= 'Z')
            line[i] += 'a' - 'A';
    }
    line.erase(line.find_last_not_of(" \t\r") + 1);
    return line;
}
void reportScript(const Mission &m) {
    std::istringstream input(m.script);
    std::string raw, statement;
    size_t n = 0, start = 0;
    struct Frame {
        size_t line;
        bool alternate = false;
    };
    std::vector<Frame> stack;
    auto report = [](size_t line, const std::string &msg) {
        std::cout << "WAC line " << line << ": " << msg << "\n";
    };
    while (std::getline(input, raw)) {
        ++n;
        if (raw.size() > 4096 || raw.find(char(0)) != std::string::npos) {
            report(n, "line exceeds 4096 bytes or contains a NUL byte");
            return;
        }
        auto part = clean(raw);
        if (part.empty())
            continue;
        if (statement.empty())
            start = n;
        else
            statement += ' ';
        statement += part;
        auto first = statement.substr(0, statement.find_first_of(" \t\r"));
        if (first == "endif") {
            if (stack.empty() || statement != "endif")
                report(start, "unexpected endif or trailing text");
            else
                stack.pop_back();
            statement.clear();
            continue;
        }
        if (first == "else") {
            if (stack.empty() || stack.back().alternate) {
                report(start, "unmatched or repeated else");
                return;
            }
            stack.back().alternate = true;
            statement = clean(statement.substr(4));
            if (statement.empty())
                continue;
            first = statement.substr(0, statement.find_first_of(" \t\r"));
            if (first != "if") {
                report(start, "expected if after else");
                return;
            }
        }
        Mission probe;
        if (first == "if") {
            auto last = statement.substr(statement.find_last_of(" \t\r") + 1);
            if (last == "and" || last == "or" || last == "xor")
                continue;
            if (stack.size() >= 31) {
                report(start, "nesting exceeds 31 conditions");
                return;
            }
            stack.push_back({start});
            probe.script = statement + "\nendif";
        } else
            probe.script = statement;
        if (WacRuntime(probe).unsupported) {
            if (first == "if")
                report(start, "invalid or unsupported condition, check predicates and final then");
            else {
                auto op = first.substr(0, first.find('('));
                for (char &c : op)
                    if (c < ' ' || c > '~')
                        c = '?';
                report(start, "unknown command or invalid arguments for " + op.substr(0, 40));
            }
        }
        statement.clear();
    }
    if (!statement.empty())
        report(start, "incomplete continued condition");
    for (auto &frame : stack)
        report(frame.line, "missing endif");
}
} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t **argv) {
#else
int main(int argc, char **argv) {
#endif
    int index = 1;
    std::string code = "USER";
    bool coop = argc > 1 && fs::path(argv[1]) == "--coop";
    bool playtest = argc > 1 && fs::path(argv[1]) == "--playtest";
    if (argc >= 3 && (playtest || coop || fs::path(argv[1]) == "--base")) {
        auto arg = fs::path(argv[2]).u8string();
        if (arg.size() != 4 || (arg.substr(0, 2) != "BH" && arg.substr(0, 2) != "TS") ||
            arg.find_first_not_of("0123456789", 2) != std::string::npos) {
            std::cerr << "Expected a base mission ID such as BH01 or TS02\n";
            return 2;
        }
        code = arg;
        index = 3;
    }
    if (argc <= index || argc > index + 2) {
        std::cerr << "Usage: mission_check [--base ID | --coop ID | --playtest ID] MAP.bms [SCRIPT.wac]\n";
        return 2;
    }
    fs::path current = argv[index];
    try {
        auto data = readFile(current, 16 * 1024 * 1024);
        auto m = parse(data, code, playtest ? MapMode::Playtest : coop ? MapMode::Coop : MapMode::Campaign);
        if (argc == index + 2) {
            current = argv[index + 1];
            auto script = readFile(current, 1024 * 1024);
            m.script.assign(script.begin(), script.end());
        }
        EventRuntime runtime(m);
        WacRuntime wac(m);
        bool valid = WacRuntime::validatedEffects(m, runtime);
        std::cout << "Objects " << m.objects.size() << ", disabled BMS events "
                  << runtime.unsupported << ", disabled WAC blocks " << wac.unsupported
                  << ", WAC outcome preflight " << (valid ? "passed" : "unconfirmed") << "\n";
        if (runtime.unsupported)
            reportEvents(data, m, runtime);
        if (wac.unsupported)
            reportScript(m);
        if (!valid && !wac.unsupported)
            std::cout << "BMS outcomes may be withheld. Dynamic WAC commands can also prevent "
                         "static verification.\n";
        return runtime.unsupported || wac.unsupported ? 1 : 0;
    } catch (const std::exception &e) {
        std::cerr << current << ": " << e.what() << "\n";
        return 2;
    }
}
