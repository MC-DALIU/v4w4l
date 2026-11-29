// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 V4W4L contributors

#include "core/VpfPreset.h"
#include <cstdio>

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    v4w::VpfPreset p;
    if (!v4w::load_vpf(argv[1], p)) {
        std::printf("FAIL\n");
        return 1;
    }
    std::printf("mode=%s pre=%.4f post=%.4f eq=%d comp=%d bass=%d/%d/%d/%.2f clar=%d/%d/%.2f sv=%d cure=%d tube=%d gains=[",
                p.mode.c_str(), p.pre, p.post, p.eq_enabled, p.comp_enabled,
                p.bass_enabled, p.bass_mode, p.bass_spk, p.bass_gain,
                p.clarity_enabled, p.clarity_mode, p.clarity_gain,
                p.sv_enabled, p.cure_enabled, p.tube_enabled);
    std::printf(" reverb=%d room=%.2f damp=%.2f wet=%.2f spatial=%d width=%.2f vhe=%d room=%d",
                p.reverb_enabled, p.reverb_room, p.reverb_damp, p.reverb_wet,
                p.spatial_enabled, p.spatial_width, p.vhe_enabled, p.vhe_room);
    std::printf(" conv=%d gain=%.2f ir=%s", p.conv_enabled, p.conv_gain, p.ir_path.c_str());
    for (int i = 0; i < 18; ++i) std::printf("%.2f%s", p.eq_gain[i], i == 17 ? "" : ",");
    std::printf("]\n");
    return 0;
}
