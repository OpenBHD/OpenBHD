#include "sandbox.hpp"
#include "terrain.hpp"
#include "playtest.hpp"
#include "retail_save.hpp"
#include <iostream>
#include <memory>
#ifdef BHD_SDL3
#include "coop.hpp"
#endif
#ifdef _WIN32
#include "coop.hpp"
#include <windows.h>
#include <commdlg.h>
#endif
#include "cinematics.hpp"
#if defined(BHD_SDL3) || defined(_WIN32)
#include "crash.hpp"
#endif

namespace {
using namespace bhd;
namespace fs = std::filesystem;
void inspect(const fs::path &root, const fs::path &path) {
    auto saved = readRetailSave(path);
    auto map = load(root, saved.code);
    checkRetailActions(saved, map);
    std::cout << saved.code << "   tick " << saved.ticks << "   position " << saved.x << ' '
              << saved.y << ' ' << saved.z << "   heading " << saved.heading;
    if (saved.magazine && saved.reserve)
        std::cout << "   magazine " << *saved.magazine << "   reserve " << *saved.reserve;
    std::cout << "   " << saved.actions << " matching mission actions" << std::endl;
}
void verify(const fs::path &root, const std::string &code, bool coop) {
    auto m = coop ? loadCoop(root / "CampaignCoop" / "LAN", code) : load(root, code);
    auto terrain = loadTerrain(root, m);
    if (!terrain.hasHeight || !terrain.hasColor)
        throw std::runtime_error("Incomplete terrain for " + code);
    uint64_t hash = 14695981039346656037ull;
    auto mix = [&](uint8_t b) { hash = (hash ^ b) * 1099511628211ull; };
    size_t nt = 0, na = 0;
    for (const auto &e : m.events) {
        nt += e.triggers.size();
        na += e.actions.size();
        for (auto table : {&e.triggers, &e.actions})
            for (auto &row : *table)
                for (uint32_t n : row)
                    for (int i = 0; i < 32; i += 8)
                        mix(uint8_t(n >> i));
    }
    for (auto b : m.script)
        mix(b);
    auto print = [&](const Object &s) {
        std::cout << code << '\t' << m.objects.size() << '\t' << m.events.size() << '\t' << nt << '\t' << na
                  << '\t' << int32_t(s.x * 65536) << '\t' << int32_t(s.y * 65536) << '\t'
                  << int32_t(s.z * 65536) << '\t' << hash << '\t' << terrain.height(s.x, s.y) << std::endl;
    };
    if (coop) {
        for (const auto &o : m.objects)
            if (o.type == 6001)
                print(o);
    } else
        print(m.start);
}
} // namespace
#ifdef _WIN32
int wmain(int argc, wchar_t **argv) {
#else
int main(int argc, char **argv) {
#endif
#if defined(BHD_SDL3) || defined(_WIN32)
    crash::start();
#ifdef _WIN32
    if (argc < 2 || fs::path(argv[1]).wstring().find(L"--verify") != 0)
        crash::prompt();
#else
    if (argc == 2 && !std::strcmp(argv[1], "--crash-report")) return crash::review();
#endif
#endif
    bool coop = argc > 1 && fs::path(argv[1]) == "--verify-coop";
    bool retail = argc > 1 && fs::path(argv[1]) == "--inspect-save";
    bool playtest = argc > 1 && fs::path(argv[1]) == "--playtest";
    bool check = retail || coop || (argc > 1 && fs::path(argv[1]) == "--verify");
    try {
#ifdef __linux__
        obhd::harden(obhd::Role::Client);
#endif
#if defined(_WIN32) || defined(BHD_SDL3)
        if (argc > 1 && (fs::path(argv[1]) == "--host" || fs::path(argv[1]) == "--join")) {
            if (argc < 4)
                throw std::runtime_error("Use --host GAME CODE PLAYERS or --join GAME IPv4");
            auto root = fs::absolute(argv[2]);
            std::vector<fs::path> args(argv + 3, argv + argc);
            coop::Match lan(root, fs::path(argv[1]) == "--host", args);
            return view(root, {lan.map.code}, 0, false, nullptr, &lan);
        }
#endif
        if (playtest) {
            check = argc > 2 && fs::path(argv[2]) == "--validate";
            std::vector<fs::path> args;
            for (int i = 3; i < argc; ++i) {
                args.emplace_back(argv[i]);
                check |= args.back() == "--validate";
            }
            auto test = Playtest::options(args);
            auto root = fs::absolute(argv[2]);
            auto codes = catalog(root);
            if (std::find(codes.begin(), codes.end(), test.base) == codes.end())
                throw std::runtime_error("Base mission is not installed");
            if (!test.validate) {
#if defined(_WIN32) || defined(BHD_SDL3)
                return view(root, {test.base}, 0, test.enhanced, &test);
#else
                throw std::runtime_error("Interactive playtesting requires the Windows client");
#endif
            }
            auto map = test.load();
            cine::Film::load(test.bms, map.events.size());
            auto terrain = loadTerrain(root, map);
            if (!terrain.hasHeight || !terrain.hasColor)
                throw std::runtime_error("Incomplete playtest terrain");
#if defined(_WIN32) || defined(BHD_SDL3)
            Session session;
            session.begin(root, map, terrain, test.enhanced);
#endif
            std::cout << test.base << " start " << test.start << " SSN " << map.start.id
                      << " objects " << map.objects.size() << " events " << map.events.size()
                      << " WAC bytes " << map.script.size() << std::endl;
            return 0;
        }
        bool enhanced = argc > 1 && fs::path(argv[1]) == "--enhanced";
        int arg = check || enhanced ? 2 : 1;
        auto root = argc > arg ? fs::path(argv[arg]) : fs::current_path();
#ifdef _WIN32
        if (!check && argc == arg && !fs::exists(root / "localres.pff")) {
            wchar_t filename[32768] = {};
            OPENFILENAMEW dlg{};
            dlg.lStructSize = sizeof(dlg);
            dlg.lpstrFile = filename;
            dlg.nMaxFile = 32768;
            dlg.lpstrFilter = L"Black Hawk Down\0dfbhd.exe\0\0";
            dlg.lpstrTitle = L"Locate your original Black Hawk Down installation";
            dlg.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
            if (!GetOpenFileNameW(&dlg))
                return 0;
            root = fs::path(filename).parent_path();
        }
#endif
        if (retail) {
            if (argc < 4)
                throw std::runtime_error("Usage: BHD64 --inspect-save GAME SAVE.bmx");
            for (int i = 3; i < argc; ++i)
                inspect(root, argv[i]);
            return 0;
        }
        auto codes = catalog(root);
#if defined(_WIN32) || defined(BHD_SDL3)
        if (!check) {
            auto it = codes.begin();
            if (argc > arg + 1)
                it = std::find(codes.begin(), codes.end(), fs::path(argv[arg + 1]).string());
            if (it == codes.end())
                throw std::runtime_error("Unknown mission code");
            SessionRequest request;
            bool menu = argc <= arg + 1;
            for (;;) {
                int result = view(root, codes, it - codes.begin(), enhanced, nullptr, nullptr, menu, &request);
                if (result || request.args.empty()) return result;
                try {
                    auto session = std::make_unique<coop::Match>(root, request.host, request.args);
                    return view(root, {session->map.code}, 0, enhanced, nullptr, session.get());
                } catch (const std::exception &e) {
                    request.error = e.what();
                    request.args.clear();
                    menu = true;
                }
            }
        }
#endif
        for (const auto &code : codes)
            verify(root, code, coop);
        return 0;
    } catch (const std::exception &e) {
#ifdef _WIN32
        if (!check)
            MessageBoxA(nullptr, e.what(), "BHD64", MB_ICONERROR);
#endif
        std::cerr << e.what() << std::endl;
        return 1;
    }
}
