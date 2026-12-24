// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/ChartHoldHint.h"

namespace ChartHoldHint {

Action Hint::tap(bool multi_enabled, uint32_t now_ms) {
    if (!multi_enabled) return dismiss();
    shown_ = true;
    shown_at_ms_ = now_ms;
    return Action::Show;
}

Action Hint::tick(bool multi_enabled, uint32_t now_ms) {
    if (!shown_) return Action::None;
    if (multi_enabled && static_cast<uint32_t>(now_ms - shown_at_ms_) < kShowMs) return Action::None;
    return dismiss();
}

Action Hint::dismiss() {
    if (!shown_) return Action::None;
    shown_ = false;
    return Action::Hide;
}

} // namespace ChartHoldHint
