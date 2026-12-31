#include "save_file.hpp"
#include <cassert>
#include <chrono>
#include <iostream>

namespace fs = std::filesystem;
using namespace bhd;

template <class F> void rejects(F operation) {
    try {
        operation();
    } catch (const std::runtime_error &) {
        return;
    }
    assert(false);
}

int main() {
    auto token = std::chrono::steady_clock::now().time_since_epoch().count();
    auto dir = fs::temp_directory_path() / ("BHD64 save test " + std::to_string(token));
    if (!fs::create_directory(dir))
        throw std::runtime_error("Cannot reserve scratch directory");
    auto path = dir / "Saves" / "quick.bhd64";
    assert(quickSavePath().is_absolute() && quickSavePath().filename() == path.filename());
#ifndef _WIN32
    setenv("XDG_STATE_HOME", (dir / ".." / "redirect").c_str(), 1);
    rejects([] { quickSavePath(); });
    setenv("XDG_STATE_HOME", dir.c_str(), 1);
    fs::create_directory_symlink(dir, dir / "BHD64");
    rejects([] { quickSavePath(); });
    fs::remove(dir / "BHD64");
    assert(quickSavePath() == fs::canonical(dir) / "BHD64/Saves/quick.bhd64");
#endif
    assert(save_file::checksum("123456789") == 0xcbf43926u);
    rejects([&] { readSave(path); });
    const std::string sample("A\0\n\r\xff", 5);
    writeSave(path, sample);
    assert(readSave(path) == sample);
    auto stale = path;
    stale += ".writing-0";
    fs::create_directory(stale);
    std::ofstream(stale / "data") << "unfinished";
    writeSave(path, "");
    assert(fs::file_size(stale / "data") == 10);
    fs::remove(stale / "data");
    fs::remove(stale);
    assert(readSave(path).empty());
    writeSave(path, sample);
    rejects([&] { writeSave(dir / "dfvplr.sav", sample); });
    assert(!fs::exists(dir / "dfvplr.sav"));
    rejects([&] { writeSave(path, std::string(save_file::limit + 1, 'x')); });
    assert(readSave(path) == sample);
    auto raw = [&] {
        std::ifstream in(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    const auto intact = raw();
    assert(intact.size() == 25);
    auto damaged = [&](const std::string &data) {
        std::ofstream(path, std::ios::binary).write(data.data(), data.size());
        rejects([&] { readSave(path); });
        rejects([&] { writeSave(path, sample); });
        assert(raw() == data);
    };
    damaged("foreign save");
    damaged(intact + "extra");
    for (size_t i = 0; i < intact.size(); ++i) {
        damaged(intact.substr(0, i));
        auto bad = intact;
        bad[i] ^= 1;
        damaged(bad);
    }
#ifndef _WIN32
    fs::remove(path);
    fs::create_symlink(dir / "missing", path);
    rejects([&] { writeSave(path, sample); });
    assert(fs::is_symlink(path));
#endif
    fs::remove(path);
    fs::remove(path.parent_path());
    fs::remove(dir);
    std::cout << "Save file checks passed\n";
}
