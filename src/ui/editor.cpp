#include "editor.h"
#include <TesselArt.h>

namespace tessel
{
juce::Font editorFont(float size)
{
    static const auto face = juce::Typeface::createSystemTypefaceFor(
        tessel_art::DejaVuSansMono_ttf, tessel_art::DejaVuSansMono_ttfSize);
    return juce::Font(juce::FontOptions(face).withHeight(size));
}

namespace
{
const juce::Colour ink{0xff29374b}, secondary{0xff586373}, line{0xffbdc1c2};
const juce::Colour paper{0xfff0eee4}, panel{0xfff7f5eb}, header{0xffdce0e6};
const juce::Colour moss{0xff465d4d}, sage{0xffdce2d2}, clay{0xffa04c3a}, blush{0xffeddcd0};
const juce::Rectangle<int> waveBounds{34, 437, 1012, 76};

constexpr auto& macroIds = Processor::macroIds;
const std::array<const char*, 8> macroNames{"Body", "Mind", "Soul", "Karma", "Color", "Glitch", "Ether", "Blur"};
const std::array<const char*, 8> captions{"Sub & weight", "Note wander", "Width & life", "Chance & change",
                                          "Tone & drive", "Crush & repeat", "Stereo echo", "Soften & diffuse"};
const std::array<const char*, 10> synthIds{"attack", "decay", "sustain", "release", "cutoff", "resonance", "tune", "fine", "velocity_response", "level"};
const std::array<const char*, 10> synthNames{"Attack", "Decay", "Sustain", "Release", "Cutoff", "Resonance", "Tune", "Fine", "Velocity", "Level"};

void text(juce::Graphics& g, const juce::String& value, juce::Rectangle<int> box,
          float size, juce::Colour colour, juce::Justification align = juce::Justification::centredLeft)
{
    g.setColour(colour);
    g.setFont(editorFont(size));
    g.drawFittedText(value, box, align, 1);
}

void card(juce::Graphics& g, juce::Rectangle<int> area, juce::Colour fill)
{
    g.setColour(fill);
    g.fillRoundedRectangle(area.toFloat(), 6.0f);
    g.setColour(line);
    g.drawRoundedRectangle(area.toFloat().reduced(0.5f), 5.5f, 1.0f);
}

void pixel(juce::Graphics& g, int index, int x, int y, int unit, juce::Colour colour)
{
    static constexpr std::array<std::array<unsigned char, 7>, 8> glyphs{{
        {{8, 28, 62, 119, 62, 28, 8}}, {{54, 73, 4, 126, 16, 73, 54}},
        {{8, 20, 42, 85, 42, 20, 8}}, {{30, 34, 66, 73, 33, 34, 60}},
        {{8, 20, 34, 65, 127, 34, 20}}, {{32, 34, 126, 8, 62, 34, 2}},
        {{8, 42, 20, 99, 20, 42, 8}}, {{80, 40, 84, 42, 21, 10, 5}}
    }};
    g.setColour(colour);
    for (int row = 0; row < 7; ++row)
        for (int column = 0; column < 7; ++column)
            if ((glyphs[static_cast<size_t>(index)][static_cast<size_t>(row)] & (1 << (6 - column))) != 0)
                g.fillRect(x + column * unit, y + row * unit, unit, unit);
}

juce::Colour pastel(int index)
{
    constexpr std::array<unsigned, 8> colors{0xffb7d2ba, 0xffc7bee0, 0xffc2d7e9, 0xffead1ac,
                                               0xffdfbdb4, 0xffe6bed5, 0xffbadcda, 0xffd5d9b3};
    return juce::Colour(colors[static_cast<size_t>(std::max(index, 0)) % colors.size()]);
}

juce::String knobText(const juce::String& id, double value)
{
    if (id == "cutoff")
        return value >= 1000 ? juce::String(value * 0.001, 1) + "k" : juce::String(juce::roundToInt(value)) + "Hz";
    if (id == "slice_xfade")
        return juce::String(value, value == std::floor(value) ? 0 : 1) + " ms";
    if (id == "attack" || id == "decay" || id == "release")
        return value >= 1 ? juce::String(value, 2) + "s" : juce::String(juce::roundToInt(value * 1000)) + "ms";
    if (id == "bpm")
        return juce::String(juce::roundToInt(value)) + " bpm";
    if (id == "tune" || id == "fine")
        return (value > 0 ? "+" : "") + juce::String(juce::roundToInt(value)) + (id == "fine" ? " ct" : " st");
    return juce::String(juce::roundToInt(value * 100)) + "%";
}
}

Editor::Skin::Skin()
{
    setDefaultSansSerifTypeface(editorFont(13).getTypefacePtr());
    setColour(juce::TextButton::buttonColourId, panel);
    setColour(juce::TextButton::buttonOnColourId, ink);
    setColour(juce::TextButton::textColourOffId, ink);
    setColour(juce::TextButton::textColourOnId, paper);
    setColour(juce::ComboBox::textColourId, ink);
    setColour(juce::ComboBox::arrowColourId, ink);
    setColour(juce::PopupMenu::backgroundColourId, panel);
    setColour(juce::PopupMenu::textColourId, ink);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colours::transparentBlack);
    setColour(juce::PopupMenu::highlightedTextColourId, ink);
    setColour(juce::TooltipWindow::backgroundColourId, ink);
    setColour(juce::TooltipWindow::textColourId, paper);
    setColour(juce::TooltipWindow::outlineColourId, ink);
}

juce::Button* Editor::Skin::createDocumentWindowButton(int type)
{
    if (type != juce::DocumentWindow::minimiseButton && type != juce::DocumentWindow::closeButton)
        return LookAndFeel_V4::createDocumentWindowButton(type);

    const bool closing = type == juce::DocumentWindow::closeButton;
    const auto title = closing ? "Close" : "Minimize";
    auto button = std::make_unique<juce::TextButton>();
    button->setTitle(title);
    button->setTooltip(title);
    button->getProperties().set("icon", closing ? "close" : "minimize");
    return button.release();
}

juce::Font Editor::Skin::getTextButtonFont(juce::TextButton&, int) { return editorFont(12); }
juce::Font Editor::Skin::getComboBoxFont(juce::ComboBox&) { return editorFont(13); }
juce::Font Editor::Skin::getPopupMenuFont() { return editorFont(14); }
juce::Font Editor::Skin::getLabelFont(juce::Label& label) { return editorFont(label.getFont().getHeight()); }

void Editor::Skin::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                        bool hover, bool down)
{
    const int glyph = static_cast<int>(b.getProperties().getWithDefault("glyph", -1));
    if (glyph >= 0)
    {
        if (hover || b.hasKeyboardFocus(false))
        {
            g.setColour(pastel(glyph).withAlpha(.72f));
            g.fillRoundedRectangle(b.getLocalBounds().toFloat().reduced(1), 4);
        }
        pixel(g, glyph, b.getWidth() / 2 - 7, b.getHeight() / 2 - 7, 2, glyph < 4 ? moss : clay);
        return;
    }
    auto base = b.findColour(b.getToggleState() ? juce::TextButton::buttonOnColourId
                                               : juce::TextButton::buttonColourId);
    if (b.getProperties().getWithDefault("playing", false))
        base = clay;
    if (!b.isEnabled())
        base = base.interpolatedWith(paper, 0.82f);
    else if (hover)
        base = base.interpolatedWith(b.getToggleState() ? paper : ink, 0.12f);
    if (down)
        base = base.darker(0.14f);
    auto bounds = b.getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(base);
    g.fillRoundedRectangle(bounds, 4.0f);
    g.setColour(b.hasKeyboardFocus(false) ? clay : line);
    g.drawRoundedRectangle(bounds, 4.0f, 1.0f);
    if (b.getProperties().getWithDefault("stepOverride", false))
    {
        g.setColour(juce::Colour(0xffdcb37e));
        g.fillRect(bounds.getRight() - 8.0f, bounds.getY() + 5.0f, 4.0f, 4.0f);
    }
    const auto icon = b.getProperties().getWithDefault("icon", "").toString();
    if (icon.isEmpty())
        return;
    const auto center = b.getLocalBounds().getCentre().toFloat();
    g.setColour(b.getToggleState() ? paper : ink);
    if (icon == "config")
    {
        const auto x = center.x;
        g.drawEllipse(x - 4.5f, center.y - 4.5f, 9.0f, 9.0f, 1.5f);
        g.fillEllipse(x - 1.2f, center.y - 1.2f, 2.4f, 2.4f);
        for (int i = 0; i < 8; ++i)
        {
            const float dx = std::cos(i * 0.785398f);
            const float dy = std::sin(i * 0.785398f);
            g.drawLine(x + dx * 4, center.y + dy * 4, x + dx * 6.5f, center.y + dy * 6.5f, 1.5f);
        }
    }
    else if (icon == "fullscreen")
    {
        for (const float x : {-1.0f, 1.0f})
            for (const float y : {-1.0f, 1.0f})
            {
                g.drawLine(center.x + x * 2, center.y + y * 5, center.x + x * 6, center.y + y * 5, 1.4f);
                g.drawLine(center.x + x * 6, center.y + y * 5, center.x + x * 6, center.y + y * 1, 1.4f);
            }
    }
    else if (icon == "minimize")
        g.drawLine(center.x - 6, center.y + 3, center.x + 6, center.y + 3, 1.4f);
    else if (icon == "close")
    {
        g.drawLine(center.x - 4.5f, center.y - 4.5f, center.x + 4.5f, center.y + 4.5f, 1.4f);
        g.drawLine(center.x - 4.5f, center.y + 4.5f, center.x + 4.5f, center.y - 4.5f, 1.4f);
    }
    else if (icon == "play" || icon == "stop")
    {
        if (icon == "stop")
            g.fillRoundedRectangle(center.x - 4.5f, center.y - 4.5f, 9.0f, 9.0f, 1.0f);
        else
        {
            juce::Path triangle;
            triangle.addTriangle(center.x - 3.5f, center.y - 5.5f, center.x - 3.5f, center.y + 5.5f,
                                 center.x + 5.0f, center.y);
            g.fillPath(triangle);
        }
    }
    else if (icon == "latch")
    {
        g.drawRoundedRectangle(center.x - 4.5f, center.y - 0.5f, 9.0f, 6.0f, 1.0f, 1.4f);
        juce::Path shackle;
        const float left = center.x - 2.5f, top = center.y - 5.5f;
        shackle.startNewSubPath(left, center.y - 0.5f);
        shackle.lineTo(left, top + 2.5f);
        shackle.quadraticTo(left + 2.5f, top - 2.0f, left + 5.0f, top + 2.5f);
        shackle.lineTo(left + 5.0f, center.y - 0.5f);
        g.strokePath(shackle, juce::PathStrokeType(1.4f));
    }
    else if (icon == "tap")
    {
        g.drawEllipse(center.x - 6, center.y - 6, 12, 12, 1.2f);
        g.drawLine(center.x, center.y, center.x + 3, center.y - 3, 1.4f);
        g.drawLine(center.x, center.y, center.x - 2, center.y, 1.4f);
    }
    else if (icon == "panic")
    {
        g.drawEllipse(center.x - 6, center.y - 6, 12, 12, 1.2f);
        g.drawLine(center.x, center.y - 3, center.x, center.y + 0.5f, 1.4f);
        g.fillEllipse(center.x - 0.8f, center.y + 2.0f, 1.6f, 1.6f);
    }
}

void Editor::Skin::drawPopupMenuItemWithOptions(juce::Graphics& g, const juce::Rectangle<int>& area,
                                                 bool hovered, const juce::PopupMenu::Item& item,
                                                 const juce::PopupMenu::Options& options)
{
    if (!item.isSeparator && !item.isSectionHeader && item.itemID > 0)
    {
        g.setColour(pastel(item.itemID).withAlpha(hovered ? .62f : item.isTicked ? .45f : .19f));
        g.fillRoundedRectangle(area.toFloat().reduced(3.0f, 1.0f), 3.0f);
    }
    juce::LookAndFeel_V4::drawPopupMenuItemWithOptions(g, area, hovered, item, options);
}

void Editor::Skin::drawComboBox(juce::Graphics& g, int width, int height, bool, int, int, int, int,
                               juce::ComboBox& box)
{
    const auto selected = pastel(box.getSelectedItemIndex()).withAlpha(box.isEnabled() ? .42f : .16f);
    card(g, {0, 0, width, height}, panel.overlaidWith(selected));
    const auto x = static_cast<float>(width - 14);
    const auto y = height * 0.48f;
    g.setColour(box.hasKeyboardFocus(false) ? clay : secondary);
    g.drawLine(x - 3, y - 1, x, y + 2, 1.2f);
    g.drawLine(x, y + 2, x + 3, y - 1, 1.2f);
}

void Editor::Skin::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h,
                                   float position, float start, float stop, juce::Slider& slider)
{
    const bool large = slider.getProperties().getWithDefault("macro", false);
    const bool effect = slider.getProperties().getWithDefault("effect", false);
    const auto accent = effect ? clay : moss;
    const auto radius = std::min(static_cast<float>(w) * 0.45f, static_cast<float>(h) * 0.46f) - 2.0f;
    const float cx = x + w * 0.5f, cy = y + h * 0.5f;
    const bool over = large && slider.getValue() > 1.0;
    if (large)
    {
        start = juce::MathConstants<float>::pi;
        stop = start + juce::MathConstants<float>::twoPi;
        position = static_cast<float>(slider.getValue() - (over ? 1.0 : 0.0));
    }
    const auto angle = start + position * (stop - start);
    juce::Path arc;
    arc.addCentredArc(cx, cy, radius, radius, 0.0f, start, stop, true);
    g.setColour(over ? accent.withAlpha(.42f) : line);
    g.strokePath(arc, juce::PathStrokeType(large ? 2.2f : 1.6f));
    if (position > 0.002f)
    {
        juce::Path filled;
        filled.addCentredArc(cx, cy, radius, radius, 0.0f, start, angle, true);
        g.setColour(accent);
        g.strokePath(filled, juce::PathStrokeType(large ? 2.8f : 1.9f));
    }
    const auto disc = radius * 0.76f;
    const juce::Rectangle<float> face(cx - disc, cy - disc, disc * 2, disc * 2);
    g.setColour(large ? (effect ? blush : sage) : header);
    g.fillEllipse(face);
    g.setColour(slider.isMouseOverOrDragging() ? accent : line.darker(0.11f));
    g.drawEllipse(face, 1.0f);
    g.setColour(accent);
    const auto dx = std::sin(angle), dy = -std::cos(angle);
    g.drawLine(cx + dx * disc * 0.54f, cy + dy * disc * 0.54f,
               cx + dx * disc * 0.81f, cy + dy * disc * 0.81f, large ? 2.4f : 1.6f);
}

void Editor::refreshTurtle()
{
    auto image = juce::ImageFileFormat::loadFrom(turtleImageFile());
#if JUCE_MAC
    if (!image.isValid())
    {
        const auto font = juce::Font(juce::FontOptions("Apple Color Emoji", 30.0f, juce::Font::plain));
        const auto face = font.getTypefacePtr();
        if (face != nullptr && face->getName() == "Apple Color Emoji")
        {
            juce::Image glyph(juce::Image::ARGB, 36, 36, true, juce::SoftwareImageType{});
            {
                juce::Graphics graphics(glyph);
                graphics.setFont(font);
                graphics.drawText(juce::String::charToString(0x1f422), glyph.getBounds(), juce::Justification::centred);
            }
            if (!glyph.getPixelAt(18, 18).isTransparent())
                image = std::move(glyph);
        }
    }
#endif
    if (!image.isValid())
        image = juce::ImageCache::getFromMemory(tessel_art::tessel_png, tessel_art::tessel_pngSize);

    int left = image.getWidth(), top = image.getHeight(), right = 0, bottom = 0;
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth(); ++x)
            if (image.getPixelAt(x, y).getAlpha() >= 32)
            {
                left = std::min(left, x);
                top = std::min(top, y);
                right = std::max(right, x + 1);
                bottom = std::max(bottom, y + 1);
            }

    constexpr int rasterSize = 24;
    juce::Image raster(juce::Image::ARGB, rasterSize, rasterSize, true, juce::SoftwareImageType{});
    if (left < right && top < bottom)
    {
        juce::Graphics graphics(raster);
        graphics.setImageResamplingQuality(juce::Graphics::mediumResamplingQuality);
        const auto cropped = image.getClippedImage({left, top, right - left, bottom - top});
        graphics.drawImageWithin(cropped, 0, 0, rasterSize, rasterSize, juce::RectanglePlacement::centred);
    }
    const auto channel = [](int value) { return static_cast<juce::uint8>((value * 3 + 127) / 255 * 85); };
    for (int y = 0; y < raster.getHeight(); ++y)
        for (int x = 0; x < raster.getWidth(); ++x)
        {
            const auto pixel = raster.getPixelAt(x, y);
            raster.setPixelAt(x, y, {channel(pixel.getRed()), channel(pixel.getGreen()), channel(pixel.getBlue()),
                                     pixel.getAlpha()});
        }
    appIcon = std::move(raster);
    repaint();
}

Editor::Editor(Processor& p) : AudioProcessorEditor(p), processor(p)
{
    refreshTurtle();
    setLookAndFeel(&skin);
    setOpaque(true);
    setSize(designWidth, designHeight);
    setResizable(true, true);
    setResizeLimits(864, 573, 2160, 1432);
    getConstrainer()->setFixedAspectRatio(static_cast<double>(designWidth) / designHeight);

    bind(mode, "mode");
    bind(order, "order");
    bind(division, "division");
    bind(octave, "octave");
    bind(slice, "slice");
    bind(playMode, "playmode");
    bind(cycle, "cycle");
    bind(key, "key");
    bind(scaleSelector, "scale");
    bind(chord, "chord");
    bind(inversion, "inversion");
    bind(sampleRoot, "sample_root");
    bind(filter, "filter");
    filter.setTooltip("Choose filter type / Right-click for cutoff and resonance");
    filter.addMouseListener(this, true);
    bind(perfect, "perfect");
    perfect.setTooltip("Quantize played notes and chords to the selected key and scale");
    sampleRoot.setTooltip("Pitch at which the slice plays at its original speed in Tune, Chroma and Chords");
    cycle.setTooltip("Set the number of enabled steps or follow the DAW bar");
    bind(arp, "arp");
    arp.setTooltip("Arpeggiate held MIDI notes");
    for (int i = 0; i < 16; ++i)
    {
        auto& step = steps[static_cast<size_t>(i)];
        step.edit = [this, i] { showStepDetails(i); };
        step.setButtonText(juce::String(i + 1).paddedLeft('0', 2));
        step.setTooltip("Click to toggle / right-click to edit step " + juce::String(i + 1));
        step.setColour(juce::TextButton::buttonOnColourId, moss);
        bind(step, Processor::stepId(i));
    }

    for (size_t i = 0; i < macros.size(); ++i)
    {
        auto& knob = macros[i];
        knob.getProperties().set("effect", i >= 4);
        bindExtendedKnob(i);
        auto& details = macroButtons[i];
        details.getProperties().set("glyph", static_cast<int>(i));
        details.setTitle(juce::String(macroNames[i]) + " settings");
        details.setTooltip(juce::String("Configure ") + macroNames[i]);
        details.onClick = [this, i] { showMacroDetails(i); };
        addAndMakeVisible(details);
        knob.setTooltip(knob.getTooltip() + " / Right-click for settings and MIDI learn");
        knob.addMouseListener(this, false);
    }
    for (size_t i = 0; i < synth.size(); ++i)
        bind(synth[i], synthIds[i], synthNames[i], false);
    bind(bpm, "bpm", "Internal tempo", false);
    bpm.setTooltip("Internal tempo / Right-click for DAW sync");
    bpm.addMouseListener(this, false);
    bind(swing, "swing", "Swing", false);
    bind(gate, "gate", "Gate length", false);

    for (auto* button : {&play, &stop, &open, &demo})
    {
        addAndMakeVisible(*button);
        button->setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }
    play.getProperties().set("icon", "play");
    play.setTitle("Play preview");
    stop.getProperties().set("icon", "stop");
    stop.setTitle("Stop preview");
    stop.setTooltip("Stop the built-in preview");
    play.setColour(juce::TextButton::buttonOnColourId, moss);
    play.setTooltip("Play a built-in phrase or arpeggiate your held keys");
    play.onClick = [this] { processor.preview.store(true, std::memory_order_relaxed); };
    stop.onClick = [this] { processor.preview.store(false, std::memory_order_relaxed); };
    open.onClick = [this] { openSample(); };
    for (auto* control : {&editSlices, &zoomOut, &zoomIn, &zoomFit})
        addAndMakeVisible(*control);
    bind(snapSlices, "slice_snap");
    editSlices.setTooltip("Edit markers / Double-click adds, drag moves, right-click removes");
    editSlices.onClick = [this]
    {
        processor.setManualSlicesEnabled(processor.value("manual_slices") <= 0.5f);
        refreshSampleView();
    };
    snapSlices.setTooltip("Snap edited markers to nearby zero crossings");
    zoomIn.setTooltip("Zoom into the waveform / Use Shift + wheel to pan");
    zoomOut.setTooltip("Zoom out of the waveform");
    zoomFit.setTooltip("Show the entire audio file");
    zoomIn.onClick = [this] { zoomWave(1.75, .5f); };
    zoomOut.onClick = [this] { zoomWave(1.0 / 1.75, .5f); };
    zoomFit.onClick = [this] { setWaveViewport(0, sample.length); };
    const auto transition = [this](juce::Slider& control, const char* id, const char* label)
    {
        control.setSliderStyle(juce::Slider::LinearHorizontal);
        control.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        control.setTitle(label);
        control.setTooltip(label);
        control.setColour(juce::Slider::trackColourId, moss.withAlpha(.64f));
        control.setColour(juce::Slider::thumbColourId, moss);
        addAndMakeVisible(control);
        sliderBindings.push_back(std::make_unique<SliderAttachment>(processor.parameters, id, control));
    };
    transition(sliceFade, "slice_xfade", "Slice crossfade in milliseconds");
    transition(sliceBlur, "slice_blur", "Smear the edges of slices independently of the global Blur");
    demo.onClick = [this] { showSamples(); };
    addAndMakeVisible(update);
    update.getProperties().set("icon", "config");
    update.setButtonText({});
    update.setTitle("Config");
    update.setTooltip("Configuration, devices and updates");
    update.onClick = [this] { showConfigMenu(); };

    keyboard.setOctaveForMiddleC(4);
    keyboard.setAvailableRange(48, 84);
    keyboard.setScrollButtonsVisible(false);
    keyboard.setColour(juce::MidiKeyboardComponent::whiteNoteColourId, panel);
    keyboard.setColour(juce::MidiKeyboardComponent::blackNoteColourId, ink);
    keyboard.setColour(juce::MidiKeyboardComponent::keySeparatorLineColourId, line);
    keyboard.setColour(juce::MidiKeyboardComponent::keyDownOverlayColourId, clay.withAlpha(0.67f));
    keyboard.setColour(juce::MidiKeyboardComponent::textLabelColourId, secondary);
    addAndMakeVisible(keyboard);
    setupPerformanceControls();
    voiceSettings.setButtonText("Voice settings");
    voiceSettings.setTooltip("Voice limit, glide and legato");
    voiceSettings.edit = voiceSettings.onClick = [this] { showVoiceSettings(); };
    addAndMakeVisible(voiceSettings);
    setupCapture();
    refreshSampleView();
    resized();
    startTimerHz(24);
}

Editor::~Editor()
{
    macroPanel.reset();
    macroPanelContent.reset();
    detachWindowControls();
    savePerformancePreferences();
    releaseComputerKeys(true);
    removeKeyListener(this);
    processor.audition.store(-1, std::memory_order_relaxed);
    setLookAndFeel(nullptr);
}

void Editor::bind(juce::Slider& slider, const char* id, const juce::String& title, bool large)
{
    slider.getProperties().set("macro", large);
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    slider.setMouseDragSensitivity(190);
    slider.setTitle(title);
    slider.setTooltip(title + " - drag to adjust, double-click to reset");
    addAndMakeVisible(slider);
    sliderBindings.push_back(std::make_unique<SliderAttachment>(processor.parameters, id, slider));
    slider.textFromValueFunction = [key = juce::String(id)](double value) { return knobText(key, value); };
}

void Editor::bind(juce::ComboBox& combo, const char* id)
{
    auto* parameter = static_cast<juce::AudioParameterChoice*>(processor.parameters.getParameter(id));
    combo.addItemList(parameter->choices, 1);
    combo.setTitle(parameter->getName(64));
    addAndMakeVisible(combo);
    comboBindings.push_back(std::make_unique<ComboAttachment>(processor.parameters, id, combo));
}

void Editor::bind(juce::TextButton& button, const juce::String& id)
{
    button.setClickingTogglesState(true);
    button.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    addAndMakeVisible(button);
    buttonBindings.push_back(std::make_unique<ButtonAttachment>(processor.parameters, id, button));
}

juce::AffineTransform Editor::designTransform() const
{
    return juce::AffineTransform::scale(getWidth() / static_cast<float>(designWidth),
                                        getHeight() / static_cast<float>(designHeight));
}

void Editor::resized()
{
    const auto transform = designTransform();
    const auto place = [transform](juce::Component& component, juce::Rectangle<int> box)
    {
        component.setTransform({});
        component.setBounds(box);
        component.setTransform(transform);
    };
    const auto placeLower = [&place](juce::Component& component, juce::Rectangle<int> box)
    {
        place(component, box.translated(0, lowerOffset));
    };
    place(mode, {34, 114, 186, 30});
    place(division, {234, 114, 72, 30});
    place(order, {317, 114, 102, 30});
    place(octave, {430, 114, 76, 30});
    place(swing, {520, 106, 52, 32});
    place(gate, {588, 106, 52, 32});
    place(bpm, {657, 106, 68, 32});
    place(arp, {739, 114, 47, 30});
    place(voiceSettings, {792, 114, 107, 30});

    place(playMode, {34, 178, 119, 29});
    place(cycle, {165, 178, 84, 29});
    place(perfect, {261, 178, 116, 29});
    place(key, {389, 178, 58, 29});
    place(scaleSelector, {458, 178, 130, 29});
    place(chord, {600, 178, 118, 29});
    place(inversion, {730, 178, 73, 29});
    place(sampleRoot, {815, 178, 84, 29});
    place(filter, {912, 178, 134, 29});
    place(update, {85, 25, 30, 26});
    place(presets, {121, 25, 77, 26});
    place(captureButton, {336, 35, 83, 26});
    place(cycleCapture, {425, 35, 83, 26});
    place(dragMidi, {514, 35, 86, 26});
    place(dragWav, {606, 35, 86, 26});
    place(tap, {815, 36, 25, 25});
    place(latch, {857, 36, 25, 25});
    place(play, {899, 36, 25, 25});
    place(stop, {941, 36, 25, 25});
    place(panic, {983, 36, 25, 25});
    place(headerFullscreen, {1032, 20, 32, 29});
    positionFullscreenButton();
    for (int i = 0; i < 16; ++i)
        place(steps[static_cast<size_t>(i)], {34 + i * 62 + (i / 4) * 5, 221, 57, 30});

    for (int i = 0; i < 8; ++i)
    {
        const int center = (i < 4 ? 88 : 606) + (i % 4) * 128;
        placeLower(macros[static_cast<size_t>(i)], {center - 41, 273, 82, 60});
        placeLower(macroButtons[static_cast<size_t>(i)], {center - 13, 253, 26, 22});
    }
    for (size_t i = 0; i < synth.size(); ++i)
        placeLower(synth[i], {35 + static_cast<int>(i) * 57, 585, 54, 37});
    placeLower(editSlices, {463, 401, 54, 27});
    placeLower(snapSlices, {523, 401, 55, 27});
    placeLower(zoomOut, {586, 401, 24, 27});
    placeLower(zoomIn, {614, 401, 24, 27});
    placeLower(zoomFit, {642, 401, 28, 27});
    placeLower(slice, {675, 401, 134, 27});
    placeLower(sliceFade, {111, 519, 88, 16});
    placeLower(sliceBlur, {325, 519, 88, 16});
    placeLower(demo, {818, 401, 102, 27});
    placeLower(open, {929, 401, 117, 27});
    placeLower(keyboard, {631, 574, 415, 63});
    keyboard.setKeyWidth(415.0f / 22.0f);
}

void Editor::paint(juce::Graphics& g)
{
    g.fillAll(paper);
    g.addTransform(designTransform());
    g.setColour(paper);
    g.fillRect(0, 0, designWidth, designHeight);
    g.setColour(header);
    g.fillRect(0, 0, 1080, 76);
    g.setColour(line);
    g.drawHorizontalLine(75, 0, 1080);
    for (int y = 81; y < 650 + lowerOffset; y += 12)
        for (int x = 4; x < 1080; x += 12)
            g.fillRect(x, y, 1, 1);

    g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);
    g.drawImageWithin(appIcon, 24, 14, 48, 48, juce::RectanglePlacement::centred);
    const int learning = processor.learningMacro();
    if (learning >= 0)
        text(g, "Move CC / " + juce::String(macroNames[static_cast<size_t>(learning)]),
             {209, 25, 116, 26}, 11, clay);
    else if (presetName != "Session")
        text(g, presetName, {209, 25, 116, 26}, 11, secondary);

    text(g, "SESSION", {336, 14, 77, 16}, 11, ink);
    text(g, captureMessage, {425, 14, 267, 16}, 11, secondary);
    text(g, "MIDI", {815, 14, 30, 16}, 11, ink);
    g.setColour(midiMeter > 0.1f ? moss : line);
    g.fillEllipse(850.0f, 18.0f, 8.0f, 8.0f);
    text(g, "SIGNAL", {875, 14, 49, 16}, 11, ink);
    const auto levelDb = juce::Decibels::gainToDecibels(meter, -48.0f);
    for (int i = 0; i < 12; ++i)
    {
        const auto active = levelDb > -48.0f + i * 4.0f;
        g.setColour(active ? (i >= 10 ? clay : moss) : line);
        g.fillRoundedRectangle(925.0f + i * 7.0f, 17.0f, 5.0f, 10.0f, 1.0f);
    }

    const auto pointer = getMouseXYRelative().toFloat().transformedBy(designTransform().inverted()).toInt();
    const auto section = [&](juce::Rectangle<int> box, int tint, int offset)
    {
        const auto color = pastel(tint);
        const bool hovering = box.translated(0, offset).contains(pointer) && isMouseOver(true);
        card(g, box, panel.interpolatedWith(color, hovering ? .34f : .08f));
    };
    section({22, 84, 1036, 179}, 2, 0);
    text(g, "ENGINE", {34, 93, 186, 17}, 11, secondary);
    text(g, "RATE", {234, 93, 76, 17}, 11, secondary);
    text(g, "DIRECTION", {317, 93, 102, 17}, 11, secondary);
    text(g, "SPAN", {430, 93, 76, 17}, 11, secondary);
    text(g, "SWING", {520, 93, 52, 17}, 11, secondary, juce::Justification::centred);
    text(g, "GATE", {588, 93, 52, 17}, 11, secondary, juce::Justification::centred);
    text(g, "TEMPO", {657, 93, 68, 17}, 11, secondary, juce::Justification::centred);
    text(g, knobText("swing", swing.getValue()), {520, 137, 52, 16}, 11, secondary, juce::Justification::centred);
    text(g, knobText("gate", gate.getValue()), {588, 137, 52, 16}, 11, secondary, juce::Justification::centred);
    text(g, knobText("bpm", processor.effectiveTempo.load(std::memory_order_relaxed)), {657, 137, 68, 16}, 11, secondary, juce::Justification::centred);
    g.setColour(line);
    g.drawHorizontalLine(154, 34, 1046);
    text(g, "PLAY MODE", {34, 158, 119, 17}, 11, secondary);
    text(g, "CYCLE", {165, 158, 84, 17}, 11, secondary);
    text(g, "PITCH LOCK", {261, 158, 116, 17}, 11, secondary);
    text(g, "KEY", {389, 158, 58, 17}, 11, secondary);
    text(g, "SCALE", {458, 158, 130, 17}, 11, secondary);
    if (chord.isVisible())
        text(g, "CHORD TYPE", {600, 158, 118, 17}, 11, secondary);
    if (inversion.isVisible())
        text(g, "INVERT", {730, 158, 73, 17}, 11, secondary);
    if (sampleRoot.isVisible())
        text(g, "SAMPLE ROOT", {815, 158, 84, 17}, 11, secondary);
    text(g, "FILTER SHAPE", {912, 158, 134, 17}, 11, secondary);
    g.setColour(line);
    g.drawHorizontalLine(214, 34, 1046);

    g.addTransform(juce::AffineTransform::translation(0.0f, lowerOffset));
    section({22, 223, 508, 163}, 0, lowerOffset);
    section({540, 223, 518, 163}, 4, lowerOffset);
    text(g, "GESTURE", {34, 239, 118, 18}, 12, moss);
    text(g, "TEXTURE", {552, 239, 118, 18}, 12, clay);
    for (int i = 0; i < 8; ++i)
    {
        const auto center = (i < 4 ? 88 : 606) + (i % 4) * 128;
        const auto amount = macros[static_cast<size_t>(i)].getValue();
        const bool burning = amount > 1.0;
        if (burning)
            drawBurn(g, i, center, static_cast<float>(amount - 1.0));
        text(g, knobText(macroIds[static_cast<size_t>(i)], amount) + (burning ? " BURN" : ""),
             {center - 46, 333, 92, 17}, 11, i < 4 ? moss : clay, juce::Justification::centred);
        text(g, macroNames[static_cast<size_t>(i)], {center - 50, 350, 100, 19}, 14, ink, juce::Justification::centred);
        text(g, captions[static_cast<size_t>(i)], {center - 60, 368, 120, 13}, 11, secondary, juce::Justification::centred);
    }

    section({22, 394, 1036, 147}, 3, lowerOffset);
    text(g, "SAMPLE / SLICES", {34, 401, 145, 26}, 12, ink);
    const auto description = feedback.isNotEmpty() ? feedback
        : (sample.length == 0 ? juce::String{} : sample.name + "   " + juce::String(sample.seconds, 2) + " s   "
                                                       + juce::String(sample.slices.count) + " slices");
    text(g, description, {180, 401, 277, 26}, 12, feedback.isEmpty() ? secondary : clay);
    drawWave(g);
    text(g, "SLICE FADE", {34, 519, 77, 16}, 10, secondary);
    text(g, knobText("slice_xfade", sliceFade.getValue()), {205, 519, 53, 16}, 10, secondary);
    text(g, "SLICE BLUR", {253, 519, 70, 16}, 10, secondary);
    text(g, knobText("slice_blur", sliceBlur.getValue()), {419, 519, 50, 16}, 10, secondary);
    section({22, 549, 1036, 102}, 6, lowerOffset);
    text(g, "KEYS / MIDI", {631, 554, 174, 18}, 11, secondary);
    for (size_t i = 0; i < synth.size(); ++i)
    {
        const auto x = 35 + static_cast<int>(i) * 57;
        text(g, synthNames[i], {x, 570, 54, 17}, 11, ink, juce::Justification::centred);
        text(g, knobText(synthIds[i], synth[i].getValue()), {x, 622, 54, 15},
             11, secondary, juce::Justification::centred);
    }
    g.setColour(line);
    g.drawVerticalLine(616, 559, 641);


}

void Editor::refreshSampleView()
{
    auto next = processor.sampleView();
    const bool changed = next.generation != sample.generation;
    sample = std::move(next);
    if (changed)
    {
        draggingMarker = -1;
        setWaveViewport(0, sample.length);
    }
}

void Editor::setWaveViewport(int first, int frames)
{
    if (sample.length <= 0)
    {
        waveFirst = waveFrames = 0;
        wavePeaks = {};
        return;
    }
    waveFrames = std::clamp(frames, std::min(32, sample.length), sample.length);
    waveFirst = std::clamp(first, 0, sample.length - waveFrames);
    wavePeaks = processor.zoomPeaks(waveFirst, waveFirst + waveFrames);
    repaint();
}

void Editor::zoomWave(double factor, float anchor)
{
    if (sample.length <= 0 || waveFrames <= 0)
        return;
    anchor = std::clamp(anchor, 0.0f, 1.0f);
    factor = std::clamp(factor, .125, 8.0);
    const int next = std::clamp(juce::roundToInt(waveFrames / factor), std::min(32, sample.length), sample.length);
    const int first = waveFirst + juce::roundToInt((waveFrames - next) * anchor);
    setWaveViewport(first, next);
}

juce::Point<int> Editor::wavePoint(const juce::MouseEvent& event) const
{
    return event.position.transformedBy(designTransform().inverted()).toInt() - juce::Point<int>{0, lowerOffset};
}

int Editor::waveFrame(int x) const
{
    const auto area = waveBounds.reduced(8, 7);
    return std::clamp(waveFirst + juce::roundToInt(static_cast<double>(x - area.getX()) * waveFrames / area.getWidth()),
                      0, sample.length - 1);
}

int Editor::findMarker(int x) const
{
    const auto area = waveBounds.reduced(8, 7);
    int distance = 8, marker = -1;
    for (int i = 1; i < sample.slices.count; ++i)
    {
        const auto frame = sample.slices.points[static_cast<size_t>(i)];
        if (frame < waveFirst || frame >= waveFirst + waveFrames)
            continue;
        const int at = area.getX() + juce::roundToInt(static_cast<double>(frame - waveFirst) * area.getWidth() / waveFrames);
        if (const auto delta = std::abs(x - at); delta < distance)
        {
            marker = i;
            distance = delta;
        }
    }
    return marker;
}

void Editor::drawWave(juce::Graphics& g)
{
    card(g, waveBounds, dragging ? blush : paper);
    const auto area = waveBounds.reduced(8, 7);
    if (sample.length <= 0 || waveFrames <= 0)
    {
        text(g, dragging ? "Release to import audio" : "Drop audio here or choose Samples", area, 13,
             secondary, juce::Justification::centred);
        return;
    }
    juce::Graphics::ScopedSaveState clipped(g);
    g.reduceClipRegion(area);
    const auto position = [&](int frame)
    {
        return area.getX() + area.getWidth() * ((frame - waveFirst) / static_cast<float>(waveFrames));
    };
    const int activeSlice = processor.activeSlice.load(std::memory_order_relaxed);
    for (int i = 0; i < sample.slices.count; ++i)
    {
        const auto x = position(sample.slices.points[static_cast<size_t>(i)]);
        const auto end = position(sample.slices.points[static_cast<size_t>(i + 1)]);
        g.setColour(i == activeSlice ? blush : (i % 2 == 0 ? sage.withAlpha(0.49f) : panel));
        g.fillRect(x, static_cast<float>(area.getY()), end - x, static_cast<float>(area.getHeight()));
    }
    g.setColour(line);
    g.drawHorizontalLine(area.getCentreY(), static_cast<float>(area.getX()), static_cast<float>(area.getRight()));
    g.setColour(moss);
    for (int i = 0; i < Processor::waveformSize; ++i)
    {
        const auto x = area.getX() + i * area.getWidth() / static_cast<float>(Processor::waveformSize);
        const auto height = wavePeaks[static_cast<size_t>(i)] * (area.getHeight() * 0.45f);
        g.drawLine(x, area.getCentreY() - height, x, area.getCentreY() + height, 1.5f);
    }
    const bool manual = processor.value("manual_slices") > 0.5f;
    for (int i = 0; i < sample.slices.count; ++i)
    {
        const int x = juce::roundToInt(position(sample.slices.points[static_cast<size_t>(i)]));
        if (x < area.getX() || x >= area.getRight())
            continue;
        const auto color = i == draggingMarker || i == activeSlice ? clay : secondary;
        g.setColour(color.withAlpha(.75f));
        g.drawVerticalLine(x, static_cast<float>(area.getY()), static_cast<float>(area.getBottom()));
        if (manual && i > 0)
            g.fillRoundedRectangle(x - 3.0f, static_cast<float>(area.getY()), 7.0f, 8.0f, 2.0f);
        text(g, juce::String(i + 1).paddedLeft('0', 2), {x + 5, area.getY(), 20, 13}, 10, color);
    }
}

void Editor::mouseDown(const juce::MouseEvent& event)
{
    if (event.mods.isPopupMenu() && (event.eventComponent == &filter || filter.isParentOf(event.eventComponent)))
    {
        showFilterSettings();
        return;
    }
    if (event.eventComponent == &bpm && event.mods.isPopupMenu())
    {
        showTempoMenu();
        return;
    }
    for (size_t i = 0; i < macros.size(); ++i)
        if (event.eventComponent == &macros[i])
        {
            if (event.mods.isPopupMenu())
                showMacroDetails(i);
            return;
        }

    const auto point = wavePoint(event);
    if (!waveBounds.contains(point) || waveFrames <= 0 || sample.slices.count == 0)
        return;
    const bool manual = processor.value("manual_slices") > .5f;
    const int marker = manual ? findMarker(point.x) : -1;
    if (event.mods.isPopupMenu())
    {
        if (marker >= 0)
        {
            processor.editSlice(sample.generation, Processor::SliceEdit::remove, marker, 0, false);
            refreshSampleView();
        }
        return;
    }
    if (marker >= 0)
    {
        draggingMarker = marker;
        return;
    }
    const auto end = sample.slices.points.begin() + sample.slices.count + 1;
    const auto position = std::upper_bound(sample.slices.points.begin(), end, waveFrame(point.x));
    processor.audition.store(static_cast<int>(position - sample.slices.points.begin()) - 1, std::memory_order_relaxed);
}

void Editor::mouseDrag(const juce::MouseEvent& event)
{
    if (draggingMarker < 0 || waveFrames <= 0 || processor.value("manual_slices") <= .5f)
        return;
    processor.editSlice(sample.generation, Processor::SliceEdit::move, draggingMarker,
                        waveFrame(wavePoint(event).x), snapSlices.getToggleState());
    refreshSampleView();
    repaint();
}

void Editor::mouseDoubleClick(const juce::MouseEvent& event)
{
    const auto point = wavePoint(event);
    if (!event.mods.isLeftButtonDown() || !waveBounds.contains(point) || waveFrames <= 0
        || processor.value("manual_slices") <= .5f || findMarker(point.x) >= 0)
        return;
    processor.audition.store(-1, std::memory_order_relaxed);
    processor.editSlice(sample.generation, Processor::SliceEdit::insert, 0, waveFrame(point.x), snapSlices.getToggleState());
    refreshSampleView();
    repaint();
}

void Editor::mouseUp(const juce::MouseEvent& event)
{
    if (event.eventComponent != this)
        return;
    draggingMarker = -1;
    processor.audition.store(-1, std::memory_order_relaxed);
}

void Editor::mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
    const auto point = wavePoint(event);
    if (!waveBounds.contains(point) || waveFrames <= 0)
    {
        juce::AudioProcessorEditor::mouseWheelMove(event, wheel);
        return;
    }
    if (event.mods.isShiftDown() || std::abs(wheel.deltaX) > std::abs(wheel.deltaY))
    {
        const float delta = wheel.deltaX != 0.0f ? wheel.deltaX : wheel.deltaY;
        setWaveViewport(waveFirst - juce::roundToInt(delta * waveFrames * .7f), waveFrames);
    }
    else if (wheel.deltaY != 0.0f)
    {
        const auto area = waveBounds.reduced(8, 7);
        zoomWave(std::exp(wheel.deltaY * 2.0), (point.x - area.getX()) / static_cast<float>(area.getWidth()));
    }
}

bool Editor::isInterestedInFileDrag(const juce::StringArray& files)
{
    return files.size() == 1 && juce::File(files[0]).hasFileExtension("wav;aiff;aif;flac;ogg");
}

void Editor::fileDragEnter(const juce::StringArray&, int, int)
{
    dragging = true;
    repaint();
}

void Editor::fileDragExit(const juce::StringArray&)
{
    dragging = false;
    repaint();
}

void Editor::filesDropped(const juce::StringArray& files, int, int)
{
    dragging = false;
    if (isInterestedInFileDrag(files))
        importSample(juce::File(files[0]));
}

void Editor::openSample()
{
    chooser = std::make_unique<juce::FileChooser>("Import audio", juce::File{}, "*.wav;*.aiff;*.aif;*.flac;*.ogg");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [editor = juce::Component::SafePointer<Editor>(this)](const juce::FileChooser& result)
    {
        if (editor && result.getResult().existsAsFile())
            editor->importSample(result.getResult());
    });
}

void Editor::handleLoad(juce::Result result)
{
    feedback = result.failed() ? result.getErrorMessage() : juce::String{};
    refreshSampleView();
    repaint();
}

void Editor::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounterHiRes();
    if (now >= nextReleaseCheck && !releaseBusy && !releaseInstalled)
    {
        nextReleaseCheck = now + 60.0 * 60.0 * 1000.0;
        checkUpdates(false);
    }
    refreshSampleView();
    refreshCapture();
    const bool manual = processor.value("manual_slices") > .5f;
    editSlices.setToggleState(manual, juce::dontSendNotification);
    editSlices.setEnabled(sample.length > 0);
    snapSlices.setEnabled(manual && sample.length > 0);
    slice.setEnabled(!manual);
    zoomIn.setEnabled(waveFrames > 32);
    zoomFit.setEnabled(waveFrames < sample.length);
    zoomOut.setEnabled(waveFrames < sample.length);
    keyboard.repaint();
    positionFullscreenButton();
    releaseComputerKeys(!hasKeyboardFocus(true));
    const auto activity = processor.midiActivity.load(std::memory_order_relaxed);
    midiMeter = activity != lastMidiActivity ? 1.0f : midiMeter * 0.82f;
    lastMidiActivity = activity;
    const auto next = processor.peak.load(std::memory_order_relaxed);
    meter = std::max(next, meter * 0.84f);
    const bool playing = processor.preview.load(std::memory_order_relaxed);
    play.setToggleState(playing, juce::dontSendNotification);
    stop.setEnabled(playing);
    const auto current = processor.activeStep.load(std::memory_order_relaxed);
    const int fixedLength = Processor::cycleLengths[static_cast<size_t>(processor.value("cycle"))];
    const int length = fixedLength > 0 ? fixedLength : processor.patternSteps.load(std::memory_order_relaxed);
    const bool chordMode = static_cast<int>(processor.value("playmode")) == chords;
    chord.setVisible(chordMode);
    inversion.setVisible(chordMode);
    sampleRoot.setVisible(static_cast<int>(processor.value("mode")) == samplerEngine
                          && static_cast<int>(processor.value("playmode")) != classic);
    for (int i = 0; i < 16; ++i)
    {
        auto& button = steps[static_cast<size_t>(i)];
        button.setEnabled(i < length);
        const bool overridden = processor.stepHasOverrides(i);
        if (static_cast<bool>(button.getProperties().getWithDefault("stepOverride", false)) != overridden)
        {
            button.getProperties().set("stepOverride", overridden);
            button.repaint();
        }
        const bool active = current == i && i < length;
        if (static_cast<bool>(button.getProperties().getWithDefault("playing", false)) != active)
        {
            button.getProperties().set("playing", active);
            button.setColour(juce::TextButton::textColourOffId, active ? paper : ink);
            button.repaint();
        }
    }
    repaint();
}
}

juce::AudioProcessorEditor* tessel::Processor::createEditor() { return new tessel::Editor(*this); }
