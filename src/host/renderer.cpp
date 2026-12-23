#include "host/renderer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <stdexcept>

#include <juce_audio_formats/juce_audio_formats.h>

#include "core/reverb.hpp"

namespace pipopipo {
namespace {

using Audio = juce::AudioBuffer<float>;

constexpr float silence = 1.0e-4f;
constexpr int warmUpTimeoutMs = 30000;
constexpr float mixPeakDb = -1;

// 大型音源の読み込みは裏で進み、音色を読み込んだ直後のブロックは無音になることがある。
// 実際に音が出るまで試し弾きしてから、本番用に状態を戻す
void warmUp(juce::AudioPluginInstance& plugin, const Track& track) {
    Audio block(channelsOf(plugin), blockSize);
    const auto pitch = track.notes.front().pitch;
    const auto deadline = juce::Time::getMillisecondCounter() + warmUpTimeoutMs;
    for (bool heard = false; !heard;) {
        if (juce::Time::getMillisecondCounter() > deadline)
            throw std::runtime_error(track.name + ": 音が出ません。最初の音 (" + std::to_string(pitch) +
                                     ") が音源の音域に入っているか確認してください");
        for (int i = 0; i < 50; ++i) {
            juce::MidiBuffer midi;
            if (i == 0)
                midi.addEvent(juce::MidiMessage::noteOn(1, pitch, juce::uint8{100}), 0);
            if (i == 40)
                midi.addEvent(juce::MidiMessage::noteOff(1, pitch), 0);
            block.clear();
            plugin.processBlock(block, midi);
            heard = heard || block.getMagnitude(0, blockSize) > silence;
        }
        juce::MessageManager::getInstance()->runDispatchLoopUntil(heard ? 1 : 50);
    }
    plugin.releaseResources();
    plugin.prepareToPlay(sampleRate, blockSize);
    plugin.reset();
}

Audio renderTrack(juce::AudioPluginInstance& plugin, const Track& track, double tempo, int samples) {
    juce::MidiBuffer events;
    for (const auto& event : toMidiEvents(track, tempo))
        events.addEvent(event.data.data(), static_cast<int>(event.data.size()),
                        static_cast<int>(std::lround(event.seconds * sampleRate)));

    Audio result(2, samples);
    Audio block(channelsOf(plugin), blockSize);
    // 音源の遅延のぶん余計に処理し、頭から捨てる
    const int latency = plugin.getLatencySamples();
    for (int start = 0; start < samples + latency; start += blockSize) {
        juce::MidiBuffer midi;
        midi.addEvents(events, start, blockSize, -start);
        block.clear();
        plugin.processBlock(block, midi);
        const int skip = std::max(0, latency - start);
        const int to = start + skip - latency;
        const int count = std::min(blockSize - skip, samples - to);
        if (count > 0)
            for (int channel = 0; channel < 2; ++channel)
                result.copyFrom(channel, to, block, std::min(channel, plugin.getTotalNumOutputChannels() - 1),
                                skip, count);
    }
    return result;
}

void applyGainAndPan(Audio& audio, const Track& track) {
    const auto gain = juce::Decibels::decibelsToGain(static_cast<float>(track.gainDb));
    const auto pan = static_cast<float>(track.pan);
    audio.applyGain(0, 0, audio.getNumSamples(), gain * std::min(1.0f, 1 - pan));
    audio.applyGain(1, 0, audio.getNumSamples(), gain * std::min(1.0f, 1 + pan));
}

void addTo(StereoSignal& send, const Audio& audio, double amount) {
    const auto gain = static_cast<float>(amount);
    juce::FloatVectorOperations::addWithMultiply(send.left.data(), audio.getReadPointer(0), gain,
                                                 audio.getNumSamples());
    juce::FloatVectorOperations::addWithMultiply(send.right.data(), audio.getReadPointer(1), gain,
                                                 audio.getNumSamples());
}

void writeWav(const std::filesystem::path& path, const Audio& audio) {
    const juce::File file(std::filesystem::absolute(path).string());
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    if (stream == nullptr)
        throw std::runtime_error("書き込めません: " + path.string());
    const auto writer = juce::WavAudioFormat().createWriterFor(
        stream,
        juce::AudioFormatWriterOptions().withSampleRate(sampleRate).withNumChannels(2).withBitsPerSample(24));
    if (writer == nullptr || !writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()))
        throw std::runtime_error("WAV を書き込めません: " + path.string());
}

void report(const std::string& name, const Audio& audio) {
    const auto samples = audio.getNumSamples();
    const auto rms = std::max(audio.getRMSLevel(0, 0, samples), audio.getRMSLevel(1, 0, samples));
    std::printf("%s.wav  ピーク %.1f dB  RMS %.1f dB\n", name.c_str(),
                static_cast<double>(juce::Decibels::gainToDecibels(audio.getMagnitude(0, samples))),
                static_cast<double>(juce::Decibels::gainToDecibels(rms)));
    std::fflush(stdout);
}

} // namespace

void renderScore(const Score& score, const InstrumentStore& instruments, PluginHost& host,
                 const std::filesystem::path& output) {
    // 途中で止まらないよう、音源を読み込む前に全トラックの楽器を確かめる
    for (const auto& track : score.tracks)
        instruments.load(track.instrument);
    std::filesystem::create_directories(output);

    const auto samples = static_cast<int>(std::ceil(durationSeconds(score) * sampleRate));
    Audio mix(2, samples);
    mix.clear();
    StereoSignal send{std::vector<float>(static_cast<std::size_t>(samples)),
                      std::vector<float>(static_cast<std::size_t>(samples))};
    for (const auto& track : score.tracks) {
        const auto instrument = instruments.load(track.instrument);
        const auto plugin =
            host.load(instrument.plugin, instruments.readPreset(instrument.name), PluginHost::Mode::offline);
        warmUp(*plugin, track);
        auto audio = renderTrack(*plugin, track, score.tempo, samples);
        plugin->releaseResources();
        applyGainAndPan(audio, track);
        writeWav(output / (track.name + ".wav"), audio);
        report(track.name, audio);
        for (int channel = 0; channel < 2; ++channel)
            mix.addFrom(channel, 0, audio, channel, 0, samples);
        addTo(send, audio, track.reverb);
    }
    if (std::any_of(score.tracks.begin(), score.tracks.end(),
                    [](const Track& track) { return track.reverb > 0; })) {
        auto wet = reverberate(send, sampleRate, score.reverbSeconds);
        const std::array<float*, 2> channels{wet.left.data(), wet.right.data()};
        const Audio audio(channels.data(), 2, samples);
        writeWav(output / "reverb.wav", audio);
        report("reverb", audio);
        for (int channel = 0; channel < 2; ++channel)
            mix.addFrom(channel, 0, audio, channel, 0, samples);
    }
    if (const auto peak = mix.getMagnitude(0, samples); peak > 0)
        mix.applyGain(juce::Decibels::decibelsToGain(mixPeakDb) / peak);
    writeWav(output / "mix.wav", mix);
    report("mix", mix);
}

} // namespace pipopipo
