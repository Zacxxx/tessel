#pragma once

#include <JuceHeader.h>

namespace tessel::updates
{
struct Release
{
    juce::String version, page, asset, url, hash;
    int64_t bytes = 0;
};

inline constexpr auto repository = "Zacxxx/tessel";
inline constexpr auto releasePage = "https://github.com/Zacxxx/tessel/releases";
juce::String platformName();
bool isNewer(juce::String remote, juce::String installed);
Release parse(const juce::var& data, const juce::String& installed, const juce::String& platform);
juce::Result check(Release&, bool manual);
juce::Result download(const Release&, const juce::File& destination);
bool automaticEnabled(const juce::File& preferences);
juce::Result setAutomaticEnabled(const juce::File& preferences, bool enabled);
bool relaunchAfterExit(const juce::File& installed);
juce::Result installLinux(const juce::File& archive, const Release&, const juce::File& target, bool standalone);
}
