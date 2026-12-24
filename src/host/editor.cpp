#include "host/editor.hpp"

#include <cstdio>
#include <stdexcept>

#include <juce_audio_utils/juce_audio_utils.h>

#include "host/plugin_host.hpp"
#include "host/x11_window.hpp"

namespace pipopipo {
namespace {

constexpr int noteIntervalMs = 450;
constexpr float previewVelocity = 0.75f;

// 登録したフレーズを 1 音ずつ繰り返す。1 周ごとに 1 音分休む
class PhrasePlayer : private juce::Timer {
public:
    PhrasePlayer(juce::MidiKeyboardState& stateToUse, std::vector<int> phraseToUse)
        : state(stateToUse), phrase(std::move(phraseToUse)) {}
    ~PhrasePlayer() override { stopTimer(); }

    void setPlaying(bool shouldPlay) {
        stopTimer();
        release();
        position = 0;
        if (shouldPlay) {
            timerCallback();
            startTimer(noteIntervalMs);
        }
    }

private:
    void timerCallback() override {
        release();
        if (position < phrase.size()) {
            sounding = phrase[position];
            state.noteOn(1, sounding, previewVelocity);
        }
        position = (position + 1) % (phrase.size() + 1);
    }

    void release() {
        if (sounding >= 0)
            state.noteOff(1, sounding, 0);
        sounding = -1;
    }

    juce::MidiKeyboardState& state;
    std::vector<int> phrase;
    std::size_t position = 0;
    int sounding = -1;
};

// 上に音源の画面、下に試奏の操作と鍵盤を並べる
class EditorContent : public juce::Component {
public:
    EditorContent(juce::AudioPluginInstance& plugin, juce::MidiKeyboardState& state, std::vector<int> phrase)
        : pluginEditor(createEditor(plugin)), phrasePlayer(state, std::move(phrase)),
          keyboard(state, juce::MidiKeyboardComponent::horizontalKeyboard) {
        addAndMakeVisible(*pluginEditor);
        addAndMakeVisible(playButton);
        addAndMakeVisible(discardButton);
        addAndMakeVisible(saveButton);
        addAndMakeVisible(keyboard);
        keyboard.setOctaveForMiddleC(4); // 譜面の音名 (C4 = 60) と揃える
        keyboard.setLowestVisibleKey(36);
        playButton.onClick = [this] { phrasePlayer.setPlaying(playButton.getToggleState()); };
        saveButton.onClick = [this] { onClose(true); };
        discardButton.onClick = [this] { onClose(false); };
        fitToEditor();
    }

    std::function<void(bool save)> onClose;

    void paint(juce::Graphics& graphics) override {
        graphics.fillAll(getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId));
    }

    void resized() override {
        auto area = getLocalBounds();
        area.removeFromTop(pluginEditor->getHeight());
        auto bar = area.removeFromTop(barHeight).reduced(margin);
        saveButton.setBounds(bar.removeFromRight(buttonWidth));
        bar.removeFromRight(margin);
        discardButton.setBounds(bar.removeFromRight(buttonWidth));
        playButton.setBounds(bar);
        keyboard.setBounds(area);
    }

    // 画面の大きさを自分で変える音源に合わせる
    void childBoundsChanged(juce::Component* child) override {
        if (child == pluginEditor.get())
            fitToEditor();
    }

private:
    static constexpr int barHeight = 44, keyboardHeight = 72, margin = 8, buttonWidth = 140, minWidth = 480;

    static std::unique_ptr<juce::AudioProcessorEditor> createEditor(juce::AudioPluginInstance& plugin) {
        std::unique_ptr<juce::AudioProcessorEditor> editor(plugin.createEditorAndMakeActive());
        if (editor == nullptr)
            throw std::runtime_error("画面のない音源です");
        return editor;
    }

    void fitToEditor() {
        setSize(std::max(minWidth, pluginEditor->getWidth()),
                pluginEditor->getHeight() + barHeight + keyboardHeight);
    }

    std::unique_ptr<juce::AudioProcessorEditor> pluginEditor;
    PhrasePlayer phrasePlayer;
    juce::MidiKeyboardComponent keyboard;
    juce::ToggleButton playButton{juce::String::fromUTF8("試奏を繰り返す")};
    juce::TextButton discardButton{juce::String::fromUTF8("保存せず閉じる")};
    juce::TextButton saveButton{juce::String::fromUTF8("保存して閉じる")};
};

class EditorWindow : public juce::DocumentWindow, private juce::Timer {
public:
    EditorWindow(const juce::String& title, EditorContent& content)
        : DocumentWindow(title, juce::Colours::black, closeButton) {
        setUsingNativeTitleBar(true);
        setContentNonOwned(&content, true);
        centreWithSize(getWidth(), getHeight());
        x11.emplace(reinterpret_cast<unsigned long>(getWindowHandle()));
        x11->setIdentity(title.toStdString());
        setVisible(true);
        startTimer(100);
    }
    ~EditorWindow() override { stopTimer(); }

    std::function<void()> onCloseButton;
    void closeButtonPressed() override { onCloseButton(); }

private:
    // yabridge が画面を埋め込み終える時点はわからないので、開いた直後はしばらく繰り返し、
    // 後は動いた時に知らせる
    void timerCallback() override {
        const auto position = x11->position();
        if (remainingAnnouncements > 0 || position != announced) {
            x11->announcePosition();
            announced = position;
            remainingAnnouncements = std::max(0, remainingAnnouncements - 1);
        }
    }

    std::optional<X11Window> x11;
    std::optional<X11Window::Position> announced;
    int remainingAnnouncements = 30;
};

// 試奏の音を出す。書き出しと同じブロック幅とチャンネル構成で処理し、出力の都合に合わせて切り分ける。
// juce::AudioProcessorPlayer は音源のチャンネル構成を出力に合わせて変えるため、yabridge 経由だと落ちる
class AudioOutput : private juce::AudioIODeviceCallback {
public:
    AudioOutput(juce::AudioPluginInstance& pluginToUse, juce::MidiKeyboardState& stateToUse)
        : plugin(pluginToUse), state(stateToUse), block(channelsOf(plugin), blockSize) {
        messages.reset(sampleRate);
        state.addListener(&messages);
        juce::AudioDeviceManager::AudioDeviceSetup setup;
        setup.sampleRate = sampleRate;
        // 使えない環境でも音色の編集はできるよう、失敗は知らせるだけにする
        if (const auto error = devices.initialise(0, 2, nullptr, true, {}, &setup); error.isNotEmpty())
            std::fprintf(stderr, "音を出力できません: %s\n", error.toRawUTF8());
        devices.addAudioCallback(this);
    }

    ~AudioOutput() override {
        devices.removeAudioCallback(this);
        state.removeListener(&messages);
    }

private:
    void audioDeviceIOCallbackWithContext(const float* const*, int, float* const* output, int channels,
                                          int samples, const juce::AudioIODeviceCallbackContext&) override {
        for (int done = 0; done < samples;) {
            if (position == blockSize)
                processNextBlock();
            const int count = std::min(samples - done, blockSize - position);
            for (int channel = 0; channel < channels; ++channel)
                if (output[channel] != nullptr)
                    juce::FloatVectorOperations::copy(
                        output[channel] + done, block.getReadPointer(std::min(channel, 1), position), count);
            done += count;
            position += count;
        }
    }

    void processNextBlock() {
        juce::MidiBuffer midi;
        messages.removeNextBlockOfMessages(midi, blockSize);
        block.clear();
        plugin.processBlock(block, midi);
        position = 0;
    }

    void audioDeviceAboutToStart(juce::AudioIODevice*) override {}
    void audioDeviceStopped() override {}

    juce::AudioPluginInstance& plugin;
    juce::MidiKeyboardState& state;
    juce::MidiMessageCollector messages;
    juce::AudioBuffer<float> block;
    int position = blockSize;
    juce::AudioDeviceManager devices;
};

} // namespace

std::optional<std::string> editSound(juce::AudioPluginInstance& plugin, const std::string& title,
                                     const std::vector<int>& phrase) {
    bool save = false;
    {
        juce::MidiKeyboardState state;
        const AudioOutput output(plugin, state);
        EditorContent content(plugin, state, phrase);
        EditorWindow window(juce::String::fromUTF8(title.c_str()), content);
        const auto close = [&save](bool shouldSave) {
            save = shouldSave;
            juce::MessageManager::getInstance()->stopDispatchLoop();
        };
        content.onClose = close;
        window.onCloseButton = [&close] { close(false); };
        juce::MessageManager::getInstance()->runDispatchLoop();
    }
    return save ? std::optional(readPreset(plugin)) : std::nullopt;
}

} // namespace pipopipo
