#include "editor.h"
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

namespace tessel
{
namespace
{
constexpr auto qwerty = "awsedftgyhujkolp";
constexpr auto azerty = "qzsedftgyhujkolp";
}

void Editor::bindBurnKnob(juce::Slider& knob)
{
    knob.getProperties().set("macro", true);
    knob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    knob.setRange(0.0, 1.5, 0.01);
    knob.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    knob.setMouseDragSensitivity(190);
    knob.setDoubleClickReturnValue(true, 0.12);
    knob.setTitle("Glitch and Burn");
    knob.setTooltip("Glitch / Move past 100% to add soft-folding Burn");
    knob.textFromValueFunction = [](double value) { return juce::String(juce::roundToInt(value * 100)) + "%"; };
    addAndMakeVisible(knob);

    const auto update = [this, &knob]
    {
        if (!updatingBurn)
            knob.setValue(shownBurn > 0.0f ? 1.0 + shownBurn * 0.5 : shownGlitch, juce::dontSendNotification);
    };
    glitchBinding = std::make_unique<juce::ParameterAttachment>(
        *processor.parameters.getParameter("glitch"), [this, update](float amount)
        {
            shownGlitch = amount;
            update();
        }, nullptr);
    burnBinding = std::make_unique<juce::ParameterAttachment>(
        *processor.parameters.getParameter("burn"), [this, update](float amount)
        {
            shownBurn = amount;
            update();
        }, nullptr);
    glitchBinding->sendInitialUpdate();
    burnBinding->sendInitialUpdate();
    knob.onDragStart = [this]
    {
        editingBurn = true;
        glitchBinding->beginGesture();
        burnBinding->beginGesture();
    };
    knob.onValueChange = [this, &knob]
    {
        juce::ScopedValueSetter<bool> updating(updatingBurn, true);
        const float amount = static_cast<float>(knob.getValue());
        const float glitch = std::min(amount, 1.0f);
        const float burn = std::max(0.0f, amount - 1.0f) * 2.0f;
        if (editingBurn)
        {
            glitchBinding->setValueAsPartOfGesture(glitch);
            burnBinding->setValueAsPartOfGesture(burn);
        }
        else
        {
            glitchBinding->setValueAsCompleteGesture(glitch);
            burnBinding->setValueAsCompleteGesture(burn);
        }
    };
    knob.onDragEnd = [this]
    {
        editingBurn = false;
        glitchBinding->endGesture();
        burnBinding->endGesture();
    };
}

void Editor::drawBurn(juce::Graphics& g, float heat) const
{
    constexpr std::array<int, 15> sparks{11, 5, 21, 28, 12, 31, 26, 19, 3, 14, 33, 22, 6, 9, 17};
    const int clock = static_cast<int>(juce::Time::getMillisecondCounter() % 60000) / 55;
    const int visible = 5 + juce::roundToInt(heat * 10);
    for (int i = 0; i < visible; ++i)
    {
        const auto seed = sparks[static_cast<size_t>(i)];
        const int life = (clock + seed) % 18;
        const int side = i % 2 == 0 ? -1 : 1;
        const int x = 734 + side * (32 + seed % 13 + life / 3);
        const int y = 327 - life * 3 - seed % 6;
        const int size = 2 + seed % 3;
        const auto color = i % 3 == 0 ? juce::Colour(0xffdf8b47) : juce::Colour(0xffb05136);
        g.setColour(color.withAlpha(0.24f + (1.0f - life / 18.0f) * 0.60f));
        g.fillRect(x, y, size, size);
    }
}

void Editor::importSample(const juce::File& file)
{
    if (loadingSample)
        return;
    loadingSample = true;
    feedback = "Reading and slicing " + file.getFileName();
    open.setEnabled(false);
    demo.setEnabled(false);
    imports.addJob([file, editor = juce::Component::SafePointer<Editor>(this)]
    {
        auto prepared = Processor::readSampleFile(file);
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
    latch.setTooltip("Hold the arp chord until the next chord or Panic");
    for (auto* button : {&presets, &panic, &typing, &layout, &lower, &higher, &tap})
        addAndMakeVisible(*button);
    addChildComponent(devices);
    devices.setVisible(standalone);
    addChildComponent(fullscreen);
    fullscreen.setVisible(standalone);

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
    devices.setTooltip("Select an output, buffer size, sample rate and MIDI input devices");
    devices.onClick = [this] { showDeviceSettings(); };
    fullscreen.setTooltip("Toggle fullscreen (F11)");
    fullscreen.onClick = [this] { toggleFullscreen(); };
    panic.setTooltip("Stop all voices, audition, arpeggiation and delay tails");
    panic.onClick = [this] { stopNotes(); };
    tap.setTooltip("Tap twice or more to set the internal tempo");
    tap.onClick = [this] { tapTempo(); };

    if (preferences)
    {
        keyboardOctave = std::clamp(preferences->getIntValue("keyOctave", 4), 1, 7);
        keyboard.setAvailableRange(keyboardOctave * 12, keyboardOctave * 12 + 36);
        const int width = std::clamp(preferences->getIntValue("editorWidth", 1080), 864, 1512);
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

    if (shortcutWindow != nullptr)
        shortcutWindow->removeKeyListener(this);
    shortcutWindow = window;
    if (shortcutWindow != nullptr)
        shortcutWindow->addKeyListener(this);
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
        setResizeLimits(864, 600, 1512, 1050);
    }
    fullscreen.setButtonText(fullscreenRequested ? "Exit fullscreen" : "Fullscreen");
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
    releaseComputerKeys(true);
    processor.keyboard.allNotesOff(0);
    processor.preview.store(false, std::memory_order_relaxed);
    processor.audition.store(-1, std::memory_order_relaxed);
    processor.panicPending.store(true, std::memory_order_relaxed);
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

void Editor::showPresetMenu()
{
    juce::PopupMenu menu;
    menu.addItem(1, "Init");
    menu.addItem(2, "Dune / Low Orbit");
    menu.addItem(3, "Wire / Glass Relay");
    menu.addItem(4, "Reed / Folded Keys");
    menu.addItem(5, "Cut / Broken Loop");
    menu.addItem(6, "Halo / Afterglow");
    menu.addItem(7, "Prism / Ember Circuit");
    menu.addItem(8, "Mist / Night Bloom");
    menu.addSeparator();
    menu.addItem(101, "Open preset...");
    menu.addItem(102, "Save preset as...");
    menu.showMenuAsync(juce::PopupMenu::Options{}.withTargetComponent(&presets),
                       [editor = juce::Component::SafePointer<Editor>(this)](int choice)
    {
        if (!editor || choice == 0)
            return;
        if (choice >= 101)
            editor->openPreset(choice == 102);
        else
            editor->applyFactoryPreset(choice);
    });
}

void Editor::showMidiLearn(int index, juce::Component& macro)
{
    juce::PopupMenu menu;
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
        else if (choice == 3)
            editor->processor.clearMacroController(index);
    });
}

void Editor::applyFactoryPreset(int choice)
{
    stopNotes();
    processor.learnMacro(-1);
    for (auto* parameter : processor.getParameters())
    {
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->getDefaultValue());
        parameter->endChangeGesture();
    }
    using Value = std::pair<const char*, float>;
    const auto apply = [this](std::initializer_list<Value> values)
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
                handleLoad(processor.loadDemoSample());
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
    repaint();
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
