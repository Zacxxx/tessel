#include "update/releases.h"

#include <juce_cryptography/juce_cryptography.h>
#include <iostream>

int main(int argc, char** argv)
{
    using namespace tessel::updates;
    if (argc == 2 && juce::String(argv[1]) == "--github")
    {
        Release release;
        const auto result = check(release, true);
        if (result.failed())
        {
            std::cerr << result.getErrorMessage() << '\n';
            return 12;
        }
        std::cout << (release.version.isEmpty() ? "No newer stable GitHub release" : release.version) << '\n';
        return 0;
    }
    if (!isNewer("v0.10.0", "0.9.9") || isNewer("v0.4.1-rc.1", "0.4.0")
        || isNewer("web-v0.5.0", "0.4.0") || isNewer("v0.4.0", "0.4.0"))
        return 1;

    auto payload = juce::JSON::parse(R"({
        "tag_name":"v0.5.0", "assets":[{
            "name":"Tessel-0.5.0-linux-x86_64.zip", "state":"uploaded", "size":1000,
            "browser_download_url":"https://github.com/Zacxxx/tessel/releases/download/v0.5.0/Tessel-0.5.0-linux-x86_64.zip",
            "digest":"sha256:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
        }]
    })");
    auto release = parse(payload, "0.4.0", "linux-x86_64");
    if (release.version != "0.5.0" || release.asset.isEmpty() || release.bytes != 1000
        || parse(payload, "0.4.0", "windows-x64").asset.isNotEmpty())
        return 2;

    auto* entry = (*payload.getProperty("assets", {}).getArray())[0].getDynamicObject();
    entry->setProperty("browser_download_url", "https://example.org/untrusted.zip");
    if (parse(payload, "0.4.0", "linux-x86_64").asset.isNotEmpty())
        return 3;
    payload.getDynamicObject()->setProperty("prerelease", true);
    if (parse(payload, "0.4.0", "linux-x86_64").version.isNotEmpty())
        return 4;

#if JUCE_LINUX
    juce::TemporaryFile fixture(".fixture");
    const auto root = fixture.getFile();
    if (!root.createDirectory())
        return 5;
    const auto plugin = root.getChildFile("Tessel.vst3");
    const auto binary = plugin.getChildFile("Contents/x86_64-linux/Tessel.so");
    if (!binary.getParentDirectory().createDirectory() || !binary.replaceWithText("old plugin"))
        return 6;

    const auto pack = root.getChildFile("release.zip");
    {
        juce::ZipFile::Builder zip;
        zip.addEntry(new juce::MemoryInputStream("new plugin", 10, false), 0,
                     "VST3/Tessel.vst3/Contents/x86_64-linux/Tessel.so", juce::Time());
        zip.addEntry(new juce::MemoryInputStream("manifest", 8, false), 0,
                     "VST3/Tessel.vst3/Contents/Resources/moduleinfo.json", juce::Time());
        zip.addEntry(new juce::MemoryInputStream("new app", 7, false), 0, "Standalone/Tessel", juce::Time());
        zip.addEntry(new juce::MemoryInputStream("unexpected", 10, false), 0, "../unexpected", juce::Time());
        juce::FileOutputStream stream(pack);
        if (!zip.writeToStream(stream, nullptr))
            return 7;
    }
    const auto app = root.getChildFile("tessel");
    if (!app.replaceWithText("old app"))
        return 8;
    release.bytes = pack.getSize();
    if (installLinux(pack, release, plugin, false).wasOk() || binary.loadFileAsString() != "old plugin")
        return 9;

    release.hash = juce::SHA256(pack).toHexString();
    if (installLinux(pack, release, plugin, false).failed()
        || installLinux(pack, release, app, true).failed()
        || binary.loadFileAsString() != "new plugin" || app.loadFileAsString() != "new app"
        || root.getChildFile("unexpected").exists())
        return 10;

    const auto backups = root.getChildFile(".tessel-backups");
    bool oldPluginFound = false, oldAppFound = false;
    for (const auto& backup : backups.findChildFiles(juce::File::findFilesAndDirectories, false))
    {
        if (backup.isDirectory())
            oldPluginFound |= backup.getChildFile("Contents/x86_64-linux/Tessel.so").loadFileAsString() == "old plugin";
        else
            oldAppFound |= backup.loadFileAsString() == "old app";
    }
    if (!oldPluginFound || !oldAppFound)
        return 11;
#endif
    return 0;
}
