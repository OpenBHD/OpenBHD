#pragma once
#include "runtime.hpp"
#include <fstream>
#include <memory>

namespace bhd {
// A batch spans a single world load. Recheck timestamps on the next load and
// leave no archive handles open across editor rebuilds.
struct ArchiveDirectory;
class ArchiveBatch {
    struct Source {
        std::ifstream stream;
        std::shared_ptr<const ArchiveDirectory> directory;
    };
    std::array<Source, 3> sources;
  public:
    explicit ArchiveBatch(const std::filesystem::path &root);
    Bytes asset(const std::string &name);
};
} // namespace bhd
