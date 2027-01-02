// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <algorithm>
#include <cmath>
#include <limits>

namespace cutefish::shell {

struct AudioLevelReading {
    // The slider stays within its actual 0..1 range, even if PipeWire
    // reports amplification above 100%. The label reports that actual level.
    double slider = 0;
    double audible = 0;
    int percent = 0;
};

// A mute is a separate backend state: never write zero just because it was
// observed. Leave the backend's remembered volume intact.
inline AudioLevelReading audioLevelReading(bool available, bool muted, double volume)
{
    if (!available || !std::isfinite(volume) || volume < 0)
        return {};
    const int percent = static_cast<int>(std::round(std::min(volume * 100,
        double(std::numeric_limits<int>::max()))));
    const double audible = muted ? 0 : volume;
    return {std::clamp(audible, 0.0, 1.0), audible, percent};
}

inline int brightnessPercent(int value)
{
    return std::clamp(value, 0, 100);
}

} // namespace cutefish::shell
