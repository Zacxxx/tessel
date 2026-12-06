#pragma once

#include <array>

namespace tessel
{
struct MacroControl
{
    const char* id;
    const char* name;
    float minimum, maximum, initial, interval;
};

inline constexpr std::array<std::array<MacroControl, 3>, 8> macroControls{{
    {{{"body_sub", "Sub mix", 0, 1, .53f, .01f}, {"body_drive", "Drive", 0, 2, .8f, .01f},
      {"body_hold", "Pluck sustain", 0, 3.8f, 2.8f, .02f}}},
    {{{"mind_wander", "Note wander", 0, 1, .48f, .01f}, {"mind_fm", "FM influence", 0, 3, 1, .01f},
      {"mind_stride", "Wander radius", 1, 24, 24, 1}}},
    {{{"soul_width", "Stereo width", 0, 1, .84f, .01f}, {"soul_vibrato", "Vibrato depth", 0, 1.5f, .4f, .01f},
      {"soul_rate", "Vibrato rate (Hz)", .2f, 12, 4.7f, .1f}}},
    {{{"karma_rest", "Rest chance", 0, .8f, .21f, .01f}, {"karma_reverse", "Reverse chance", 0, 1, .12f, .01f},
      {"karma_accent", "Accent variation", 0, .9f, .45f, .01f}}},
    {{{"color_drive", "Saturation", 0, 5, 2.6f, .02f}, {"color_tone", "Filter brightness", 0, 2, 1.15f, .01f},
      {"color_fm", "FM brightness", 0, 4, 2.35f, .02f}}},
    {{{"glitch_bass", "Preserve bass", 0, 1, 0, .01f}, {"glitch_rate", "Hold length (samples)", 1, 96, 32, 1},
      {"glitch_repeat", "Repeats per step", 2, 12, 5, 1}}},
    {{{"ether_rate", "Echo length (beats)", .125f, 2, .75f, .025f}, {"ether_feedback", "Feedback", 0, .76f, .56f, .01f},
      {"ether_spread", "Stereo offset", 0, 1, 1.0f / 3.0f, .01f}}},
    {{{"blur_attack", "Attack softening", 0, 60, 22, 1}, {"blur_tone", "High cut", 0, .9f, .53f, .01f},
      {"blur_size", "Diffusion size", .3f, 2, 1, .01f}}}
}};

inline constexpr auto defaultMacroControls = []
{
    std::array<std::array<float, 3>, 8> result{};
    for (size_t i = 0; i < result.size(); ++i)
        for (size_t j = 0; j < result[i].size(); ++j)
            result[i][j] = macroControls[i][j].initial;
    return result;
}();
}
