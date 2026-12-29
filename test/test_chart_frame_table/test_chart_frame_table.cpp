// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include <unity.h>

#include "ui/ChartFrameTable.h"

namespace {

struct Frame {
    int left = 0;
    int right = 0;
};

using Table = ChartFrameTable<Frame, 16>;

// Stand-ins for chart objects: only their addresses matter.
int g_charts[64];

Frame frame_of(int left, int right) {
    Frame f;
    f.left = left;
    f.right = right;
    return f;
}

} // namespace

void setUp() {}
void tearDown() {}

void test_remembered_frame_is_found() {
    Table table;
    TEST_ASSERT_TRUE(table.add(&g_charts[0], frame_of(10, 300)));
    const Frame *f = table.find(&g_charts[0]);
    TEST_ASSERT_NOT_NULL(f);
    TEST_ASSERT_EQUAL_INT(10, f->left);
    TEST_ASSERT_EQUAL_INT(300, f->right);
    TEST_ASSERT_NULL(table.find(&g_charts[1]));
    TEST_ASSERT_EQUAL_UINT(1, table.size());
}

// Dec 29, 2026 on the device: the sensor screen's 12 charts, deleted when you
// leave and built new on the next visit, filled the 16 slots on the second
// visit ("no room to remember chart 17's edges"). With each chart forgotten
// on delete, any number of visits fits.
void test_rebuilt_screens_never_fill_the_table() {
    Table table;
    for (int visit = 0; visit < 50; ++visit) {
        int *charts = &g_charts[(visit % 4) * 12];
        for (int i = 0; i < 12; ++i) {
            TEST_ASSERT_TRUE_MESSAGE(table.add(&charts[i], frame_of(i, i + 100)), "slot for a new chart");
        }
        TEST_ASSERT_EQUAL_UINT(12, table.size());
        for (int i = 0; i < 12; ++i) table.forget(&charts[i]);
        TEST_ASSERT_EQUAL_UINT(0, table.size());
    }
}

// Without forgetting, the 17th chart has no room (the old behaviour's limit).
void test_seventeen_live_charts_do_not_fit() {
    Table table;
    for (int i = 0; i < 16; ++i) TEST_ASSERT_TRUE(table.add(&g_charts[i], frame_of(i, i + 1)));
    TEST_ASSERT_FALSE(table.add(&g_charts[16], frame_of(0, 1)));
    table.forget(&g_charts[3]);
    TEST_ASSERT_TRUE(table.add(&g_charts[16], frame_of(5, 6)));
    TEST_ASSERT_EQUAL_INT(5, table.find(&g_charts[16])->left);
}

// A new chart at a deleted chart's address starts fresh, not with the old
// chart's edges.
void test_reused_address_does_not_get_stale_edges() {
    Table table;
    TEST_ASSERT_TRUE(table.add(&g_charts[0], frame_of(10, 300)));
    table.forget(&g_charts[0]);
    TEST_ASSERT_NULL(table.find(&g_charts[0]));
    TEST_ASSERT_TRUE(table.add(&g_charts[0], frame_of(40, 500)));
    TEST_ASSERT_EQUAL_INT(40, table.find(&g_charts[0])->left);
    TEST_ASSERT_EQUAL_UINT(1, table.size());
}

void test_adding_the_same_chart_again_updates_it() {
    Table table;
    TEST_ASSERT_TRUE(table.add(&g_charts[0], frame_of(1, 2)));
    TEST_ASSERT_TRUE(table.add(&g_charts[0], frame_of(3, 4)));
    TEST_ASSERT_EQUAL_UINT(1, table.size());
    TEST_ASSERT_EQUAL_INT(3, table.find(&g_charts[0])->left);
}

void test_null_chart_is_ignored() {
    Table table;
    TEST_ASSERT_FALSE(table.add(nullptr, frame_of(1, 2)));
    TEST_ASSERT_NULL(table.find(nullptr));
    table.forget(nullptr);
    table.forget(&g_charts[9]);
    TEST_ASSERT_EQUAL_UINT(0, table.size());
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_remembered_frame_is_found);
    RUN_TEST(test_rebuilt_screens_never_fill_the_table);
    RUN_TEST(test_seventeen_live_charts_do_not_fit);
    RUN_TEST(test_reused_address_does_not_get_stale_edges);
    RUN_TEST(test_adding_the_same_chart_again_updates_it);
    RUN_TEST(test_null_chart_is_ignored);
    return UNITY_END();
}
