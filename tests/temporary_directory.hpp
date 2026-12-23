#pragma once

#include <filesystem>

#include <catch2/catch_test_macros.hpp>
#include <unistd.h>

struct TemporaryDirectory {
    TemporaryDirectory() {
        auto pattern = (std::filesystem::temp_directory_path() / "pipopipo-test-XXXXXX").string();
        REQUIRE(mkdtemp(pattern.data()) != nullptr);
        path = pattern;
    }
    ~TemporaryDirectory() { std::filesystem::remove_all(path); }
    std::filesystem::path path;
};
