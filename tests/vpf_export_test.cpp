// SPDX-License-Identifier: GPL-3.0-only
#include "core/VpfPreset.h"
#include <cmath>
#include <cstdio>

int main() {
    v4w::VpfPreset p;
    p.pre = 0.9f;
    p.post = 1.0f;
    p.eq_enabled = true;
    p.eq_gain[0] = 1.5f;
    p.eq_gain[17] = 0.8f;
    p.bass_enabled = true;
    p.bass_spk = 50;
    p.bass_gain = 3.0f;
    p.clarity_enabled = true;
    p.clarity_gain = 0.8f;
    const char *path = "/tmp/v4w-export-roundtrip.vpf";
    if (!v4w::save_vpf_freestyle(path, p)) return 1;
    v4w::VpfPreset q;
    if (!v4w::load_vpf(path, q)) return 2;
    const bool ok = q.mode == "freestyle" && std::fabs(q.pre - p.pre) < 1e-4f &&
                    q.eq_enabled && std::fabs(q.eq_gain[0] - 1.5f) < 1e-4f &&
                    std::fabs(q.eq_gain[17] - 0.8f) < 1e-4f &&
                    q.bass_enabled && q.bass_spk == 50 &&
                    std::fabs(q.bass_gain - 3.0f) < 1e-4f &&
                    q.clarity_enabled && std::fabs(q.clarity_gain - 0.8f) < 1e-4f;
    std::printf("vpf export roundtrip: %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 3;
}
