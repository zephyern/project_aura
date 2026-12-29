// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include <unity.h>

#include "ui/RangeRow.h"

using RangeRow::Input;
using RangeRow::Output;

void setUp() {}
void tearDown() {}

namespace {

// The RH panel as generated (src/ui/screens.c): the chart from x 20 to 780,
// range buttons 96 px wide at these places, the arrow 43 px.
Input generatedRow(size_t ranges, bool pair, bool arrow) {
    Input in;
    in.left = 20;
    in.right = 780;
    in.range_count = ranges;
    const int32_t xs[] = {20, 142, 263, 385, 507, 629};
    for (size_t i = 0; i < RangeRow::kMaxRangeButtons; ++i) in.range_x[i] = xs[i];
    in.range_width = 96;
    in.pair = pair;
    in.arrow = arrow;
    in.arrow_width = 43;
    return in;
}

// Every button ends at least `gap` before the next starts, and inside the row.
void assertNoOverlap(const Input &in, const Output &out) {
    int32_t edge = in.left;
    for (size_t i = 0; i < in.range_count; ++i) {
        TEST_ASSERT_TRUE(out.range_x[i] >= edge);
        edge = out.range_x[i] + out.range_width + RangeRow::kTightRangeGap;
    }
    int32_t right_end = in.right - (in.arrow ? in.arrow_width + RangeRow::kGroupGap : 0);
    if (in.pair) {
        TEST_ASSERT_TRUE(out.range_x[in.range_count - 1] + out.range_width + RangeRow::kGroupGap <= out.pair_x[0]);
        TEST_ASSERT_TRUE(out.pair_x[0] + out.pair_width < out.pair_x[1]);
        TEST_ASSERT_EQUAL_INT32(right_end, out.pair_x[1] + out.pair_width);
    } else {
        TEST_ASSERT_TRUE(out.range_x[in.range_count - 1] + out.range_width <= right_end);
    }
}

} // namespace

void test_history_off_keeps_the_generated_row() {
    // 1h, 3h, 24h and AH | RH: today's places, nothing moves.
    const Input in = generatedRow(3, true, false);
    Output out;
    TEST_ASSERT_TRUE(RangeRow::place(in, out));
    TEST_ASSERT_TRUE(out.range_generated);
    TEST_ASSERT_EQUAL_INT32(20, out.range_x[0]);
    TEST_ASSERT_EQUAL_INT32(263, out.range_x[2]);
    TEST_ASSERT_EQUAL_INT32(96, out.range_width);
    TEST_ASSERT_EQUAL_INT32(608, out.pair_x[0]);
    TEST_ASSERT_EQUAL_INT32(706, out.pair_x[1]);
    TEST_ASSERT_EQUAL_INT32(74, out.pair_width);
    assertNoOverlap(in, out);
}

void test_history_on_narrows_the_pair_and_packs_the_ranges() {
    // The photo's case: All at 629-725 sat under the pair at 608-780.
    const Input in = generatedRow(6, true, false);
    Output out;
    TEST_ASSERT_TRUE(RangeRow::place(in, out));
    TEST_ASSERT_FALSE(out.range_generated);
    TEST_ASSERT_EQUAL_INT32(60, out.pair_width);
    TEST_ASSERT_EQUAL_INT32(650, out.pair_x[0]);
    TEST_ASSERT_EQUAL_INT32(720, out.pair_x[1]);
    TEST_ASSERT_EQUAL_INT32(96, out.range_width);
    TEST_ASSERT_EQUAL_INT32(20, out.range_x[0]);
    TEST_ASSERT_EQUAL_INT32(540, out.range_x[5]);
    assertNoOverlap(in, out);
}

void test_history_and_arrow_fit_with_narrower_ranges() {
    const Input in = generatedRow(6, true, true);
    Output out;
    TEST_ASSERT_TRUE(RangeRow::place(in, out));
    TEST_ASSERT_FALSE(out.range_generated);
    TEST_ASSERT_EQUAL_INT32(87, out.range_width);
    TEST_ASSERT_EQUAL_INT32(595, out.pair_x[0]);
    TEST_ASSERT_EQUAL_INT32(665, out.pair_x[1]);
    assertNoOverlap(in, out);
}

void test_arrow_alone_moves_the_wide_pair_left() {
    // History off, arrow on: RH used to sit under the arrow (737-780).
    const Input in = generatedRow(3, true, true);
    Output out;
    TEST_ASSERT_TRUE(RangeRow::place(in, out));
    TEST_ASSERT_TRUE(out.range_generated);
    TEST_ASSERT_EQUAL_INT32(74, out.pair_width);
    TEST_ASSERT_EQUAL_INT32(553, out.pair_x[0]);
    TEST_ASSERT_EQUAL_INT32(651, out.pair_x[1]);
    assertNoOverlap(in, out);
}

void test_no_pair_keeps_the_generated_row() {
    // Every other sensor page: six ranges end at 725, the arrow starts at 737.
    const Input in = generatedRow(6, false, true);
    Output out;
    TEST_ASSERT_TRUE(RangeRow::place(in, out));
    TEST_ASSERT_TRUE(out.range_generated);
    TEST_ASSERT_EQUAL_INT32(629, out.range_x[5]);
    assertNoOverlap(in, out);
}

void test_refuses_what_cannot_fit() {
    Output out;
    out.range_width = 1234;
    Input in = generatedRow(0, true, false);
    TEST_ASSERT_FALSE(RangeRow::place(in, out));
    in = generatedRow(6, true, true);
    in.right = 500;
    TEST_ASSERT_FALSE(RangeRow::place(in, out));
    in.range_count = RangeRow::kMaxRangeButtons + 1;
    TEST_ASSERT_FALSE(RangeRow::place(in, out));
    TEST_ASSERT_EQUAL_INT32(1234, out.range_width);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_history_off_keeps_the_generated_row);
    RUN_TEST(test_history_on_narrows_the_pair_and_packs_the_ranges);
    RUN_TEST(test_history_and_arrow_fit_with_narrower_ranges);
    RUN_TEST(test_arrow_alone_moves_the_wide_pair_left);
    RUN_TEST(test_no_pair_keeps_the_generated_row);
    RUN_TEST(test_refuses_what_cannot_fit);
    return UNITY_END();
}
