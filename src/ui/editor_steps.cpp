#include "editor.h"

namespace tessel
{
void Editor::StepButton::mouseDown(const juce::MouseEvent& event)
{
    if (event.mods.isPopupMenu())
    {
        if (edit)
            edit();
        return;
    }
    TextButton::mouseDown(event);
}

void Editor::StepButton::mouseUp(const juce::MouseEvent& event)
{
    if (!event.mods.isPopupMenu())
        TextButton::mouseUp(event);
}

void Editor::StepButton::mouseDrag(const juce::MouseEvent& event)
{
    if (!event.mods.isPopupMenu())
        TextButton::mouseDrag(event);
}

void Editor::showStepDetails(int step)
{
    struct Panel final : juce::Component
    {
        Panel(Processor& processor, int step)
        {
            setSize(350, 258);
            title.setText("Step " + juce::String(step + 1).paddedLeft('0', 2), juce::dontSendNotification);
            title.setFont(juce::Font(juce::FontOptions(19.0f, juce::Font::bold)));
            title.setBounds(14, 8, 205, 30);
            addAndMakeVisible(title);
            enabled.setBounds(236, 10, 96, 27);
            addAndMakeVisible(enabled);
            enabledAttachment = std::make_unique<ButtonAttachment>(processor.parameters, Processor::stepId(step), enabled);

            const auto paramId = [&](int control) { return Processor::stepControlId(step, control); };
            const auto attachChoice = [&](juce::ComboBox& box, int control, int y)
            {
                const auto* param = static_cast<juce::AudioParameterChoice*>(processor.parameters.getParameter(paramId(control)));
                box.addItemList(param->choices, 1);
                box.setBounds(141, y, 191, 26);
                addAndMakeVisible(box);
                return std::make_unique<ComboAttachment>(processor.parameters, paramId(control), box);
            };
            const auto attachSlider = [&](juce::Slider& slider, int control, int y)
            {
                slider.setSliderStyle(juce::Slider::LinearHorizontal);
                slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 62, 24);
                slider.setBounds(141, y, 192, 26);
                addAndMakeVisible(slider);
                return std::make_unique<SliderAttachment>(processor.parameters, paramId(control), slider);
            };
            constexpr std::array names{"Sample slice", "Pitch", "Direction", "Probability", "Repeats"};
            for (size_t i = 0; i < labels.size(); ++i)
            {
                labels[i].setText(names[i], juce::dontSendNotification);
                labels[i].setBounds(14, 47 + static_cast<int>(i) * 34, 121, 26);
                addAndMakeVisible(labels[i]);
            }
            sliceAttachment = attachChoice(slice, 0, 47);
            pitchAttachment = attachSlider(pitch, 1, 81);
            directionAttachment = attachChoice(direction, 2, 115);
            probabilityAttachment = attachSlider(probability, 3, 149);
            repeatsAttachment = attachSlider(repeats, 4, 183);
            pitch.textFromValueFunction = [](double value)
            {
                return juce::String(juce::roundToInt(value)) + " st";
            };
            probability.textFromValueFunction = [](double value)
            {
                return juce::String(juce::roundToInt(value * 100.0)) + "%";
            };
            probability.valueFromTextFunction = [](const juce::String& text)
            {
                return text.getDoubleValue() / 100.0;
            };
            pitch.updateText();
            probability.updateText();
            hint.setText("Slice and direction apply to CUT. Auto follows the arp.", juce::dontSendNotification);
            hint.setFont(juce::Font(juce::FontOptions(12.0f)));
            hint.setBounds(14, 222, 321, 23);
            addAndMakeVisible(hint);
        }

        juce::Label title, hint;
        std::array<juce::Label, 5> labels;
        juce::ToggleButton enabled{"Enabled"};
        juce::ComboBox slice, direction;
        juce::Slider pitch, probability, repeats;
        std::unique_ptr<ButtonAttachment> enabledAttachment;
        std::unique_ptr<ComboAttachment> sliceAttachment, directionAttachment;
        std::unique_ptr<SliderAttachment> pitchAttachment, probabilityAttachment, repeatsAttachment;
    };

    macroPanel.reset();
    macroPanelContent = std::make_unique<Panel>(processor, step);
    auto& anchor = steps[static_cast<size_t>(step)];
    macroPanel = std::make_unique<juce::CallOutBox>(*macroPanelContent,
        getLocalArea(&anchor, anchor.getLocalBounds()), this);
    macroPanel->setVisible(true);
    macroPanel->enterModalState(true);
}
}
