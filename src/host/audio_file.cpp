#include "host/audio_file.hpp"

#include <array>
#include <memory>
#include <stdexcept>

#include <juce_audio_formats/juce_audio_formats.h>

namespace pipopipo {
namespace {

juce::File fileAt(const std::filesystem::path& path) {
    return juce::File(std::filesystem::absolute(path).string());
}

} // namespace

void writeWav(const std::filesystem::path& path, const StereoSignal& signal, SampleFormat format) {
    const auto file = fileAt(path);
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    if (stream == nullptr)
        throw std::runtime_error("書き込めません: " + path.string());
    using Options = juce::AudioFormatWriterOptions;
    const bool isFloat = format == SampleFormat::float32;
    const auto writer = juce::WavAudioFormat().createWriterFor(
        stream, Options()
                    .withSampleRate(sampleRate)
                    .withNumChannels(2)
                    .withBitsPerSample(isFloat ? 32 : 24)
                    .withSampleFormat(isFloat ? Options::SampleFormat::floatingPoint
                                              : Options::SampleFormat::integral));
    const std::array channels{signal.left.data(), signal.right.data()};
    if (writer == nullptr ||
        !writer->writeFromFloatArrays(channels.data(), 2, static_cast<int>(signal.size())) ||
        !writer->flush())
        throw std::runtime_error("WAV を書き込めません: " + path.string());
}

StereoSignal readWav(const std::filesystem::path& path) {
    std::unique_ptr<juce::InputStream> stream = fileAt(path).createInputStream();
    if (stream == nullptr)
        throw std::runtime_error("読み込めません: " + path.string());
    const std::unique_ptr<juce::AudioFormatReader> reader(
        juce::WavAudioFormat().createReaderFor(stream.release(), true));
    if (reader == nullptr || reader->numChannels != 2 || reader->sampleRate != sampleRate)
        throw std::runtime_error("48 kHz ステレオの WAV ではありません: " + path.string());
    StereoSignal signal(static_cast<std::size_t>(reader->lengthInSamples));
    const std::array channels{signal.left.data(), signal.right.data()};
    if (!reader->read(channels.data(), 2, 0, static_cast<int>(signal.size())))
        throw std::runtime_error("WAV を読み込めません: " + path.string());
    return signal;
}

} // namespace pipopipo
