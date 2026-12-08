# JUCE 8.0.12 creates a Direct2D swap chain before an embedded editor can
# choose a renderer. DXGI can fail or present a blank child window in Wine.
# Use software painting and invalidate GDI damage directly in Wine only.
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
[=[        setCurrentRenderingEngine (engine);]=]
[=[        setCurrentRenderingEngine (juce_isRunningInWine() ? 0 : engine);]=])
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
                renderContext->dispatchDeferredRepaints();
        }]=])

set(juce_windows_image "${juce_SOURCE_DIR}/modules/juce_graphics/native/juce_Direct2DImage_windows.cpp")
tessel_patch_juce_pair("${juce_windows_image}"
[=[ImagePixelData::Ptr NativeImageType::create (Image::PixelFormat format, int width, int height, bool clearImage) const
{
    SharedResourcePointer<DirectX> directX;]=]
[=[extern bool juce_isRunningInWine();

ImagePixelData::Ptr NativeImageType::create (Image::PixelFormat format, int width, int height, bool clearImage) const
{
    if (juce_isRunningInWine())
        return new SoftwarePixelData { format, width, height, clearImage };

    SharedResourcePointer<DirectX> directX;]=])
