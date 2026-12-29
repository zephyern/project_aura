// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

// The value axis reaches config/AppConfig.h, which includes AuraI2c.h; the
// real one needs the ESP-IDF I2C driver, so the host tests' stand-in is used.
#pragma once
#include "../../../../test/support/http_server/shim/AuraI2c.h"
