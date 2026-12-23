#include <cmath>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "host/audio_file.hpp"
#include "temporary_directory.hpp"

using namespace pipopipo;
using Catch::Matchers::WithinAbs;

namespace {
StereoSignal sine(float amplitude) {
    StereoSignal signal(4800);
    for (std::size_t i = 0; i < signal.size(); ++i) {
        signal.left[i] = amplitude * std::sin(static_cast<float>(i) * 0.05f);
        signal.right[i] = -signal.left[i];
    }
    return signal;
}
} // namespace

TEST_CASE("float の WAV は 0 dB を超えた波形も保つ") {
    const TemporaryDirectory directory;
    const auto loud = sine(15);
    writeWav(directory.path / "loud.wav", loud, SampleFormat::float32);
    const auto restored = readAudio(directory.path / "loud.wav");
    CHECK(restored.left == loud.left);
    CHECK(restored.right == loud.right);
}

TEST_CASE("24 bit の WAV と FLAC を書いて読み戻す") {
    const TemporaryDirectory directory;
    const auto quiet = sine(0.5f);
    writeWav(directory.path / "quiet.wav", quiet, SampleFormat::pcm24);
    const auto restored = readAudio(directory.path / "quiet.wav");
    REQUIRE(restored.size() == quiet.size());
    for (std::size_t i = 0; i < quiet.size(); ++i)
        REQUIRE_THAT(restored.left[i], WithinAbs(quiet.left[i], 1e-6));
    writeFlac(directory.path / "quiet.flac", quiet);
    CHECK(readAudio(directory.path / "quiet.flac").left == restored.left);
    CHECK_THROWS(readAudio(directory.path / "none.wav"));
}
