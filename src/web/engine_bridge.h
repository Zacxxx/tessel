#pragma once

namespace tessel::web
{
enum Parameter
{
    mode, tempo, division, steps, swing, gate, order, octave, arp, latch, preview,
    level, body, mind, soul, karma, color, glitch, ether, blur, burn, cutoff, resonance,
    attack, decay, sustain, release, play_mode, key, scale, perfect, chord, inversion, filter,
};
}

extern "C"
{
int tessel_init(double sample_rate);
void tessel_set(int parameter, float value);
void tessel_pattern(unsigned mask);
void tessel_note(int note, float velocity);
void tessel_panic();
void tessel_audition(int slice);
int tessel_step();
int tessel_played_slice();
const float* tessel_render(int frames);
int tessel_sample_prepare(int frames);
float* tessel_sample_channel(int channel);
int tessel_sample_commit(double rate, int grid);
int tessel_slice_map(int grid);
int tessel_slice_point(int index);
}
