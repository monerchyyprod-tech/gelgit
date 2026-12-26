#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>

class GelgitProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    enum class Capture { idle, armed, recording, finished };
    static constexpr int maxSeconds = 15;

    GelgitProcessor();
    ~GelgitProcessor() override { stopTimer(); }

    void prepareToPlay (double sampleRate, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Gelgit"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // UI (mesaj is parcacigi)
    void startCapture();
    void startPreview();
    void stopAll();
    Capture captureState() const { return state.load(); }
    bool isPreviewing() const { return playing.load(); }
    double previewPosition() const;           // 0..1
    bool hasResult() const { return result.getNumSamples() > 0; }
    const juce::AudioBuffer<float>& getResult() const { return result; }
    int getResultVersion() const { return version; }
    bool writeWav (const juce::File&) const;
    void update();                            // kayit bitince / ayar degisince yeniden uretir

    juce::AudioProcessorValueTreeState params;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    void timerCallback() override { update(); }
    void render();
    juce::String settingsKey() const;

    juce::AudioBuffer<float> recording, source, result;
    double sourceRate = 44100.0, hostRate = 44100.0;
    std::atomic<Capture> state { Capture::idle };
    std::atomic<bool> playing { false }, stopRequested { false };
    std::atomic<int> recorded { 0 };
    std::atomic<double> bpm { 120.0 }, playPos { 0.0 };
    juce::SpinLock resultLock;
    juce::CriticalSection dataLock;
    juce::String lastKey;
    int version = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GelgitProcessor)
};
