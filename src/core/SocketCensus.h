// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// How many of lwIP's socket slots are open right now (docs/NETWORK_RECOVERY.md).
// A diagnostic for network failure logs: if every slot is taken, a new
// connection (weather, MQTT, a browser) cannot open. The count is a snapshot
// taken without a lock, so a socket opening or closing meanwhile may or may
// not be counted.
namespace SocketCensus {

struct Count {
    int open;
    int total;  // CONFIG_LWIP_MAX_SOCKETS
};

Count take();

}  // namespace SocketCensus
