#include "core/file.hpp"

#include <fstream>
#include <iterator>
#include <stdexcept>

#include <unistd.h>

namespace pipopipo {
namespace fs = std::filesystem;

std::string readFile(const fs::path& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream || fs::is_directory(path))
        throw std::runtime_error("読み込めません: " + path.string());
    return {std::istreambuf_iterator<char>(stream), {}};
}

void writeFile(const fs::path& path, const std::string& data) {
    fs::create_directories(path.parent_path());
    auto temporary = path;
    temporary += "." + std::to_string(getpid()) + ".tmp";
    std::ofstream stream(temporary, std::ios::binary);
    stream << data;
    stream.close();
    if (!stream)
        throw std::runtime_error("書き込めません: " + temporary.string());
    fs::rename(temporary, path);
}

} // namespace pipopipo
