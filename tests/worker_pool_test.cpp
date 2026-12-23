#include <chrono>
#include <csignal>
#include <fstream>
#include <thread>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "host/worker_pool.hpp"
#include "temporary_directory.hpp"

using namespace pipopipo;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::MessageMatches;

TEST_CASE("すべての仕事を、プロセスの数によらず 1 回ずつ行う") {
    const std::vector<std::string> names{"a", "b", "c", "d", "e"};
    for (const int jobs : {1, 3, 20}) {
        const TemporaryDirectory directory;
        runInProcesses(names, jobs, [&](const NextTask& next) {
            while (const auto task = next()) {
                std::ofstream file(directory.path / names[*task], std::ios::app);
                file << "x";
            }
        });
        for (const auto& name : names)
            CHECK(std::filesystem::file_size(directory.path / name) == 1);
    }
}

TEST_CASE("失敗した仕事の名前と理由を伝え、残りを止める") {
    const auto start = std::chrono::steady_clock::now();
    const auto run = [](const auto& fail) {
        runInProcesses({"slow", "bad"}, 2, [&](const NextTask& next) {
            while (const auto task = next()) {
                if (*task == 0)
                    std::this_thread::sleep_for(std::chrono::seconds(60));
                fail();
            }
        });
    };
    CHECK_THROWS_MATCHES(run([] { throw std::runtime_error("音が出ません"); }), std::runtime_error,
                         MessageMatches(ContainsSubstring("bad: 音が出ません")));
    CHECK_THROWS_MATCHES(run([] { std::raise(SIGKILL); }), std::runtime_error,
                         MessageMatches(ContainsSubstring("bad: ") && ContainsSubstring("シグナル 9")));
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(30));
}
