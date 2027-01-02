// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <cstddef>
#include <vector>

namespace cutefish::shell {

struct MenuRowFit {
    std::size_t visible = 0;
    bool overflow = false;
};

// Every width is in logical pixels. Keep a contiguous prefix of menus and
// reserve space for More whenever the entire row cannot fit. If even More
// does not fit, retain the system entry if possible rather than clipping it.
inline MenuRowFit fitMenuRows(const std::vector<double>& widths, double available, double moreWidth)
{
    double total = 0;
    for (double width : widths)
        total += width;
    if (total <= available)
        return {widths.size(), false};
    if (moreWidth > available)
        return {!widths.empty() && widths.front() <= available ? std::size_t(1) : std::size_t(0), false};
    double used = moreWidth;
    std::size_t shown = 0;
    while (shown < widths.size() && used + widths[shown] <= available) {
        used += widths[shown];
        ++shown;
    }
    return {shown, true};
}

} // namespace cutefish::shell
