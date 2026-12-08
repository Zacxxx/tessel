#pragma once

#include <JuceHeader.h>
#include "../audio/processor.h"
#include "../update/releases.h"

namespace tessel
{
juce::Font editorFont(float size);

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
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool isInterestedInFileDrag(const juce::StringArray&) override;
    void fileDragEnter(const juce::StringArray&, int, int) override;
    void fileDragExit(const juce::StringArray&) override;
    void filesDropped(const juce::StringArray&, int, int) override;

private:
    class Skin final : public juce::LookAndFeel_V4
    {
    public:
        Skin();
        juce::Button* createDocumentWindowButton(int) override;
        juce::Font getTextButtonFont(juce::TextButton&, int) override;
        juce::Font getComboBoxFont(juce::ComboBox&) override;
        juce::Font getPopupMenuFont() override;
        juce::Font getLabelFont(juce::Label&) override;
        void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
        void drawPopupMenuItemWithOptions(juce::Graphics&, const juce::Rectangle<int>&, bool,
                                         const juce::PopupMenu::Item&, const juce::PopupMenu::Options&) override;
        void drawComboBox(juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
        void drawRotarySlider(juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    };

    class StepButton final : public juce::TextButton
    {
    public:
        std::function<void()> edit;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseUp(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
    };

    class ExportButton final : public juce::TextButton
    {
    public:
        using juce::TextButton::TextButton;
        std::function<void()> exportDrag;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseUp(const juce::MouseEvent&) override;
    private:
        bool dragged = false;
    };

    class PerformanceKeyboard final : public juce::MidiKeyboardComponent
    {
    public:
        explicit PerformanceKeyboard(Processor& p)
            : juce::MidiKeyboardComponent(p.keyboard, horizontalKeyboard), processor(p) {}
        bool mouseDownOnKey(int, const juce::MouseEvent&) override;
        bool mouseDraggedToKey(int, const juce::MouseEvent&) override;
        void drawWhiteNote(int, juce::Graphics&, juce::Rectangle<float>, bool, bool, juce::Colour, juce::Colour) override;
        void drawBlackNote(int, juce::Graphics&, juce::Rectangle<float>, bool, bool, juce::Colour) override;
    private:
        void mark(int, juce::Graphics&, juce::Rectangle<float>);
        Processor& processor;
    };

    static constexpr int designWidth = 1080, designHeight = 716, lowerOffset = 48;
    using SliderAttachment = Processor::State::SliderAttachment;
    using ComboAttachment = Processor::State::ComboBoxAttachment;
    using ButtonAttachment = Processor::State::ButtonAttachment;

    void bind(juce::Slider&, const char*, const juce::String&, bool);
    void bind(juce::ComboBox&, const char*);
    void bind(juce::TextButton&, const juce::String&);
    void timerCallback() override;
    void drawWave(juce::Graphics&);
    void showStepDetails(int);
    void refreshSampleView();
    void setWaveViewport(int first, int frames);
    void zoomWave(double amount, float anchor);
    juce::Point<int> wavePoint(const juce::MouseEvent&) const;
    int waveFrame(int x) const;
    int findMarker(int x) const;
    void setupCapture();
    void refreshCapture();
    void toggleCapture(PerformanceCapture::Mode);
    void dragCapture(ExportButton&, const juce::File&);
    void saveCapture(const juce::File&);
    void openSample();
    void showSamples();
    void checkUpdates(bool manual);
    void showUpdateMenu();
    void downloadUpdate(bool install, bool automatic = false);
    void restartStandaloneAfterUpdate();
    juce::File updateTarget() const;
    void importSample(const juce::File&);
    void queueSampleImport(juce::String name, std::function<Processor::SampleImport()> read);
    void bindExtendedKnob(size_t);
    void showMacroDetails(size_t);
    void showConfigMenu();
    void drawBurn(juce::Graphics&, int index, int center, float heat) const;
    void showTempoMenu();
    void refreshTurtle();
    void chooseTurtle();
    static juce::File turtleImageFile();
    void showFilterSettings();
    void showVoiceSettings();
    void openSettingsPanel(std::unique_ptr<juce::Component>, juce::Component& anchor);
    void handleLoad(juce::Result);
    void setupPerformanceControls();
    void savePerformancePreferences();
    void showDeviceSettings();
    bool toggleFullscreen();
    void detachWindowControls();
    void positionFullscreenButton();
    juce::AffineTransform designTransform() const;
    void showPresetMenu();
    void applyFactoryPreset(int);
    static juce::String applyFactoryPresetTo(Processor&, int);
    void loadPreset(const juce::File&);
    void saveYourPreset();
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
    std::unique_ptr<juce::Component> macroPanelContent;
    std::unique_ptr<juce::CallOutBox> macroPanel;
    juce::TooltipWindow tips{this, 600};
    PerformanceKeyboard keyboard{processor};
    std::array<juce::Slider, 8> macros;
    std::array<juce::Slider, 10> synth;
    std::array<juce::TextButton, 8> macroButtons;
    juce::Slider bpm, swing, gate;
    juce::ComboBox mode, order, division, octave, slice, playMode, cycle, key, scaleSelector, chord, inversion, sampleRoot, filter;
    juce::TextButton perfect{"Perfect Note"}, update{"Config"}, windowFullscreen, headerFullscreen;
    juce::TextButton play, stop, arp{"ARP"}, open{"Import audio"}, demo{"Samples"};
    juce::TextButton latch{"Latch"}, presets{"Presets"}, panic{},
        typing{"Keys"}, layout{"QWERTY"}, lower{"-"}, higher{"+"}, tap{};
    StepButton voiceSettings;
    juce::TextButton captureButton{"Capture"}, cycleCapture{"1 cycle"};
    int captureCycles = 1;
    ExportButton dragMidi{"Drag MIDI"}, dragWav{"Drag WAV"};
    juce::File capturedMidi, capturedWav;
    juce::String captureMessage;
    bool writingCapture = false;
    std::array<StepButton, 16> steps;
    juce::TextButton editSlices{"Edit"}, snapSlices{"Snap"}, zoomOut{"-"}, zoomIn{"+"}, zoomFit{"Fit"};
    juce::Slider sliceFade, sliceBlur;
    int waveFirst = 0, waveFrames = 0, draggingMarker = -1;
    std::array<float, Processor::waveformSize> wavePeaks{};
    std::vector<std::unique_ptr<SliderAttachment>> sliderBindings;
    std::vector<std::unique_ptr<ComboAttachment>> comboBindings;
    std::vector<std::unique_ptr<ButtonAttachment>> buttonBindings;
    std::unique_ptr<juce::FileChooser> chooser;
    struct ExtendedKnob
    {
        std::unique_ptr<juce::ParameterAttachment> main, extension;
        float value = 0, over = 0;
        bool dragging = false, writing = false;
    };
    std::array<ExtendedKnob, 8> extended;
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
    float meter = 0, midiMeter = 0;
    bool dragging = false, standalone = false, fullscreenRequested = false, loadingSample = false;
};
}
