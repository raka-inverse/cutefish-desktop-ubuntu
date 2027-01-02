// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace cutefish::shell {

// Preserve the last focused window by id, not by its former vector index.
inline std::size_t rememberedDockWindow(const std::vector<uint64_t> &previous,
                                        std::size_t index,
                                        const std::vector<uint64_t> &next)
{
    if (index < previous.size()) {
        const auto found = std::find(next.begin(), next.end(), previous[index]);
        if (found != next.end())
            return std::size_t(found - next.begin());
    }
    return 0;
}

inline std::size_t clickedDockWindow(std::size_t count, std::size_t index,
                                     bool active, bool restoredHidden)
{
    if (count == 0)
        return 0;
    if (index >= count)
        index = 0;
    return active && !restoredHidden && count > 1 ? (index + 1) % count : index;
}

} // namespace cutefish::shell
