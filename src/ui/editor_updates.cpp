#include "editor.h"

#if JUCE_LINUX
#include <dlfcn.h>
#endif

namespace tessel
{
namespace
{
juce::File home() { return juce::File::getSpecialLocation(juce::File::userHomeDirectory); }

juce::File autoUpdatePreference()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Tessel/disable-automatic-updates");
}

void message(juce::Component* parent, const juce::String& text)
{
    juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon, "Tessel Updates", text, "OK", parent);
}
}

void Editor::showSamples()
{
    juce::PopupMenu menu;
    menu.addSectionHeader("Bundled Samples");
    menu.addItem(1, "Pocket Relay / Demo loop");
    menu.addItem(2, Processor::bundledSampleName);
    menu.setLookAndFeel(&skin);
    menu.showMenuAsync(juce::PopupMenu::Options{}.withTargetComponent(&demo),
                       [editor = juce::Component::SafePointer<Editor>(this)](int selected)
    {
        if (!editor)
            return;
        if (selected == 1)
            editor->handleLoad(editor->processor.loadDemoSample());
        else if (selected == 2)
            editor->queueSampleImport(Processor::bundledSampleName, Processor::readBundledSample);
    });
}

void Editor::checkUpdates(bool manual)
{
    if (releaseBusy)
        return;

    releaseBusy = true;
    processor.enqueueUpdate([editor = juce::Component::SafePointer<Editor>(this), manual]
    {
        updates::Release available;
        const auto result = updates::check(available, manual);
        juce::MessageManager::callAsync([editor, available, result, manual]
        {
            if (!editor)
                return;
            editor->releaseBusy = false;
            editor->release = available;
            const bool found = available.version.isNotEmpty();
            editor->update.setToggleState(found, juce::dontSendNotification);
            if (manual && !found)
                message(editor, result.wasOk() ? "Tessel " JucePlugin_VersionString " is up to date."
                                               : result.getErrorMessage());
            else if (found && !available.asset.isEmpty() && editor->updateTarget() != juce::File{}
                     && updates::automaticEnabled(autoUpdatePreference()))
                editor->downloadUpdate(true, true);
            else if (manual)
                editor->showUpdateMenu();
        });
    });
}

juce::File Editor::updateTarget() const
{
#if JUCE_LINUX
    const auto installed = standalone ? home().getChildFile(".local/bin/tessel")
                                      : home().getChildFile(".vst3/Tessel.vst3");
    if (standalone)
    {
        if (juce::File::getSpecialLocation(juce::File::currentExecutableFile) == installed && installed.existsAsFile())
            return installed;
    }
    else
    {
        Dl_info module{};
        if (dladdr(reinterpret_cast<const void*>(&updates::installLinux), &module) && module.dli_fname
            && juce::File::isAbsolutePath(juce::String::fromUTF8(module.dli_fname))
            && juce::File(juce::String::fromUTF8(module.dli_fname)) ==
                   installed.getChildFile("Contents/x86_64-linux/Tessel.so"))
            return installed;
    }
#endif
    return {};
}

juce::File Editor::turtleImageFile()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Tessel/turtle.png");
}

void Editor::chooseTurtle()
{
    chooser = std::make_unique<juce::FileChooser>("Choose a turtle PNG", juce::File{}, "*.png");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [editor = juce::Component::SafePointer<Editor>(this)](const juce::FileChooser& result)
    {
        const auto file = result.getResult();
        if (!editor || file == juce::File{})
            return;
        auto destination = turtleImageFile();
        const auto bytes = file.getSize();
        if (bytes <= 0 || bytes > 2 * 1024 * 1024 || !juce::ImageFileFormat::loadFrom(file).isValid())
        {
            message(editor, "Choose a valid PNG under 2 MB.");
            return;
        }
        juce::MemoryBlock contents;
        if (file != destination && (!file.loadFileAsData(contents)
            || destination.getParentDirectory().createDirectory().failed()
            || !destination.replaceWithData(contents.getData(), contents.getSize())))
        {
            message(editor, "Could not save the turtle image.");
            return;
        }
        editor->refreshTurtle();
    });
}

void Editor::showConfigMenu()
{
    juce::PopupMenu menu;
    menu.addItem(1, releaseInstalled ? (standalone ? "Restart Tessel" : "Update installed")
                                     : release.version.isNotEmpty() ? "Updates / " + release.version : "Updates");
    if (standalone)
        menu.addItem(2, "Audio / MIDI");
    juce::PopupMenu keys;
    keys.addItem(3, "Computer keys", true, typing.getToggleState());
    keys.addItem(4, "AZERTY layout", true, layout.getToggleState());
    keys.addItem(5, "Octave down");
    keys.addItem(6, "Octave up");
    menu.addSubMenu("Keyboard", keys);
    menu.addSeparator();
    menu.addItem(8, "Choose turtle image…");
    if (turtleImageFile().existsAsFile())
        menu.addItem(9, "Reset turtle image");
    menu.addItem(7, "www.zachari.xyz");
    menu.setLookAndFeel(&skin);
    menu.showMenuAsync(juce::PopupMenu::Options{}.withTargetComponent(&update),
        [editor = juce::Component::SafePointer<Editor>(this)](int id)
    {
        if (!editor)
            return;
        switch (id)
        {
            case 1: editor->showUpdateMenu(); break;
            case 2: editor->showDeviceSettings(); break;
            case 3: editor->typing.triggerClick(); break;
            case 4: editor->layout.triggerClick(); break;
            case 5: editor->changeKeyboardOctave(-1); break;
            case 6: editor->changeKeyboardOctave(1); break;
            case 8: editor->chooseTurtle(); break;
            case 9:
                if (turtleImageFile().deleteFile())
                    editor->refreshTurtle();
                else
                    message(editor, "Could not reset the turtle image.");
                break;
            case 7: juce::URL("https://www.zachari.xyz").launchInDefaultBrowser(); break;
            default: break;
        }
    });
}

void Editor::showUpdateMenu()
{
    if (releaseBusy)
        return;
    if (releaseInstalled)
    {
        if (standalone)
            restartStandaloneAfterUpdate();
        else
            message(this, "Saved projects will load the updated Tessel the next time you open your DAW.");
        return;
    }

    juce::PopupMenu menu;
    menu.addItem("Installed version " JucePlugin_VersionString, false, false, {});
    menu.addItem(1, "Check for updates");
    menu.addItem(2, "View GitHub Releases");
    if (updateTarget() != juce::File{})
        menu.addItem(5, "Automatic updates", true, updates::automaticEnabled(autoUpdatePreference()));
    if (release.asset.isNotEmpty())
    {
        menu.addSeparator();
        if (updateTarget() != juce::File{})
            menu.addItem(3, "Install " + release.version + (standalone ? " and relaunch Tessel" : " now"));
        menu.addItem(4, "Download verified package");
    }
    menu.setLookAndFeel(&skin);
    menu.showMenuAsync(juce::PopupMenu::Options{}.withTargetComponent(&update),
                       [editor = juce::Component::SafePointer<Editor>(this)](int selected)
    {
        if (!editor)
            return;
        if (selected == 1)
            editor->checkUpdates(true);
        else if (selected == 2)
            juce::URL(editor->release.page.isNotEmpty() ? editor->release.page : updates::releasePage).launchInDefaultBrowser();
        else if (selected == 3 || selected == 4)
            editor->downloadUpdate(selected == 3);
        else if (selected == 5)
        {
            const auto preference = autoUpdatePreference();
            const bool enable = !updates::automaticEnabled(preference);
            const auto result = updates::setAutomaticEnabled(preference, enable);
            if (result.failed())
                message(editor, result.getErrorMessage());
            else if (enable)
                editor->checkUpdates(false);
        }
    });
}

void Editor::downloadUpdate(bool install, bool automatic)
{
    const auto target = install ? updateTarget() : juce::File{};
    if (releaseBusy || release.asset.isEmpty() || (install && target == juce::File{}))
        return;

    const auto available = release;
    const auto folder = install ? home().getChildFile(".cache/Tessel/updates")
                                : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                                      .getChildFile("Tessel Updates");
    const auto destination = folder.getChildFile(available.asset);
    releaseBusy = true;
    processor.enqueueUpdate([editor = juce::Component::SafePointer<Editor>(this), available, destination, target,
                        install, automatic, standaloneMode = standalone]
    {
        auto result = updates::download(available, destination);
        if (result.wasOk() && install)
            result = updates::installLinux(destination, available, target, standaloneMode);
        juce::MessageManager::callAsync([editor, result, install, automatic, destination, available, standaloneMode]
        {
            if (!editor)
                return;
            editor->releaseBusy = false;
            editor->releaseInstalled = result.wasOk() && install;
            if (result.failed())
            {
                editor->update.setTooltip(result.getErrorMessage());
                if (!automatic)
                    message(editor, result.getErrorMessage());
                return;
            }
            if (!install)
                destination.revealToUser();
            else
            {
                editor->update.setTooltip("Installed " + available.version
                    + (standaloneMode ? ". Click to relaunch Tessel." : ". Takes effect on your next DAW launch."));
                if (!automatic && standaloneMode)
                    editor->restartStandaloneAfterUpdate();
            }
        });
    });
}

void Editor::restartStandaloneAfterUpdate()
{
#if JUCE_LINUX
    auto* app = juce::JUCEApplicationBase::getInstance();
    const auto installed = home().getChildFile(".local/bin/tessel");
    if (app && standalone && updates::relaunchAfterExit(installed))
    {
        app->systemRequestedQuit();
        return;
    }
#endif
    message(this, "The update is installed. Close and reopen Tessel to start the new version.");
}
}
