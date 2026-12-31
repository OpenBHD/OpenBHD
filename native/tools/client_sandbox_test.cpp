#include "sandbox.hpp"
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;

static void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}

static void write(const fs::path &path) {
    std::ofstream file(path);
    file << "fixture";
    file.close();
    check(file.good(), "Allowed fixture write failed");
}

static void denied(const fs::path &path, int flags) {
    int fd = open(path.c_str(), O_CLOEXEC | O_WRONLY | flags, 0600);
    if (fd >= 0)
        close(fd);
    check(fd < 0 && errno == EACCES, "Unexpected write outside the save tree");
}

int main() try {
    const auto root = fs::current_path();
    const auto state = root / "state";
    const auto cache = root / "cache";
    const auto runtime = root / "runtime";
    const auto game = root / "game";
    check(fs::create_directory(runtime) && fs::create_directory(game), "Expected private test directory");
    check(!setenv("XDG_STATE_HOME", state.c_str(), 1) && !setenv("XDG_CACHE_HOME", cache.c_str(), 1) &&
              !setenv("XDG_RUNTIME_DIR", runtime.c_str(), 1) && !setenv("OPENBHD_SANDBOX", "report", 1),
          "Could not set test paths");
    write(game / "map");
    fs::create_directories(state / "BHD64");
    fs::create_symlink(game / "map", state / "BHD64" / "redirect");
    int abi = 0;
#if defined(SYS_landlock_create_ruleset) && defined(LANDLOCK_CREATE_RULESET_VERSION)
    abi = int(syscall(SYS_landlock_create_ruleset, nullptr, 0, LANDLOCK_CREATE_RULESET_VERSION));
#endif
    const auto status = obhd::harden(obhd::Role::Client);
    check(prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0) == 1, "Missing no_new_privs");
    if (status.filter) {
        check(prctl(PR_GET_SECCOMP, 0, 0, 0, 0) == SECCOMP_MODE_FILTER, "Missing seccomp");
        // A non-existent executable normally returns ENOENT. The client must
        // reject the call before the kernel even looks up the pathname.
        char program[] = "./missing";
        char *const args[] = {program, nullptr};
        check(execv(program, args) == -1 && errno == EPERM, "Unexpected execve result");
    } else {
#if defined(__x86_64__) || defined(__aarch64__)
        check(prctl(PR_GET_SECCOMP, 0, 0, 0, 0) < 0, "Could not install available seccomp filter");
#endif
        std::puts("SKIP seccomp unavailable");
    }
    if (abi < 2) {
        std::puts("SKIP Landlock ABI 2 or later unavailable");
        return 0;
    }
    check(status.landlock == abi, "Landlock policy was not installed");
    const auto slots = state / "BHD64" / "Saves";
    fs::create_directories(slots);
    write(slots / "temporary");
    fs::rename(slots / "temporary", slots / "quick.bhd64");
    write(cache / "shader");
    write(runtime / "window");
    denied(game / "new", O_CREAT);
    denied(game / "map", O_TRUNC);
    denied(state / "sibling", O_CREAT);
    denied(state / "BHD64" / "redirect", O_TRUNC);
    check(unlink((game / "map").c_str()) == -1 && errno == EACCES, "Unexpected removal");
    std::string text;
    std::ifstream(game / "map") >> text;
    check(text == "fixture", "Game data is inaccessible or modified");
    std::puts("Client sandbox checks passed");
} catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
}
