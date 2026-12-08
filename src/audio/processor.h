#pragma once

#include <JuceHeader.h>
#include "capture.h"
#include <mutex>
#include <string_view>
#include <unordered_map>

namespace tessel
{
class Processor final : public juce::AudioProcessor, private juce::Timer
{
    struct Asset;

public:
    using State = juce::AudioProcessorValueTreeState;
    static constexpr int waveformSize = 512;
    static constexpr std::array<const char*, 8> macroIds{
        "body", "mind", "soul", "karma", "color", "glitch", "ether", "blur"
    };

    struct SampleView
    {
        juce::String name;
        std::array<float, waveformSize> peaks{};
        Slices slices;
        int length = 0;
        double seconds = 0;
        uint64_t generation = 0;
    };

    Processor();
    ~Processor() override;
    const juce::String getName() const override { return "Tessel"; }
    void prepareToPlay(double, int) override;
    void releaseResources() override { capture.finish(); }
    void reset() override { engine.reset(); }
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 7.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;
    bool restoreState(const void*, int);

    struct SampleImport
    {
        juce::Result status;
        std::shared_ptr<Asset> sample;
        bool useGridIfUnsegmented = false;
    };
    static constexpr int maxFileSize = 192 * 1024 * 1024;
    static constexpr int maxStateSize = maxFileSize + 1024 * 1024;
    static SampleImport readSampleFile(const juce::File&);
    static SampleImport readBundledSample();
    static constexpr auto bundledSampleName = "tesselate-me.wav";
    juce::Result acceptSample(SampleImport);
    juce::Result loadSample(const juce::File&);
    juce::Result loadDemoSample();
    SampleView sampleView();
    std::array<float, waveformSize> zoomPeaks(int first, int last) const;
    enum class SliceEdit { insert, move, remove };
    bool editSlice(uint64_t generation, SliceEdit action, int marker, int frame, bool snap);
    void setManualSlicesEnabled(bool enabled);
    static juce::String stepControlId(int step, int control);
    bool stepHasOverrides(int step) const;
    float value(const char*) const;
    void setValue(const juce::String&, float);
    void togglePinnedNote(int note);
    void clearPinnedNotes();
    std::array<std::atomic<bool>, 128> pinnedNotes{}, heldNotes{}, soundingNotes{};
    void enqueueUpdate(std::function<void()>);
    void learnMacro(int index) { learning.store(index, std::memory_order_relaxed); }
    int learningMacro() const { return learning.load(std::memory_order_relaxed); }
    int macroController(int index) const { return bindings[static_cast<size_t>(index)].load(std::memory_order_relaxed); }
    void clearMacroController(int index);
    static juce::String stepId(int i) { return "step" + juce::String(i + 1); }

    PerformanceCapture capture;
    State parameters;
    juce::MidiKeyboardState keyboard;
    std::atomic<bool> preview{false}, panicPending{false};
    std::atomic<unsigned> midiActivity{0};
    std::atomic<int> audition{-1};
    std::atomic<int> activeStep{-1}, activeSlice{-1}, patternSteps{16};
    static constexpr std::array<int, 10> cycleLengths{16, 3, 5, 6, 7, 8, 9, 12, 15, 0};
    std::atomic<float> peak{0};
    std::atomic<float> effectiveTempo{120.0f};

private:
    struct Asset
    {
        Sample audio;
        SampleView view;
        std::array<Slices, 4> maps;
        mutable juce::SpinLock manualLock;
        mutable Slices manual;
        juce::MemoryBlock encoded;
    };

    static State::ParameterLayout layout();
    static std::shared_ptr<Asset> decode(juce::MemoryBlock, juce::String);
    void replaceSample(std::shared_ptr<Asset>);
    int selectedMap() const;
    Settings settings() const;
    void receiveController(const juce::MidiMessage&, Settings&);
    void timerCallback() override;
    static constexpr std::array<float Settings::*, 8> macroFields{
        &Settings::body, &Settings::mind, &Settings::soul, &Settings::karma,
        &Settings::color, &Settings::glitch, &Settings::ether, &Settings::blur
    };
    std::array<std::atomic<int>, 8> bindings, pendingValues;
    std::array<juce::RangedAudioParameter*, 8> macroParameters{};
    std::array<std::atomic<float>*, 8> overParameters{};
    std::array<std::array<std::atomic<float>*, 3>, 8> detailParameters{};
    std::atomic<float>* velocityParameter = nullptr;
    std::atomic<int> learning{-1};

    std::unordered_map<std::string_view, std::atomic<float>*> cachedValues;
    std::array<std::atomic<float>*, 16> stepParameters{};
    std::array<std::array<std::atomic<float>*, 5>, 16> stepControls{};
    uint64_t sampleGeneration = 0;
    std::mutex sampleMutex;
    std::shared_ptr<const Asset> published;
    std::shared_ptr<Asset> asset;
    bool sampleChanged = false;
    Engine engine;
    Slices renderManual;
    double deviceRate = 48000, expectedPpq = 0.0, previousDivision = 0.0, previousBar = 0.0;
    int previousCycle = 16;
    bool hostPlaying = false;
    int lastAudition = -1;
    std::unique_ptr<juce::ThreadPool> updateJobs;
};
}
