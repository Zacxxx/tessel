# JUCE selects GDI under Wine. Avoid its DXGI vblank path and the
# DirectWrite system fallback that can fail in embedded Proton hosts.
function(tessel_patch_juce_pair source_file before after)
    file(READ "${source_file}" source)
    string(REPLACE "\r\n" "\n" source "${source}")
    string(FIND "${source}" "${after}" patched_at)
    if(patched_at EQUAL -1)
        string(FIND "${source}" "${before}" before_at)
        if(before_at EQUAL -1)
            message(FATAL_ERROR "Review Tessel's Wine rendering fallback for ${source_file}")
        endif()
        string(REPLACE "${before}" "${after}" source "${source}")
        file(WRITE "${source_file}" "${source}")
    endif()
endfunction()

set(juce_windows_peer "${juce_SOURCE_DIR}/modules/juce_gui_basics/native/juce_Windowing_windows.cpp")
tessel_patch_juce_pair("${juce_windows_peer}"
[=[class HWNDComponentPeer final : public ComponentPeer]=]
[=[extern bool juce_isRunningInWine();

class HWNDComponentPeer final : public ComponentPeer]=])
tessel_patch_juce_pair("${juce_windows_peer}"
[=[        VBlankDispatcher::getInstance()->removeListener (*this);]=]
[=[        if (! juce_isRunningInWine())
            VBlankDispatcher::getInstance()->removeListener (*this);]=])
tessel_patch_juce_pair("${juce_windows_peer}"
[=[        if (std::exchange (currentMonitor, monitor) != monitor || force == ForceRefreshDispatcher::yes)
            VBlankDispatcher::getInstance()->updateDisplay (*this, currentMonitor);]=]
[=[        const auto monitorChanged = std::exchange (currentMonitor, monitor) != monitor;

        if (! juce_isRunningInWine() && (monitorChanged || force == ForceRefreshDispatcher::yes))
            VBlankDispatcher::getInstance()->updateDisplay (*this, currentMonitor);]=])
tessel_patch_juce_pair("${juce_windows_peer}"
[=[        auto* dispatcher = VBlankDispatcher::getInstance();
        dispatcher->reconfigureDisplays();
        updateVBlankDispatcherForAllPeers (ForceRefreshDispatcher::yes);]=]
[=[        if (! juce_isRunningInWine())
        {
            VBlankDispatcher::getInstance()->reconfigureDisplays();
            updateVBlankDispatcherForAllPeers (ForceRefreshDispatcher::yes);
        }]=])
tessel_patch_juce_pair("${juce_windows_peer}"
[=[        if (renderContext != nullptr)
            renderContext->repaint ((area.toDouble() * getPlatformScaleFactor()).getSmallestIntegerContainer());]=]
[=[        if (renderContext != nullptr)
        {
            renderContext->repaint ((area.toDouble() * getPlatformScaleFactor()).getSmallestIntegerContainer());

            if (juce_isRunningInWine())
                renderContext->onVBlank();
        }]=])

set(juce_windows_fonts "${juce_SOURCE_DIR}/modules/juce_graphics/native/juce_DirectWriteTypeface_windows.cpp")
tessel_patch_juce_pair("${juce_windows_fonts}"
[=[class WindowsDirectWriteTypeface final : public Typeface]=]
[=[extern bool juce_isRunningInWine();

class WindowsDirectWriteTypeface final : public Typeface]=])
tessel_patch_juce_pair("${juce_windows_fonts}"
[=[    Typeface::Ptr createSystemFallback (const String& c, const String& language) const override
    {
        auto factory]=]
[=[    Typeface::Ptr createSystemFallback (const String& c, const String& language) const override
    {
        if (juce_isRunningInWine())
            return {};

        auto factory]=])
