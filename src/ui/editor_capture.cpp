#include "editor.h"

namespace tessel
{
void Editor::ExportButton::mouseDown(const juce::MouseEvent& event)
{
    dragged = false;
    TextButton::mouseDown(event);
}

void Editor::ExportButton::mouseDrag(const juce::MouseEvent& event)
{
    if (!dragged && isEnabled() && event.mods.isLeftButtonDown()
        && event.getDistanceFromDragStart() >= 5)
    {
        dragged = true;
        setState(juce::Button::buttonNormal);
        exportDrag();
    }
}

void Editor::ExportButton::mouseUp(const juce::MouseEvent& event)
{
    if (!dragged)
        TextButton::mouseUp(event);
    else
        setState(juce::Button::buttonNormal);
}

void Editor::setupCapture()
{
    for (auto* button : {&captureButton, &cycleCapture, static_cast<juce::TextButton*>(&dragMidi),
                         static_cast<juce::TextButton*>(&dragWav)})
    {
        addAndMakeVisible(*button);
        button->setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }
    captureButton.setTitle("Session capture");
    cycleCapture.setTitle("Record cycles");
    dragMidi.setTitle("Drag MIDI");
    dragWav.setTitle("Drag WAV");
    captureButton.setTooltip("Capture MIDI and the audible output from the first note. Click again to finish.");
    cycleCapture.setTooltip("Choose how many complete pattern cycles to record");
    dragMidi.setTooltip("Drag the captured notes into your DAW, or click to save MIDI");
    dragWav.setTooltip("Drag the captured audio into your DAW, or click to save WAV");
    captureButton.onClick = [this] { toggleCapture(PerformanceCapture::Mode::free); };
    cycleCapture.onClick = [this]
    {
        juce::PopupMenu menu;
        menu.setLookAndFeel(&skin);
        menu.addSectionHeader("Record cycles");
        for (int count = 1; count <= PerformanceCapture::maxCycles; ++count)
            menu.addItem(count, juce::String(count) + (count == 1 ? " cycle" : " cycles"), true, count == captureCycles);
        menu.showMenuAsync(juce::PopupMenu::Options{}.withTargetComponent(&cycleCapture),
                          [editor = juce::Component::SafePointer<Editor>(this)](int count)
        {
            if (editor && count > 0)
            {
                editor->captureCycles = count;
                editor->cycleCapture.setButtonText(juce::String(count) + (count == 1 ? " cycle" : " cycles"));
                editor->toggleCapture(PerformanceCapture::Mode::cycle);
            }
        });
    };
    dragMidi.exportDrag = [this] { dragCapture(dragMidi, capturedMidi); };
    dragWav.exportDrag = [this] { dragCapture(dragWav, capturedWav); };
    dragMidi.onClick = [this] { saveCapture(capturedMidi); };
    dragWav.onClick = [this] { saveCapture(capturedWav); };
    refreshCapture();
}

void Editor::toggleCapture(PerformanceCapture::Mode mode)
{
    using State = PerformanceCapture::State;
    const auto state = processor.capture.state();
    if (state == State::armed || state == State::recording)
        processor.capture.stop();
    else if (!writingCapture && state == State::idle)
    {
        if (processor.capture.arm(mode, captureCycles))
            captureMessage.clear();
        else
            captureMessage = "Audio unavailable";
    }
    refreshCapture();
}

void Editor::refreshCapture()
{
    using State = PerformanceCapture::State;
    if (auto take = processor.capture.takeReady())
    {
        writingCapture = true;
        imports.addJob(std::function<void()>([take = std::move(take), editor = juce::Component::SafePointer<Editor>(this)]
        {
            // Some DAWs link the original WAV. Keep successful takes valid across
            // plugin/editor close and subsequent captures.
            const auto directory = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                .getChildFile("Tessel/Captures");
            const bool lengthLimited = take->hitLimit();
            const auto name = "Tessel-" + juce::Time::getCurrentTime().formatted("%Y%m%d-%H%M%S")
                + "-" + juce::Uuid().toString().substring(0, 8);
            const auto midi = directory.getChildFile(name + ".mid");
            const auto wav = directory.getChildFile(name + ".wav");
            auto result = directory.createDirectory();
            if (result.wasOk())
            {
                result = take->write(midi, wav);
                if (result.failed())
                {
                    midi.deleteFile();
                    wav.deleteFile();
                }
            }
            juce::MessageManager::callAsync([editor, result, midi, wav, lengthLimited]
            {
                if (!editor)
                    return;
                editor->writingCapture = false;
                if (result.wasOk())
                {
                    editor->capturedMidi = midi;
                    editor->capturedWav = wav;
                }
                editor->captureMessage = result.failed() ? result.getErrorMessage()
                    : lengthLimited ? "Capture limit reached / partial take" : "Take ready";
                editor->refreshCapture();
            });
        }));
    }

    const auto state = processor.capture.state();
    const bool armed = state == State::armed, recording = state == State::recording;
    const bool saving = writingCapture || state == State::ready || state == State::stopping;
    captureButton.setButtonText(armed ? "Cancel" : recording ? "Finish" : "Capture");
    captureButton.getProperties().set("playing", recording);
    captureButton.setEnabled(!saving);
    cycleCapture.setEnabled(!armed && !recording && !saving
                            && (processor.value("arp") > 0.5f || processor.preview.load(std::memory_order_relaxed)));
    if (armed)
        captureMessage = "Waiting to play";
    else if (recording)
        captureMessage = "Recording";
    else if (saving)
        captureMessage = "Saving…";
    dragMidi.setEnabled(!armed && !recording && !saving && capturedMidi != juce::File{});
    dragWav.setEnabled(!armed && !recording && !saving && capturedWav != juce::File{});
}

void Editor::dragCapture(ExportButton& button, const juce::File& file)
{
    if (!file.existsAsFile())
    {
        captureMessage = "Take file missing";
        return;
    }
    if (!juce::DragAndDropContainer::performExternalDragDropOfFiles({file.getFullPathName()}, false, &button))
        captureMessage = "Click to save";
}

void Editor::saveCapture(const juce::File& file)
{
    if (!file.existsAsFile())
    {
        captureMessage = "Take file missing";
        return;
    }
    const auto suggested = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
        .getChildFile(file.getFileName());
    chooser = std::make_unique<juce::FileChooser>("Save Tessel capture", suggested,
                                                  "*" + file.getFileExtension());
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                             | juce::FileBrowserComponent::warnAboutOverwriting,
                         [editor = juce::Component::SafePointer<Editor>(this), file](const juce::FileChooser& result)
    {
        if (!editor || result.getResult() == juce::File{})
            return;
        const auto output = result.getResult().withFileExtension(file.getFileExtension());
        if (output == file)
            return;
        juce::TemporaryFile destination(output);
        const bool saved = file.copyFileTo(destination.getFile())
            && destination.overwriteTargetFileWithTemporary();
        editor->captureMessage = saved ? "Take saved" : "Save failed";
    });
}
}
