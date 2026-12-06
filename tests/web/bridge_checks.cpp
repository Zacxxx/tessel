#include "web/engine_bridge.h"

#include <algorithm>
#include <cassert>
#include <cmath>

int main()
{
    assert(tessel_init(48000));
    const auto render_peak = [](int blocks) {
        float peak = 0;
        for (int i = 0; i < blocks; ++i)
        {
            const auto* audio = tessel_render(128);
            for (int frame = 0; frame < 256; ++frame)
            {
                assert(std::isfinite(audio[frame]));
                peak = std::max(peak, std::abs(audio[frame]));
            }
        }
        return peak;
    };
    assert(render_peak(4) == 0);

    tessel_set(tessel::web::preview, 1);
    assert(render_peak(60) > 0.015f);
    assert(tessel_step() >= 0);
    tessel_panic();
    assert(render_peak(4) == 0);

    tessel_set(tessel::web::arp, 0);
    tessel_note(60, 0.9f);
    assert(render_peak(20) > 0.015f);
    tessel_panic();

    assert(tessel_sample_prepare(4800));
    std::fill_n(tessel_sample_channel(0), 4800, 0.3f);
    std::fill_n(tessel_sample_channel(1), 4800, -0.3f);
    assert(tessel_sample_commit(48000, 1) == 16);
    assert(tessel_slice_point(16) == 4800);
    tessel_set(tessel::web::mode, 3);
    tessel_note(60, 0.9f);
    assert(render_peak(20) > 0.001f);
    assert(!tessel_sample_prepare(5000000));
    assert(!tessel_render(513));
}
