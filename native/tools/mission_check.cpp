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

size_t reportCampaignEvents(const Mission &m) {
    using D = EventRuntime::Diagnostic;
    std::vector<D> report;
    EventRuntime runtime(m, &report);
    size_t count = 0;
    for (size_t i = 0; i < report.size(); ++i) {
        auto [kind, index] = report[i];
        if (kind == D::Accepted)
            continue;
        ++count;
        const auto &event = m.events[i];
        std::cout << m.code << " BMS event " << i << ": ";
        if (kind == D::Trigger || kind == D::Action) {
            bool trigger = kind == D::Trigger;
            std::cout << (trigger ? "trigger " : "action ") << index;
            for (auto word : (trigger ? event.triggers : event.actions).at(index))
                std::cout << ' ' << word;
        } else if (kind == D::Schedule) {
            std::cout << "schedule flags " << event.flags << " interval " << event.interval
                      << " delay " << event.delay;
        } else if (kind == D::Dependency) {
            std::cout << "dependency";
            for (const auto &t : event.triggers)
                if (t[1] == 3 && !runtime.implemented.at(t[3]) &&
                    report.at(t[3]).kind != D::Outcome &&
                    !(t[0] == 1 && t[3] == int(i) && !event.flags))
                    std::cout << ' ' << t[3];
        } else {
            std::cout << "outcome guard";
        }
        std::cout << "\n";
    }
    if (count != runtime.unsupported)
        throw std::logic_error("Event diagnostic count mismatch");
    return count;
}

void reportScript(const Mission &m, const std::string &code) {
    for (const auto &issue : WacRuntime::diagnose(m)) {
        std::cout << code << " WAC line " << issue.line << " block " << issue.block
                  << ": " << issue.reason;
        if (!issue.operation.empty())
            std::cout << " (" << issue.operation << ")";
        std::cout << "\n";
    }
}
} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t **argv) {
#else
int main(int argc, char **argv) {
#endif
    bool campaignEvents = argc == 3 && fs::path(argv[1]) == "--campaign-bms";
    if (campaignEvents || (argc == 3 && fs::path(argv[1]) == "--campaign-wac")) {
        try {
            fs::path root = argv[2];
            auto codes = catalog(root);
            if (codes.empty())
                throw std::runtime_error("No campaign missions found");
            size_t total = 0, skipped = 0;
            for (const auto &id : codes) {
                auto mission = load(root, id);
                if (campaignEvents) {
                    total += mission.events.size();
                    skipped += reportCampaignEvents(mission);
                    continue;
                }
                WacRuntime wac(mission);
                total += wac.blockCount();
                skipped += wac.unsupported;
                if (wac.unsupported)
                    reportScript(mission, id);
            }
            std::cout << codes.size() << " maps, " << skipped
                      << (campaignEvents ? " disabled BMS events of " : " disabled WAC blocks of ")
                      << total << "\n";
            return skipped ? 1 : 0;
        } catch (const std::exception &e) {
            std::cerr << e.what() << "\n";
            return 2;
        }
    }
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
        std::cerr << "Usage: mission_check [--base ID | --coop ID | --playtest ID] MAP.bms [SCRIPT.wac]\n"
                     "       mission_check --campaign-bms|--campaign-wac GAME_FOLDER\n";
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
            reportScript(m, code);
        if (!valid && !wac.unsupported)
            std::cout << "BMS outcomes may be withheld. Dynamic WAC commands can also prevent "
                         "static verification.\n";
        return runtime.unsupported || wac.unsupported ? 1 : 0;
    } catch (const std::exception &e) {
        std::cerr << current << ": " << e.what() << "\n";
        return 2;
    }
}
