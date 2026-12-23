#include "host/renderer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <numeric>
#include <stdexcept>

#include "core/ending.hpp"
#include "core/layer.hpp"
#include "core/loudness.hpp"
#include "core/master.hpp"
#include "core/midi.hpp"
#include "core/reverb.hpp"
#include "host/audio_file.hpp"
#include "host/plugin_host.hpp"
#include "host/worker_pool.hpp"

namespace pipopipo {
namespace {

constexpr float silence = 1.0e-4f;
constexpr int warmUpTimeoutMs = 30000;
constexpr float mixPeakDb = -1;

// 大型音源の読み込みは裏で進み、音色を読み込んだ直後のブロックは無音になることがある。
// 実際に音が出るまで試し弾きしてから、本番用に状態を戻す
void warmUp(juce::AudioPluginInstance& plugin, int pitch) {
    juce::AudioBuffer<float> block(channelsOf(plugin), blockSize);
    const auto deadline = juce::Time::getMillisecondCounter() + warmUpTimeoutMs;
    for (bool heard = false; !heard;) {
        if (juce::Time::getMillisecondCounter() > deadline)
            throw std::runtime_error("音が出ません。最初の音 (" + std::to_string(pitch) +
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

std::vector<MidiEvent> eventsOf(const Layer& layer, const Score& score) {
    auto events = toMidiEvents(layer, score.tempo);
    return score.end && score.end->mode == Ending::Mode::cut ? cutEvents(events, score.end->seconds) : events;
}

StereoSignal play(juce::AudioPluginInstance& plugin, const std::vector<MidiEvent>& midiEvents, int samples) {
    juce::MidiBuffer events;
    for (const auto& event : midiEvents)
        events.addEvent(event.data.data(), static_cast<int>(event.data.size()),
                        static_cast<int>(std::lround(event.seconds * sampleRate)));

    StereoSignal result(static_cast<std::size_t>(samples));
    const std::array outputs{result.left.data(), result.right.data()};
    const int lastChannel = plugin.getTotalNumOutputChannels() - 1;
    juce::AudioBuffer<float> block(channelsOf(plugin), blockSize);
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
                std::copy_n(block.getReadPointer(std::min(channel, lastChannel), skip), count,
                            outputs[static_cast<std::size_t>(channel)] + to);
    }
    return result;
}

StereoSignal renderLayer(PluginHost& host, const InstrumentStore& instruments, const Layer& layer,
                         const Score& score) {
    const auto instrument = instruments.load(layer.instrument);
    const auto plugin =
        host.load(instrument.plugin, instruments.readPreset(instrument.name), PluginHost::Mode::offline);
    warmUp(*plugin, layer.notes.front().pitch);
    auto signal = play(*plugin, eventsOf(layer, score), static_cast<int>(samplesToPlay(score)));
    plugin->releaseResources();
    return signal;
}

void applyGainAndPan(StereoSignal& signal, const Track& track) {
    const auto gain = juce::Decibels::decibelsToGain(static_cast<float>(track.gainDb));
    const auto pan = static_cast<float>(track.pan);
    for (float& value : signal.left)
        value *= gain * std::min(1.0f, 1 - pan);
    for (float& value : signal.right)
        value *= gain * std::min(1.0f, 1 + pan);
}

float rmsOf(const std::vector<float>& channel) {
    double sum = 0;
    for (const float value : channel)
        sum += static_cast<double>(value) * static_cast<double>(value);
    return static_cast<float>(std::sqrt(sum / static_cast<double>(std::max<std::size_t>(1, channel.size()))));
}

void report(const std::string& name, const StereoSignal& signal) {
    const auto rms = std::max(rmsOf(signal.left), rmsOf(signal.right));
    std::printf("%s.wav  ピーク %.1f dB  RMS %.1f dB\n", name.c_str(),
                static_cast<double>(juce::Decibels::gainToDecibels(peakOf(signal))),
                static_cast<double>(juce::Decibels::gainToDecibels(rms)));
    std::fflush(stdout);
}

// 重いトラックを先に始め、最後に 1 本だけ残る時間を減らす
std::vector<std::size_t> heaviestFirst(const std::vector<Track>& tracks) {
    std::vector<std::size_t> order(tracks.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        return tracks[a].notes.size() > tracks[b].notes.size();
    });
    return order;
}

std::filesystem::path trackPath(const std::filesystem::path& output, const Track& track) {
    return output / (track.name + ".wav");
}

void renderTracks(const Score& score, const InstrumentStore& instruments, const std::filesystem::path& home,
                  const std::filesystem::path& output, int jobs) {
    const auto samples = samplesToPlay(score);
    const auto order = heaviestFirst(score.tracks);
    std::vector<std::string> names;
    for (const auto index : order)
        names.push_back(score.tracks[index].name);
    runInProcesses(names, jobs, [&](const NextTask& next) {
        const juce::ScopedJuceInitialiser_GUI juce;
        PluginHost host(home);
        while (const auto task = next()) {
            const auto& track = score.tracks[order[*task]];
            StereoSignal signal(samples);
            for (const auto& layer : splitLayers(track, score.tempo))
                addTo(signal, renderLayer(host, instruments, layer, score));
            applyGainAndPan(signal, track);
            fadeLoopTail(signal, score);
            // 残響は、終わり方を付ける前の音から作る必要がある。付けるのは、残響に送った後の親プロセス
            writeWav(trackPath(output, track), signal, SampleFormat::float32);
            fitLength(signal, score);
            fadeEnding(signal, score);
            report(track.name, signal);
        }
    });
}

// mix は、終わりのフェードをかける前の音
void writeMaster(StereoSignal mix, const Score& score, const std::filesystem::path& output) {
    const auto& master = *score.master;
    const bool loops = score.loops();
    shapeTone(mix, master, loops);
    fadeEnding(mix, score);
    matchLoudness(mix, master, loops);
    std::string names;
    if (master.flac) {
        writeFlac(output / "master.flac", mix);
        names += "master.flac ";
    }
    if (master.mp3) {
        writeMp3(output / "master.mp3", mix);
        names += "master.mp3 ";
    }
    std::printf("%s 音量 %.1f LUFS  ピーク %.1f dB  強弱の幅 %.1f dB\n", names.c_str(),
                integratedLoudness(mix, loops), truePeakDb(mix, loops), loudnessRange(mix, loops));
}

} // namespace

void renderScore(const Score& score, const InstrumentStore& instruments, const std::filesystem::path& home,
                 const std::filesystem::path& output, int jobs) {
    // 途中で止まらないよう、音源を読み込む前に全トラックの楽器を確かめる
    for (const auto& track : score.tracks) {
        instruments.load(track.instrument);
        for (const auto& [name, instrument] : track.articulations)
            instruments.load(instrument);
    }
    if (score.master && score.master->mp3)
        requireMp3Encoder();
    std::filesystem::create_directories(output);

    renderTracks(score, instruments, home, output, jobs);

    // 足す順で丸めが変わらないよう、終わった順ではなく譜面の順に足す
    StereoSignal mix(samplesToPlay(score));
    fitLength(mix, score);
    StereoSignal send(samplesToReverberate(score));
    for (const auto& track : score.tracks) {
        auto signal = readAudio(trackPath(output, track));
        addTo(send, signal, static_cast<float>(track.reverb));
        fitLength(signal, score);
        addTo(mix, signal);
        if (score.end) {
            fadeEnding(signal, score);
            writeWav(trackPath(output, track), signal, SampleFormat::float32);
        }
    }
    if (std::any_of(score.tracks.begin(), score.tracks.end(),
                    [](const Track& track) { return track.reverb > 0; })) {
        auto wet = reverberate(send, score.reverbSeconds);
        fitLength(wet, score);
        addTo(mix, wet);
        fadeEnding(wet, score);
        writeWav(output / "reverb.wav", wet, SampleFormat::float32);
        report("reverb", wet);
    }
    if (score.master)
        writeMaster(mix, score, output);

    fadeEnding(mix, score);
    if (const auto peak = peakOf(mix); peak > 0)
        applyGain(mix, juce::Decibels::decibelsToGain(mixPeakDb) / peak);
    writeWav(output / "mix.wav", mix, SampleFormat::pcm24);
    report("mix", mix);
}

} // namespace pipopipo
