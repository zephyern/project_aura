// The render check is built on the host with the real LVGL, so test/mocks
// (which also stands in for lvgl.h) can't be on its include path; this
// brings in only the host tests' Arduino stand-in, for
// modules/QuarterHourRow.h (reached through ui/LongChartSeries.h); driver/
// does the same for the I2C driver that the app config reaches.
#pragma once
#include "../../../../test/mocks/Arduino.h"
