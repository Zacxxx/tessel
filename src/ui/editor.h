#pragma once

#include <JuceHeader.h>
#include "../audio/processor.h"
#include "../update/releases.h"

namespace tessel
{
class Editor final : public juce::AudioProcessorEditor,
                     private juce::Timer,
                     private juce::KeyListener,
                     public juce::FileDragAndDropTarget
{
public:
    explicit Editor(Processor&);
    ~Editor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    bool isInterestedInFileDrag(const juce::StringArray&) override;
    void fileDragEnter(const juce::StringArray&, int, int) override;
    void fileDragExit(const juce::StringArray&) override;
    void filesDropped(const juce::StringArray&, int, int) override;

private:
    class Skin final : public juce::LookAndFeel_V4
    {
    public:
        Skin();
        juce::Font getTextButtonFont(juce::TextButton&, int) override;
        juce::Font getComboBoxFont(juce::ComboBox&) override;
        void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
        void drawComboBox(juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
        void drawRotarySlider(juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    };

    static constexpr int designWidth = 1080, designHeight = 750, lowerOffset = 50;
    using SliderAttachment = Processor::State::SliderAttachment;
    using ComboAttachment = Processor::State::ComboBoxAttachment;
    using ButtonAttachment = Processor::State::ButtonAttachment;

    void bind(juce::Slider&, const char*, const juce::String&, bool);
    void bind(juce::ComboBox&, const char*);
    void bind(juce::TextButton&, const juce::String&);
    void timerCallback() override;
    void drawWave(juce::Graphics&);
    void openSample();
    void showSamples();
    void checkUpdates(bool manual);
    void showUpdateMenu();
    void downloadUpdate(bool install, bool automatic = false);
    void restartStandaloneAfterUpdate();
    juce::File updateTarget() const;
    void importSample(const juce::File&);
    void bindBurnKnob(juce::Slider&);
    void drawBurn(juce::Graphics&, float) const;
    void handleLoad(juce::Result);
    void setupPerformanceControls();
    void savePerformancePreferences();
    void showDeviceSettings();
    bool toggleFullscreen();
    juce::AffineTransform designTransform() const;
    void showPresetMenu();
    void showMidiLearn(int, juce::Component&);
    void applyFactoryPreset(int);
    void openPreset(bool saving);
    void tapTempo();
    void changeKeyboardOctave(int);
    void releaseComputerKeys(bool all);
    void stopNotes();
    bool keyPressed(const juce::KeyPress&, juce::Component*) override;
    bool keyStateChanged(bool, juce::Component*) override;

    Processor& processor;
    Skin skin;
    juce::Image appIcon;
    juce::Component::SafePointer<juce::DocumentWindow> shortcutWindow;
    juce::TooltipWindow tips{this, 600};
    juce::MidiKeyboardComponent keyboard{processor.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard};
    std::array<juce::Slider, 8> macros;
    std::array<juce::Slider, 9> synth;
    juce::Slider bpm, swing, gate;
    juce::ComboBox mode, order, division, octave, slice, playMode, cycle, key, scaleSelector, chord, inversion, sampleRoot, filter;
    juce::TextButton perfect{"Perfect Note"}, update{"Updates"};
    juce::TextButton play{"Play"}, arp{"ARP"}, sync{"Host sync"}, open{"Import audio"}, demo{"Samples"};
    juce::TextButton latch{"Latch"}, presets{"Presets"}, devices{"Audio / MIDI"}, fullscreen{"Fullscreen"}, panic{"Panic"},
        typing{"Keys"}, layout{"QWERTY"}, lower{"-"}, higher{"+"}, tap{"Tap"};
    std::array<juce::TextButton, 16> steps;
    std::vector<std::unique_ptr<SliderAttachment>> sliderBindings;
    std::vector<std::unique_ptr<ComboAttachment>> comboBindings;
    std::vector<std::unique_ptr<ButtonAttachment>> buttonBindings;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<juce::ParameterAttachment> glitchBinding, burnBinding;
    juce::ThreadPool imports{1};
    updates::Release release;
    bool releaseBusy = false, releaseInstalled = false;
    double nextReleaseCheck = juce::Time::getMillisecondCounterHiRes() + 3500.0;
    Processor::SampleView sample;
    juce::String feedback, presetName{"Session"};
    std::array<int, 16> computerNotes{};
    std::array<double, 4> tapIntervals{};
    double previousTap = 0.0;
    int tapCount = 0, keyboardOctave = 4, windowedWidth = designWidth, windowedTitleHeight = 0;
    unsigned lastMidiActivity = 0;
    float meter = 0, midiMeter = 0, shownGlitch = 0, shownBurn = 0;
    bool dragging = false, standalone = false, fullscreenRequested = false, loadingSample = false, editingBurn = false, updatingBurn = false;
};
}
