#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "core/output_files.hpp"
#include "host/audio_file.hpp"
#include "host/checker.hpp"
#include "temporary_directory.hpp"

using namespace pipopipo;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::MessageMatches;

TEST_CASE("部分の頭の秒が、負、逆順、曲の長さ以上なら拒む") {
    const TemporaryDirectory directory;
    writeWav(wavPath(directory.path, mixName), StereoSignal(static_cast<std::size_t>(4 * sampleRate)),
             SampleFormat::pcm24);
    for (const auto& starts : {std::vector<double>{-1, 2}, {-1}, {2, 1}, {1, 1}, {0, 4}}) {
        CAPTURE(starts);
        CheckOptions options;
        options.sectionStarts = starts;
        CHECK_THROWS_MATCHES(checkRender(Score{}, directory.path, options), std::runtime_error,
                             MessageMatches(ContainsSubstring("--at は、0 以上で")));
    }
}
