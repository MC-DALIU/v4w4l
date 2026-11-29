// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
namespace v4w::gui {
class MeterBallistics {
public:
    void reset(){level_=-60;pending_=0;}
    void observe(float peak){if(std::isfinite(peak)&&peak>=0)pending_=std::max(pending_,peak);}
    double advance(double seconds){
        seconds=std::clamp(seconds,0.0,0.25);
        const double target=pending_>0?std::max(-60.0,20*std::log10(double(pending_))):-60.0;
        // Instant attack preserves short peaks; 24 dB/s fall is time-based.
        level_=std::max(target,std::max(-60.0,level_-24.0*seconds));pending_=0;
        return level_;
    }
    double value()const{return level_;}
private:
    double level_=-60;
    float pending_=0;
};
}
