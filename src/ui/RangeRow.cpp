// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/RangeRow.h"

namespace RangeRow {

bool place(const Input &in, Output &out) {
    if (in.range_count == 0 || in.range_count > kMaxRangeButtons) return false;
    // Where the range buttons must end: the arrow and the pair from the right.
    int32_t end = in.right;
    if (in.arrow) end -= in.arrow_width + kGroupGap;
    const int32_t generated_end = in.range_x[in.range_count - 1] + in.range_width;
    const int32_t n = static_cast<int32_t>(in.range_count);

    for (size_t s = 0; s < kPairSizeCount; ++s) {
        const PairSize &size = kPairSizes[s];
        const bool last = (s + 1 == kPairSizeCount);
        Output result;
        int32_t range_end = end;
        if (in.pair) {
            result.pair_x[1] = end - size.width;
            result.pair_x[0] = result.pair_x[1] - size.gap - size.width;
            result.pair_width = size.width;
            range_end = result.pair_x[0] - kGroupGap;
        }
        if (generated_end <= range_end) {
            for (size_t i = 0; i < in.range_count; ++i) result.range_x[i] = in.range_x[i];
            result.range_width = in.range_width;
            result.range_generated = true;
            out = result;
            return true;
        }
        // Without a pair there is nothing narrower to try.
        if (!last && in.pair) continue;
        int32_t width = (range_end - in.left - (n - 1) * kTightRangeGap) / n;
        if (width < kMinRangeWidth) return false;
        if (width > in.range_width) width = in.range_width;
        for (size_t i = 0; i < in.range_count; ++i) {
            result.range_x[i] = in.left + static_cast<int32_t>(i) * (width + kTightRangeGap);
        }
        result.range_width = width;
        result.range_generated = false;
        out = result;
        return true;
    }
    return false;
}

} // namespace RangeRow
