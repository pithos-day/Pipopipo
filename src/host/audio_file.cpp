#include "host/audio_file.hpp"

#include <array>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <juce_audio_formats/juce_audio_formats.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

namespace pipopipo {
namespace {

juce::File fileAt(const std::filesystem::path& path) {
    return juce::File(std::filesystem::absolute(path).string());
}

void write(juce::AudioFormat& audioFormat, const std::filesystem::path& path, const StereoSignal& signal,
           SampleFormat format) {
    const auto file = fileAt(path);
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    if (stream == nullptr)
        throw std::runtime_error("書き込めません: " + path.string());
    using Options = juce::AudioFormatWriterOptions;
    const bool isFloat = format == SampleFormat::float32;
    const auto writer = audioFormat.createWriterFor(
        stream, Options()
                    .withSampleRate(sampleRate)
                    .withNumChannels(2)
                    .withBitsPerSample(isFloat ? 32 : 24)
                    .withSampleFormat(isFloat ? Options::SampleFormat::floatingPoint
                                              : Options::SampleFormat::integral));
    const std::array channels{signal.left.data(), signal.right.data()};
    if (writer == nullptr ||
        !writer->writeFromFloatArrays(channels.data(), 2, static_cast<int>(signal.size())))
        throw std::runtime_error("音声を書き込めません: " + path.string());
}

bool runFfmpeg(std::vector<std::string> arguments) {
    arguments.insert(arguments.begin(), {"ffmpeg", "-nostdin", "-v", "error", "-y"});
    std::vector<char*> argv;
    for (auto& argument : arguments)
        argv.push_back(argument.data());
    argv.push_back(nullptr);
    pid_t child = 0;
    int status = 0;
    return posix_spawnp(&child, "ffmpeg", nullptr, nullptr, argv.data(), environ) == 0 &&
           waitpid(child, &status, 0) == child && status == 0;
}

} // namespace

void writeWav(const std::filesystem::path& path, const StereoSignal& signal, SampleFormat format) {
    juce::WavAudioFormat wav;
    write(wav, path, signal, format);
}

void writeFlac(const std::filesystem::path& path, const StereoSignal& signal) {
    juce::FlacAudioFormat flac;
    write(flac, path, signal, SampleFormat::pcm24);
}

StereoSignal readAudio(const std::filesystem::path& path) {
    std::unique_ptr<juce::InputStream> stream = fileAt(path).createInputStream();
    if (stream == nullptr)
        throw std::runtime_error("読み込めません: " + path.string());
    juce::WavAudioFormat wav;
    juce::FlacAudioFormat flac;
    juce::AudioFormat& audioFormat =
        path.extension() == ".flac" ? static_cast<juce::AudioFormat&>(flac) : wav;
    const std::unique_ptr<juce::AudioFormatReader> reader(
        audioFormat.createReaderFor(stream.release(), true));
    if (reader == nullptr || reader->numChannels != 2 || reader->sampleRate != sampleRate)
        throw std::runtime_error("48 kHz ステレオの音声ではありません: " + path.string());
    StereoSignal signal(static_cast<std::size_t>(reader->lengthInSamples));
    const std::array channels{signal.left.data(), signal.right.data()};
    if (!reader->read(channels.data(), 2, 0, static_cast<int>(signal.size())))
        throw std::runtime_error("音声を読み込めません: " + path.string());
    return signal;
}

void requireMp3Encoder() {
    if (!runFfmpeg({"-f", "lavfi", "-i", "anullsrc", "-t", "0.1", "-c:a", "libmp3lame", "-f", "null", "-"}))
        throw std::runtime_error("MP3 を書き出すには、libmp3lame が使える ffmpeg が必要です");
}

void writeMp3(const std::filesystem::path& path, const StereoSignal& signal) {
    auto source = path;
    source += ".wav";
    writeWav(source, signal, SampleFormat::float32);
    const bool encoded = runFfmpeg({"-i", std::filesystem::absolute(source), "-c:a", "libmp3lame", "-q:a",
                                    "0", std::filesystem::absolute(path)});
    std::filesystem::remove(source);
    if (!encoded)
        throw std::runtime_error("MP3 を書き込めません: " + path.string());
}

} // namespace pipopipo
