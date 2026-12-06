#include "releases.h"

#include <juce_cryptography/juce_cryptography.h>
#include <array>
#include <filesystem>
#include <mutex>
#if JUCE_LINUX
#include <fcntl.h>
#include <linux/fs.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace tessel::updates
{
namespace
{
constexpr int64_t packageLimit = 200 * 1024 * 1024;

std::optional<std::array<int, 3>> version(juce::String tag)
{
    if (tag.startsWithChar('v'))
        tag = tag.substring(1);
    auto parts = juce::StringArray::fromTokens(tag, ".", "");
    if (parts.size() != 3)
        return {};
    std::array<int, 3> numbers{};
    for (int i = 0; i < 3; ++i)
    {
        if (parts[i].isEmpty() || parts[i].length() > 5 || !parts[i].containsOnly("0123456789"))
            return {};
        numbers[static_cast<size_t>(i)] = parts[i].getIntValue();
    }
    return numbers;
}

std::unique_ptr<juce::InputStream> request(const juce::String& url, int& status, bool api)
{
    const auto headers = juce::String("User-Agent: Tessel/") + JucePlugin_VersionString + "\r\n"
        + (api ? "Accept: application/vnd.github+json\r\n" : "");
    return juce::URL(url).createInputStream(
        juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
            .withConnectionTimeoutMs(6000).withNumRedirectsToFollow(api ? 0 : 4)
            .withExtraHeaders(headers).withStatusCode(&status));
}

bool hashMatches(const Release& release, const juce::File& path)
{
    return path.getSize() == release.bytes && juce::SHA256(path).toHexString() == release.hash;
}
}

juce::String platformName()
{
#if JUCE_LINUX && (defined(__x86_64__) || defined(_M_X64))
    return "linux-x86_64";
#elif JUCE_WINDOWS && defined(_M_X64)
    return "windows-x64";
#elif JUCE_MAC
    return "macos-universal";
#else
    return {};
#endif
}

bool isNewer(juce::String remote, juce::String installed)
{
    const auto candidate = version(remote);
    const auto current = version(installed);
    return candidate && current && *candidate > *current;
}

Release parse(const juce::var& data, const juce::String& installed, const juce::String& platform)
{
    const auto tag = data.getProperty("tag_name", {}).toString();
    if (!isNewer(tag, installed) || static_cast<bool>(data.getProperty("draft", false))
        || static_cast<bool>(data.getProperty("prerelease", false)))
        return {};

    Release result;
    result.version = tag.startsWithChar('v') ? tag.substring(1) : tag;
    result.page = juce::String(releasePage) + "/tag/" + tag;
    if (platform.isEmpty())
        return result;
    const auto wanted = "Tessel-" + result.version + "-" + platform + ".zip";
    if (const auto assets = data.getProperty("assets", {}); assets.isArray())
        for (const auto& asset : *assets.getArray())
        {
            const auto url = asset.getProperty("browser_download_url", {}).toString();
            const auto digest = asset.getProperty("digest", {}).toString();
            const auto hash = digest.fromFirstOccurrenceOf(":", false, false).toLowerCase();
            const auto size = static_cast<int64_t>(static_cast<juce::int64>(asset.getProperty("size", 0)));
            if (asset.getProperty("name", {}).toString() == wanted
                && asset.getProperty("state", {}).toString() == "uploaded"
                && digest.startsWith("sha256:") && hash.length() == 64 && hash.containsOnly("0123456789abcdef")
                && size > 0 && size <= packageLimit
                && url == juce::String(releasePage) + "/download/" + tag + "/" + wanted)
            {
                result.asset = wanted;
                result.url = url;
                result.hash = hash;
                result.bytes = size;
                break;
            }
        }
    return result;
}

juce::Result check(Release& release, bool manual)
{
    static std::mutex mutex;
    static Release cached;
    static juce::Result last = juce::Result::fail("No release check yet");
    static juce::int64 checked = 0;
    std::scoped_lock lock(mutex);
    const auto now = juce::Time::currentTimeMillis();
    if (now - checked < (manual ? 15000 : 60 * 60 * 1000))
    {
        release = cached;
        return last;
    }

    int status = 0;
    auto stream = request("https://api.github.com/repos/" + juce::String(repository) + "/releases/latest", status, true);
    checked = now;
    cached = {};
    if (stream && status == 200)
    {
        juce::MemoryBlock response;
        stream->readIntoMemoryBlock(response, 1024 * 1024 + 1);
        auto data = juce::JSON::parse(response.toString());
        if (response.getSize() <= 1024 * 1024 && data.isObject() && data.hasProperty("tag_name"))
        {
            cached = parse(data, JucePlugin_VersionString, platformName());
            last = juce::Result::ok();
        }
        else
            last = juce::Result::fail("Invalid GitHub response");
    }
    else if (status == 404)
        last = juce::Result::ok();
    else
        last = juce::Result::fail("Could not check GitHub Releases. Try again later.");
    release = cached;
    return last;
}

juce::Result download(const Release& release, const juce::File& destination)
{
    if (release.asset.isEmpty() || !destination.getParentDirectory().createDirectory())
        return juce::Result::fail("No verified package or download directory");
    if (hashMatches(release, destination))
        return juce::Result::ok();
    int status = 0;
    auto stream = request(release.url, status, false);
    if (!stream || status != 200)
        return juce::Result::fail("Download failed. Try again later.");
    juce::TemporaryFile temp(destination);
    {
        juce::FileOutputStream output(temp.getFile());
        if (!output.openedOk() || output.writeFromInputStream(*stream, release.bytes + 1) != release.bytes)
            return juce::Result::fail("Incomplete download");
        output.flush();
    }
    if (!hashMatches(release, temp.getFile()))
        return juce::Result::fail("Downloaded package did not match GitHub's SHA-256");
    return temp.overwriteTargetFileWithTemporary() ? juce::Result::ok()
        : juce::Result::fail("Could not save the verified package");
}

bool automaticEnabled(const juce::File& preferences) { return !preferences.exists(); }

juce::Result setAutomaticEnabled(const juce::File& preferences, bool enabled)
{
    const bool saved = enabled ? preferences.deleteFile()
                               : preferences.getParentDirectory().createDirectory().wasOk()
                                   && preferences.replaceWithText("Automatic updates disabled\n");
    return saved ? juce::Result::ok() : juce::Result::fail("Could not save your update preference");
}

bool relaunchAfterExit(const juce::File& installed)
{
#if JUCE_LINUX
    if (!installed.existsAsFile())
        return false;
    juce::ChildProcess restart;
    // The existing application saves its state during normal shutdown.
    const juce::StringArray command{
        "/bin/sh", "-c",
        "i=0; while kill -0 \"$1\" 2>/dev/null; do "
        "i=$((i + 1)); [ \"$i\" -lt 300 ] || exit 1; sleep 0.1; done; exec \"$2\"",
        "tessel-restart", juce::String(static_cast<int>(getpid())), installed.getFullPathName()
    };
    return restart.start(command, 0);
#else
    juce::ignoreUnused(installed);
    return false;
#endif
}

juce::Result installLinux(const juce::File& archive, const Release& release, const juce::File& target,
                          bool standalone)
{
#if JUCE_LINUX
    juce::InterProcessLock lock("audio.tessel.instrument.update");
    const juce::InterProcessLock::ScopedLockType guard(lock);
    if (!guard.isLocked())
        return juce::Result::fail("Another Tessel update is running");
    if (!hashMatches(release, archive) || target.isSymbolicLink()
        || (standalone ? !target.existsAsFile() : !target.isDirectory()))
        return juce::Result::fail("Verified archive or existing user installation unavailable");

    const juce::File parent = target.getParentDirectory();
    juce::TemporaryFile staging(parent.getChildFile("tessel-stage"), juce::TemporaryFile::useHiddenFile);
    const auto stage = staging.getFile();
    if (!stage.createDirectory())
        return juce::Result::fail("Could not write to the installation directory");

    juce::ZipFile zip(archive);
    const auto extract = [&](const juce::String& name, const juce::File& output, int limit, bool executable)
    {
        const int index = zip.getIndexOfFileName(name);
        const auto* entry = zip.getEntry(index);
        if (!entry || entry->uncompressedSize <= 0 || entry->uncompressedSize > limit
            || !output.getParentDirectory().createDirectory())
            return false;
        std::unique_ptr<juce::InputStream> input(zip.createStreamForEntry(index));
        if (!input)
            return false;
        juce::FileOutputStream file(output);
        if (!file.openedOk() || file.writeFromInputStream(*input, limit + 1) != entry->uncompressedSize)
            return false;
        file.flush();
        return !executable || chmod(output.getFullPathName().toRawUTF8(), 0755) == 0;
    };

    const auto staged = stage.getChildFile(target.getFileName());
    if (standalone)
    {
        if (!extract("Standalone/Tessel", staged, 64 * 1024 * 1024, true))
            return juce::Result::fail("Package is missing the Linux standalone");
    }
    else
    {
        for (const auto* name : {"Contents/x86_64-linux/Tessel.so", "Contents/Resources/moduleinfo.json"})
        {
            const bool binary = juce::String(name).endsWith(".so");
            if (!extract("VST3/Tessel.vst3/" + juce::String(name), staged.getChildFile(name),
                         binary ? 64 * 1024 * 1024 : 1024 * 1024, binary))
                return juce::Result::fail("Package is missing the Linux VST3 bundle");
        }
    }

    const auto relativeBinary = "Contents/x86_64-linux/Tessel.so";
    const auto currentBinary = standalone ? target : target.getChildFile(relativeBinary);
    const auto newBinary = standalone ? staged : staged.getChildFile(relativeBinary);
    if (!currentBinary.existsAsFile() || currentBinary.isSymbolicLink())
        return juce::Result::fail("The current installation does not contain its original binary");
    const auto currentHash = juce::SHA256(currentBinary).toHexString();
    const auto newHash = juce::SHA256(newBinary).toHexString();
    if (newHash == currentHash)
        return juce::Result::ok();

    const auto backups = parent.getChildFile(".tessel-backups");
    if (backups.isSymbolicLink() || !backups.createDirectory())
        return juce::Result::fail("Could not create an update backup");

    const auto stamp = backups.getChildFile(target.getFileName() + ".installed");
    const auto recorded = juce::StringArray::fromLines(stamp.loadFileAsString());
    auto previous = recorded.size() >= 2 && recorded[1] == currentHash ? recorded[0] : juce::String{};
    if (!standalone)
    {
        const auto manifest = target.getChildFile("Contents/Resources/moduleinfo.json");
        if (manifest.getSize() > 0 && manifest.getSize() <= 1024 * 1024)
        {
            const auto versionOnDisk = juce::JSON::parse(manifest.loadFileAsString()).getProperty("Version", {}).toString();
            if (version(versionOnDisk) && (previous.isEmpty() || isNewer(versionOnDisk, previous)))
                previous = versionOnDisk;
        }
    }
    if (previous.isNotEmpty() && !isNewer(release.version, previous))
        return juce::Result::ok();

    const auto backup = backups.getNonexistentChildFile(target.getFileNameWithoutExtension()
        + "-" + (previous.isNotEmpty() ? previous : JucePlugin_VersionString), ".backup", false);
    const bool copied = standalone ? target.copyFileTo(backup) : target.copyDirectoryTo(backup);
    if (!copied)
        return juce::Result::fail("Could not back up the existing installation");

    if (standalone)
    {
        std::error_code error;
        std::filesystem::rename(staged.getFullPathName().toRawUTF8(), target.getFullPathName().toRawUTF8(), error);
        if (error)
            return juce::Result::fail("Could not replace the standalone installation");
    }
    else if (syscall(SYS_renameat2, AT_FDCWD, staged.getFullPathName().toRawUTF8(),
                     AT_FDCWD, target.getFullPathName().toRawUTF8(), RENAME_EXCHANGE) != 0)
    {
        return juce::Result::fail("Could not swap VST3 bundles atomically. The current bundle is still installed.");
    }
    stamp.replaceWithText(release.version + "\n" + newHash + "\n");
    return juce::Result::ok();
#else
    juce::ignoreUnused(archive, release, target, standalone);
    return juce::Result::fail("Direct installation is available on Linux");
#endif
}
}
