#include "editor.h"
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

namespace tessel
{
namespace
{
constexpr auto qwerty = "awsedftgyhujkolp";
constexpr auto azerty = "qzsedftgyhujkolp";
}

void Editor::bindExtendedKnob(size_t index)
{
    auto& knob = macros[index];
    auto& state = extended[index];
    auto& base = *processor.parameters.getParameter(Processor::macroIds[index]);
    auto& over = *processor.parameters.getParameter(index == 5 ? "burn" : juce::String(Processor::macroIds[index]) + "_over");
    knob.getProperties().set("macro", true);
    knob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    knob.setRange(0.0, 2.0, 0.01);
    knob.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    knob.setMouseDragSensitivity(320);
    knob.setDoubleClickReturnValue(true, base.convertFrom0to1(base.getDefaultValue()));
    knob.setTitle(base.getName(32));
    knob.setTooltip(base.getName(32) + " / Go past 100% for extra intensity");
    knob.textFromValueFunction = [](double value) { return juce::String(juce::roundToInt(value * 100)) + "%"; };
    addAndMakeVisible(knob);

    const auto refresh = [&knob, &state]
    {
        if (!state.writing)
            knob.setValue(state.over > 0.0f ? 1.0 + state.over : state.value, juce::dontSendNotification);
    };
    state.main = std::make_unique<juce::ParameterAttachment>(base, [&state, refresh](float value)
    {
        state.value = value;
        refresh();
    }, nullptr);
    state.extension = std::make_unique<juce::ParameterAttachment>(over, [&state, refresh](float value)
    {
        state.over = value;
        refresh();
    }, nullptr);
    state.main->sendInitialUpdate();
    state.extension->sendInitialUpdate();
    knob.onDragStart = [&state]
    {
        state.dragging = true;
        state.main->beginGesture();
        state.extension->beginGesture();
    };
    knob.onValueChange = [&knob, &state]
    {
        juce::ScopedValueSetter<bool> guard(state.writing, true);
        const float amount = static_cast<float>(knob.getValue());
        const float main = std::min(amount, 1.0f);
        const float extension = std::max(0.0f, amount - 1.0f);
        if (state.dragging)
        {
            state.main->setValueAsPartOfGesture(main);
            state.extension->setValueAsPartOfGesture(extension);
        }
        else
        {
            state.main->setValueAsCompleteGesture(main);
            state.extension->setValueAsCompleteGesture(extension);
        }
    };
    knob.onDragEnd = [&state]
    {
        state.dragging = false;
        state.main->endGesture();
        state.extension->endGesture();
    };
}

void Editor::drawBurn(juce::Graphics& g, int index, int center, float heat) const
{
    constexpr std::array<int, 15> sparks{11, 5, 21, 28, 12, 31, 26, 19, 3, 14, 33, 22, 6, 9, 17};
    const int clock = static_cast<int>(juce::Time::getMillisecondCounter() % 60000) / 55;
    constexpr std::array<unsigned, 8> colors{0xffb77c48, 0xff8071c4, 0xff489783, 0xff6a86bc,
                                               0xffbc6387, 0xffcf6745, 0xff558ba4, 0xff899b61};
    const auto ember = juce::Colour(colors[static_cast<size_t>(index)]);
    const int visible = 2 + juce::roundToInt(heat * 13);
    for (int i = 0; i < visible; ++i)
    {
        const auto seed = sparks[static_cast<size_t>(i)];
        const int life = (clock * (1 + index % 2) + seed + index * 7) % 18;
        const int side = i % 2 == 0 ? -1 : 1;
        const int x = center + side * (30 + (seed * (index + 1)) % 15 + life / 3);
        const int y = 327 - life * 3 - seed % 6;
        const int size = 2 + seed % 3;
        const auto color = i % 3 == 0 ? ember.brighter(.22f) : ember;
        g.setColour(color.withAlpha((.16f + .70f * heat) * (1.0f - life / 22.0f)));
        g.fillRect(x, y, size, size);
    }
}

void Editor::importSample(const juce::File& file)
{
    queueSampleImport(file.getFileName(), [file] { return Processor::readSampleFile(file); });
}

void Editor::queueSampleImport(juce::String name, std::function<Processor::SampleImport()> read)
{
    if (loadingSample)
        return;
    loadingSample = true;
    feedback = "Reading and slicing " + name;
    open.setEnabled(false);
    demo.setEnabled(false);
    imports.addJob([read = std::move(read), editor = juce::Component::SafePointer<Editor>(this)]
    {
        auto prepared = read();
        juce::MessageManager::callAsync([editor, prepared = std::move(prepared)]() mutable
        {
            if (editor)
            {
                editor->loadingSample = false;
                editor->open.setEnabled(true);
                editor->demo.setEnabled(true);
                editor->handleLoad(editor->processor.acceptSample(std::move(prepared)));
            }
        });
    });
}

bool Editor::PerformanceKeyboard::mouseDownOnKey(int note, const juce::MouseEvent& event)
{
    if (!event.mods.isPopupMenu())
        return true;
    processor.togglePinnedNote(note);
    repaint();
    return false;
}

bool Editor::PerformanceKeyboard::mouseDraggedToKey(int, const juce::MouseEvent& event)
{
    return !event.mods.isPopupMenu();
}

void Editor::PerformanceKeyboard::mark(int note, juce::Graphics& g, juce::Rectangle<float> area)
{
    const auto index = static_cast<size_t>(note);
    const bool pinned = processor.pinnedNotes[index].load(std::memory_order_relaxed)
                        && processor.value("arp") > 0.5f;
    const bool held = processor.heldNotes[index].load(std::memory_order_relaxed);
    const bool sounding = processor.soundingNotes[index].load(std::memory_order_relaxed);
    if (!pinned && !held && !sounding)
        return;

    g.setColour(sounding ? juce::Colour(0xffda785b).withAlpha(.62f) : juce::Colour(0xff98ae82).withAlpha(.55f));
    g.fillRect(area.reduced(1.0f));
    if (pinned)
    {
        g.setColour(juce::Colour(0xff3d6348));
        g.fillRect(area.getCentreX() - 3.0f, area.getBottom() - 8.0f, 6.0f, 4.0f);
    }
}

void Editor::PerformanceKeyboard::drawWhiteNote(int note, juce::Graphics& g, juce::Rectangle<float> area,
                                                bool down, bool over, juce::Colour line, juce::Colour text)
{
    MidiKeyboardComponent::drawWhiteNote(note, g, area, down, over, line, text);
    mark(note, g, area);
}

void Editor::PerformanceKeyboard::drawBlackNote(int note, juce::Graphics& g, juce::Rectangle<float> area,
                                                bool down, bool over, juce::Colour color)
{
    MidiKeyboardComponent::drawBlackNote(note, g, area, down, over, color);
    mark(note, g, area);
}

namespace
{
class SettingsPanel final : public juce::Component
{
public:
    SettingsPanel(Processor::State& state, const juce::String& heading)
        : parameters(state)
    {
        title.setText(heading, juce::dontSendNotification);
        title.setFont(editorFont(17.0f));
        title.setBounds(14, 8, 298, 26);
        addAndMakeVisible(title);
        updateHeight();
    }

    void addSlider(const char* parameterId, const char* text, const char* units = "")
    {
        auto& control = addLabel(text);
        auto slider = std::make_unique<juce::Slider>(juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight);
        slider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 65, 24);
        slider->setTextValueSuffix(units);
        slider->setBounds(147, rowY(), 163, 26);
        addAndMakeVisible(*slider);
        control.slider = std::move(slider);
        control.sliderBinding = std::make_unique<Processor::State::SliderAttachment>(parameters, parameterId, *control.slider);
        updateHeight();
    }

    void addToggle(const char* parameterId, const char* text)
    {
        auto& control = addLabel(text);
        control.toggle = std::make_unique<juce::ToggleButton>();
        control.toggle->setBounds(147, rowY(), 40, 26);
        addAndMakeVisible(*control.toggle);
        control.toggleBinding = std::make_unique<Processor::State::ButtonAttachment>(parameters, parameterId, *control.toggle);
        updateHeight();
    }

    void addChoice(const char* parameterId, const char* text)
    {
        auto& control = addLabel(text);
        control.choice = std::make_unique<juce::ComboBox>();
        const auto* const parameter = static_cast<const juce::AudioParameterChoice*>(parameters.getParameter(parameterId));
        control.choice->addItemList(parameter->choices, 1);
        control.choice->setBounds(147, rowY(), 163, 26);
        addAndMakeVisible(*control.choice);
        control.choiceBinding = std::make_unique<Processor::State::ComboBoxAttachment>(parameters, parameterId, *control.choice);
        updateHeight();
    }

private:
    struct Row
    {
        juce::Label label;
        std::unique_ptr<juce::Slider> slider;
        std::unique_ptr<juce::ToggleButton> toggle;
        std::unique_ptr<juce::ComboBox> choice;
        std::unique_ptr<Processor::State::SliderAttachment> sliderBinding;
        std::unique_ptr<Processor::State::ButtonAttachment> toggleBinding;
        std::unique_ptr<Processor::State::ComboBoxAttachment> choiceBinding;
    };

    Row& addLabel(const char* text)
    {
        auto& row = *rows.emplace_back(std::make_unique<Row>());
        row.label.setText(text, juce::dontSendNotification);
        row.label.setBounds(14, rowY(), 130, 26);
        addAndMakeVisible(row.label);
        return row;
    }

    int rowY() const { return 7 + 34 * static_cast<int>(rows.size()); }
    void updateHeight() { setSize(324, 45 + 34 * static_cast<int>(rows.size())); }

    Processor::State& parameters;
    juce::Label title;
    std::vector<std::unique_ptr<Row>> rows;
};
}

void Editor::openSettingsPanel(std::unique_ptr<juce::Component> content, juce::Component& anchor)
{
    macroPanel.reset();
    macroPanelContent = std::move(content);
    macroPanel = std::make_unique<juce::CallOutBox>(*macroPanelContent,
        getLocalArea(&anchor, anchor.getLocalBounds()), this);
    macroPanel->setAlpha(.28f);
    macroPanel->setVisible(true);
    macroPanel->enterModalState(true);
    juce::Desktop::getInstance().getAnimator().animateComponent(
        macroPanel.get(), macroPanel->getBounds(), 1.0f, 140, false, 1.0, 0.0);
}

void Editor::showMacroDetails(size_t index)
{
    const auto label = processor.parameters.getParameter(Processor::macroIds[index])->getName(30);
    auto panel = std::make_unique<SettingsPanel>(processor.parameters, label + " settings");
    if (index == 5)
        panel->addChoice("glitch_style", "Glitch mode");
    if (index == 7)
        panel->addChoice("blur_style", "Blur mode");
    for (const auto& control : macroControls[index])
        panel->addSlider(control.id, control.name);
    openSettingsPanel(std::move(panel), macroButtons[index]);
}

void Editor::showFilterSettings()
{
    auto panel = std::make_unique<SettingsPanel>(processor.parameters, "Filter settings");
    panel->addChoice("filter", "Shape");
    panel->addSlider("cutoff", "Cutoff", " Hz");
    panel->addSlider("resonance", "Resonance");
    openSettingsPanel(std::move(panel), filter);
}

void Editor::showVoiceSettings()
{
    auto panel = std::make_unique<SettingsPanel>(processor.parameters, "Voice settings");
    panel->addSlider("voices", "Voice limit");
    panel->addToggle("legato", "Mono legato");
    panel->addSlider("glide", "Mono glide", " s");
    panel->addToggle("glide_always", "Detached glide");
    openSettingsPanel(std::move(panel), voiceSettings);
}

void Editor::setupPerformanceControls()
{
    const auto* holder = juce::StandalonePluginHolder::getInstance();
    const auto* preferences = holder ? holder->settings.get() : nullptr;
    standalone = holder != nullptr;
    computerNotes.fill(-1);
    keyboard.clearKeyMappings();
    setWantsKeyboardFocus(true);
    addKeyListener(this);

    bind(latch, "latch");
    latch.setButtonText({});
    latch.setTitle("Latch");
    latch.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff465d4d));
    latch.getProperties().set("icon", "latch");
    latch.setTooltip("Hold the arp chord until the next chord or Panic");
    for (auto* button : {&presets, &panic, &tap})
        addAndMakeVisible(*button);
    addChildComponent(headerFullscreen);
    headerFullscreen.getProperties().set("icon", "fullscreen");
    windowFullscreen.getProperties().set("icon", "fullscreen");
    tap.getProperties().set("icon", "tap");
    panic.getProperties().set("icon", "panic");
    typing.setClickingTogglesState(true);
    typing.setToggleState(preferences ? preferences->getBoolValue("typingKeys", true) : standalone,
                          juce::dontSendNotification);
    typing.setTooltip("Play using the computer keyboard while Tessel has focus");
    typing.onClick = [this]
    {
        releaseComputerKeys(true);
        if (typing.getToggleState())
            grabKeyboardFocus();
    };

    layout.setClickingTogglesState(true);
    layout.setToggleState(preferences && preferences->getBoolValue("azerty", false),
                          juce::dontSendNotification);
    layout.setButtonText(layout.getToggleState() ? "AZERTY" : "QWERTY");
    layout.setColour(juce::TextButton::buttonOnColourId, skin.findColour(juce::TextButton::buttonColourId));
    layout.setColour(juce::TextButton::textColourOnId, skin.findColour(juce::TextButton::textColourOffId));
    layout.setTooltip("Switch between QWERTY and AZERTY keyboard layouts");
    layout.onClick = [this]
    {
        releaseComputerKeys(true);
        layout.setButtonText(layout.getToggleState() ? "AZERTY" : "QWERTY");
        grabKeyboardFocus();
    };

    lower.setTooltip("Lower the computer keyboard by one octave");
    higher.setTooltip("Raise the computer keyboard by one octave");
    lower.onClick = [this] { changeKeyboardOctave(-1); };
    higher.onClick = [this] { changeKeyboardOctave(1); };
    presets.onClick = [this] { showPresetMenu(); };
    headerFullscreen.setTooltip("Exit fullscreen (Esc)");
    windowFullscreen.setTitle("Fullscreen");
    windowFullscreen.setTooltip("Enter fullscreen (F11)");
    headerFullscreen.setTitle("Exit fullscreen");
    headerFullscreen.onClick = windowFullscreen.onClick = [this] { toggleFullscreen(); };
    panic.setTooltip("Stop all voices, audition, arpeggiation and delay tails");
    panic.onClick = [this] { stopNotes(); };
    tap.setTooltip("Tap twice or more to set the internal tempo");
    tap.onClick = [this] { tapTempo(); };

    if (preferences)
    {
        keyboardOctave = std::clamp(preferences->getIntValue("keyOctave", 4), 1, 7);
        keyboard.setAvailableRange(keyboardOctave * 12, keyboardOctave * 12 + 36);
        const int width = std::clamp(preferences->getIntValue("editorWidth", 1080), 864, 2160);
        setSize(width, juce::roundToInt(width * static_cast<double>(designHeight) / designWidth));
    }
    if (standalone)
        juce::MessageManager::callAsync([editor = juce::Component::SafePointer<Editor>(this)]
        {
            if (editor && editor->isShowing())
                editor->grabKeyboardFocus();
        });
}

void Editor::savePerformancePreferences()
{
    if (auto* holder = juce::StandalonePluginHolder::getInstance())
        if (auto* preferences = holder->settings.get())
        {
            preferences->setValue("typingKeys", typing.getToggleState());
            preferences->setValue("azerty", layout.getToggleState());
            preferences->setValue("keyOctave", keyboardOctave);
            preferences->setValue("editorWidth", fullscreenRequested ? windowedWidth : getWidth());
        }
}

void Editor::showDeviceSettings()
{
    releaseComputerKeys(true);
    if (auto* holder = juce::StandalonePluginHolder::getInstance())
        holder->showAudioSettingsDialog();
}

void Editor::parentHierarchyChanged()
{
    auto* window = standalone ? findParentComponentOfClass<juce::DocumentWindow>() : nullptr;
    if (shortcutWindow.getComponent() == window)
        return;

    detachWindowControls();
    shortcutWindow = window;
    if (window != nullptr)
    {
        window->addKeyListener(this);
        window->setLookAndFeel(&skin);
        window->addAndMakeVisible(windowFullscreen);
        positionFullscreenButton();
    }
}

void Editor::detachWindowControls()
{
    auto* window = shortcutWindow.getComponent();
    shortcutWindow = nullptr;
    if (window != nullptr)
    {
        window->removeKeyListener(this);
        window->removeChildComponent(&windowFullscreen);
        window->setLookAndFeel(nullptr);
    }
}

void Editor::positionFullscreenButton()
{
    auto* window = shortcutWindow.getComponent();
    if (window == nullptr || !windowFullscreen.isVisible() || fullscreenRequested)
        return;
    auto* close = window->getCloseButton();
    auto* minimise = window->getMinimiseButton();
    if (close == nullptr || minimise == nullptr)
        return;

    const int height = window->getTitleBarHeight();
    if (height < 8)
        return;
    const auto frame = window->getBorderThickness();
    const int width = height + 4;
    constexpr int gap = 4;
    const juce::Rectangle<int> button(window->getWidth() - frame.getRight() - width - gap,
                                      frame.getTop() + 2, width, height - 4);
    minimise->setBounds(button.translated(-2 * (width + gap), 0));
    windowFullscreen.setBounds(button.translated(-(width + gap), 0));
    close->setBounds(button);
}

bool Editor::toggleFullscreen()
{
    auto* window = shortcutWindow.getComponent();
    if (window == nullptr)
        return false;

    releaseComputerKeys(true);
    fullscreenRequested = !window->isFullScreen();
    if (fullscreenRequested)
    {
        windowedWidth = getWidth();
        windowedTitleHeight = window->getTitleBarHeight();
        getConstrainer()->setFixedAspectRatio(0.0);
        setResizeLimits(1, 1, 16384, 16384);
        window->setFullScreen(true);
        window->setTitleBarHeight(0);
    }
    else
    {
        window->setTitleBarHeight(windowedTitleHeight);
        window->setFullScreen(false);
        getConstrainer()->setFixedAspectRatio(static_cast<double>(designWidth) / designHeight);
        setResizeLimits(864, 573, 2160, 1432);
    }
    headerFullscreen.setVisible(fullscreenRequested);
    windowFullscreen.setVisible(!fullscreenRequested);
    resized();
    grabKeyboardFocus();
    return true;
}

bool Editor::keyPressed(const juce::KeyPress& key, juce::Component* source)
{
    if (key.getKeyCode() == juce::KeyPress::F11Key
        || (key.getKeyCode() == juce::KeyPress::escapeKey && fullscreenRequested))
        return toggleFullscreen();
    if (source != this && !isParentOf(source))
        return false;
    if (key.getKeyCode() == juce::KeyPress::F12Key && standalone)
    {
        stopNotes();
        return true;
    }
    if (!typing.getToggleState() || key.getModifiers().isCtrlDown()
        || key.getModifiers().isAltDown() || key.getModifiers().isCommandDown())
        return false;

    const auto pressed = juce::CharacterFunctions::toLowerCase(key.getTextCharacter());
    const auto* mapping = layout.getToggleState() ? azerty : qwerty;
    for (int i = 0; mapping[i] != '\0'; ++i)
        if (static_cast<juce::juce_wchar>(mapping[i]) == pressed)
        {
            if (computerNotes[static_cast<size_t>(i)] < 0)
            {
                const int midi = 12 * (keyboardOctave + 1) + i;
                computerNotes[static_cast<size_t>(i)] = midi;
                processor.keyboard.noteOn(1, midi, key.getModifiers().isShiftDown() ? 1.0f : 0.80f);
            }
            return true;
        }
    return false;
}

bool Editor::keyStateChanged(bool down, juce::Component*)
{
    if (!down)
        releaseComputerKeys(false);
    return false;
}

void Editor::releaseComputerKeys(bool all)
{
    const auto* mapping = layout.getToggleState() ? azerty : qwerty;
    for (int i = 0; mapping[i] != '\0'; ++i)
    {
        auto& note = computerNotes[static_cast<size_t>(i)];
        if (note >= 0 && (all || !juce::KeyPress::isKeyCurrentlyDown(mapping[i])))
        {
            processor.keyboard.noteOff(1, note, 0.0f);
            note = -1;
        }
    }
}

void Editor::changeKeyboardOctave(int delta)
{
    releaseComputerKeys(true);
    keyboardOctave = std::clamp(keyboardOctave + delta, 1, 7);
    keyboard.setAvailableRange(keyboardOctave * 12, keyboardOctave * 12 + 36);
    grabKeyboardFocus();
}

void Editor::stopNotes()
{
    processor.clearPinnedNotes();
    releaseComputerKeys(true);
    processor.keyboard.allNotesOff(0);
    processor.preview.store(false, std::memory_order_relaxed);
    processor.audition.store(-1, std::memory_order_relaxed);
    processor.panicPending.store(true, std::memory_order_relaxed);
}

void Editor::showTempoMenu()
{
    const bool followsHost = processor.value("sync") > 0.5f;
    juce::PopupMenu menu;
    menu.setLookAndFeel(&skin);
    menu.addItem(1, "Follow DAW tempo and transport", !standalone, followsHost && !standalone);
    menu.addItem(2, "Use internal tempo", true, !followsHost || standalone);
    menu.showMenuAsync(juce::PopupMenu::Options{}.withTargetComponent(&bpm),
                      [editor = juce::Component::SafePointer<Editor>(this)](int selection)
    {
        if (editor && selection > 0)
            editor->processor.setValue("sync", selection == 1 ? 1.0f : 0.0f);
    });
}

void Editor::tapTempo()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const double elapsed = now - previousTap;
    previousTap = now;
    if (elapsed < 220.0 || elapsed > 1500.0)
    {
        tapCount = 0;
        return;
    }
    tapIntervals[static_cast<size_t>(tapCount++ % 4)] = elapsed;
    const int used = std::min(tapCount, 4);
    double total = 0.0;
    for (int i = 0; i < used; ++i)
        total += tapIntervals[static_cast<size_t>(i)];
    processor.setValue("bpm", static_cast<float>(std::clamp(60000.0 * used / total, 40.0, 260.0)));
}

namespace
{
juce::File presetFolder()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Tessel/Presets");
}

constexpr std::array<const char*, 8> factoryNames{
    "Init", "Low Orbit", "Glass Relay", "Folded Keys", "Broken Loop", "Afterglow", "Ember Circuit", "Night Bloom"
};
}

void Editor::showPresetMenu()
{
    const auto folder = presetFolder();
    juce::PopupMenu menu;
    juce::PopupMenu presetsMenu;
    if (folder.createDirectory())
    {
        const auto seeded = folder.getChildFile(".factory-seeded-v1");
        if (!seeded.exists())
        {
            bool complete = true;
            for (size_t i = 0; i < factoryNames.size(); ++i)
            {
                const auto file = folder.getChildFile(juce::String(factoryNames[i]) + ".tessel");
                if (file.exists())
                    continue;
                Processor preset;
                applyFactoryPresetTo(preset, static_cast<int>(i + 1));
                juce::MemoryBlock bytes;
                preset.getStateInformation(bytes);
                complete = file.replaceWithData(bytes.getData(), bytes.getSize()) && complete;
            }
            if (complete)
                seeded.replaceWithText("1");
        }
    }
    auto files = folder.findChildFiles(juce::File::findFiles, false, "*.tessel");
    std::sort(files.begin(), files.end(), [](const auto& a, const auto& b)
    {
        return a.getFileName().compareNatural(b.getFileName()) < 0;
    });
    for (int i = 0; i < files.size(); ++i)
    {
        const auto name = files[i].getFileNameWithoutExtension();
        presetsMenu.addItem(200 + i, name, true, presetName == name);
    }
    if (!files.isEmpty())
        menu.addSubMenu("Your Presets", presetsMenu);
    else
    {
        menu.addSectionHeader("Your Presets");
        for (size_t i = 0; i < factoryNames.size(); ++i)
            menu.addItem(static_cast<int>(i + 1), factoryNames[i]);
    }
    menu.addSeparator();
    menu.addItem(100, "Save to Your Presets...");
    menu.addItem(101, "Open preset file...");
    menu.addItem(102, "Export preset...");
    menu.setLookAndFeel(&skin);
    menu.showMenuAsync(juce::PopupMenu::Options{}.withTargetComponent(&presets),
                       [editor = juce::Component::SafePointer<Editor>(this), files](int choice)
    {
        if (!editor || choice == 0)
            return;
        if (choice >= 200 && choice - 200 < files.size())
            editor->loadPreset(files[choice - 200]);
        else if (choice == 100)
            editor->saveYourPreset();
        else if (choice == 101 || choice == 102)
            editor->openPreset(choice == 102);
        else if (choice >= 1 && choice <= static_cast<int>(factoryNames.size()))
            editor->applyFactoryPreset(choice);
    });
}

void Editor::loadPreset(const juce::File& file)
{
    juce::MemoryBlock bytes;
    const bool loaded = file.getSize() > 0 && file.getSize() <= Processor::maxStateSize
        && file.loadFileAsData(bytes) && processor.restoreState(bytes.getData(), static_cast<int>(bytes.getSize()));
    if (loaded)
    {
        stopNotes();
        presetName = file.getFileNameWithoutExtension();
    }
    handleLoad(loaded ? juce::Result::ok() : juce::Result::fail("Could not read this preset"));
}

void Editor::saveYourPreset()
{
    const auto folder = presetFolder();
    if (!folder.createDirectory())
    {
        handleLoad(juce::Result::fail("Could not create Your Presets"));
        return;
    }
    auto dialog = std::make_unique<juce::AlertWindow>("Save preset", "Choose a name for Your Presets",
                                                  juce::MessageBoxIconType::NoIcon, this);
    dialog->addTextEditor("name", presetName == "Session" ? "New preset" : presetName, "Name");
    dialog->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    dialog->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    auto* window = dialog.release();
    window->enterModalState(true, juce::ModalCallbackFunction::create(
        [editor = juce::Component::SafePointer<Editor>(this), window, folder](int result)
    {
        if (!editor || result != 1)
            return;
        const auto name = juce::File::createLegalFileName(window->getTextEditorContents("name").trim());
        if (name.isEmpty())
            return;
        const auto file = folder.getNonexistentChildFile(name, ".tessel", true);
        juce::MemoryBlock state;
        editor->processor.getStateInformation(state);
        if (file.replaceWithData(state.getData(), state.getSize()))
        {
            editor->presetName = file.getFileNameWithoutExtension();
            editor->handleLoad(juce::Result::ok());
        }
        else
            editor->handleLoad(juce::Result::fail("Could not write this preset"));
    }), true);
    if (auto* field = window->getTextEditor("name"))
    {
        field->grabKeyboardFocus();
        field->selectAll();
    }
}

void Editor::showMidiLearn(int index, juce::Component& macro)
{
    juce::PopupMenu menu;
    menu.setLookAndFeel(&skin);
    menu.addItem(4, "Macro settings");
    const int address = processor.macroController(index);
    const bool waiting = processor.learningMacro() == index;
    menu.addItem(1, waiting ? "Cancel MIDI learn" : "Learn MIDI CC");
    if (address >= 0)
    {
        menu.addItem(2, "CC " + juce::String(address % 128) + " / Channel " + juce::String(address / 128 + 1), false);
        menu.addItem(3, "Clear mapping");
    }
    menu.showMenuAsync(juce::PopupMenu::Options{}.withTargetComponent(&macro),
                       [editor = juce::Component::SafePointer<Editor>(this), index, waiting](int choice)
    {
        if (!editor)
            return;
        if (choice == 1)
            editor->processor.learnMacro(waiting ? -1 : index);
        else if (choice == 4)
            editor->showMacroDetails(static_cast<size_t>(index));
        else if (choice == 3)
            editor->processor.clearMacroController(index);
    });
}

void Editor::applyFactoryPreset(int choice)
{
    stopNotes();
    presetName = applyFactoryPresetTo(processor, choice);
    repaint();
}

juce::String Editor::applyFactoryPresetTo(Processor& processor, int choice)
{
    juce::String presetName;
    processor.learnMacro(-1);
    for (auto* parameter : processor.getParameters())
    {
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->getDefaultValue());
        parameter->endChangeGesture();
    }
    using Value = std::pair<const char*, float>;
    const auto apply = [&processor](std::initializer_list<Value> values)
    {
        for (const auto& [id, value] : values)
            processor.setValue(id, value);
    };
    switch (choice)
    {
        case 2:
            presetName = "Low Orbit";
            apply({{"body", .74f}, {"color", .37f}, {"cutoff", 2400}, {"soul", .42f},
                   {"attack", .024f}, {"ether", .38f}, {"glitch", .10f}, {"order", 2}});
            break;
        case 3:
            presetName = "Glass Relay";
            apply({{"mode", 1}, {"mind", .41f}, {"color", .63f}, {"glitch", .30f},
                   {"sustain", .26f}, {"ether", .40f}, {"octave", 2}, {"division", 3}});
            break;
        case 4:
            presetName = "Folded Keys";
            apply({{"mode", 2}, {"arp", 0}, {"body", .60f}, {"soul", .54f},
                   {"blur", .31f}, {"ether", .37f}, {"attack", .002f}, {"release", .66f}});
            break;
        case 5:
            presetName = "Broken Loop";
            if (processor.sampleView().length == 0)
                processor.loadDemoSample();
            apply({{"mode", 3}, {"glitch", .65f}, {"karma", .38f},
                   {"ether", .27f}, {"swing", .24f}, {"gate", .83f}, {"octave", 0}});
            break;
        case 6:
            presetName = "Afterglow";
            apply({{"mode", 4}, {"playmode", chords}, {"perfect", 1}, {"scale", 2}, {"inversion", 1},
                   {"attack", .036f}, {"ether", .38f}, {"body", .22f}, {"cycle", 7}, {"division", 2}});
            break;
        case 7:
            presetName = "Ember Circuit";
            apply({{"mode", 5}, {"playmode", chromatic}, {"order", 5}, {"cycle", 4}, {"division", 13},
                   {"glitch", 1}, {"burn", .48f}, {"filter", bandPass}, {"cutoff", 2050}, {"resonance", .22f}});
            break;
        case 8:
            presetName = "Night Bloom";
            apply({{"mode", 6}, {"perfect", 1}, {"key", 9}, {"scale", 6}, {"arp", 0}, {"filter", lowPass},
                   {"cutoff", 3100}, {"soul", .73f}, {"ether", .48f}, {"blur", .32f}, {"attack", .052f}});
            break;
        default:
            presetName = "Init";
            break;
    }
    return presetName;
}

void Editor::openPreset(bool saving)
{
    const auto folder = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
    const auto suggested = saving ? folder.getChildFile(presetName + ".tessel") : folder;
    chooser = std::make_unique<juce::FileChooser>(saving ? "Save Tessel preset" : "Open Tessel preset",
                                                  suggested, "*.tessel");
    const auto modeFlags = saving ? juce::FileBrowserComponent::saveMode
                                        | juce::FileBrowserComponent::warnAboutOverwriting
                                  : juce::FileBrowserComponent::openMode;
    chooser->launchAsync(modeFlags | juce::FileBrowserComponent::canSelectFiles,
                         [editor = juce::Component::SafePointer<Editor>(this), saving](const juce::FileChooser& result)
    {
        if (!editor || result.getResult() == juce::File{})
            return;
        const auto location = result.getResult().withFileExtension("tessel");
        juce::MemoryBlock bytes;
        bool success = false;
        if (saving)
        {
            editor->processor.getStateInformation(bytes);
            success = location.replaceWithData(bytes.getData(), bytes.getSize());
        }
        else if (location.getSize() > 0 && location.getSize() <= Processor::maxStateSize && location.loadFileAsData(bytes))
        {
            editor->stopNotes();
            success = editor->processor.restoreState(bytes.getData(), static_cast<int>(bytes.getSize()));
        }
        if (success)
            editor->presetName = location.getFileNameWithoutExtension();
        editor->handleLoad(success ? juce::Result::ok() : juce::Result::fail("Could not read or write this preset"));
    });
}
}
