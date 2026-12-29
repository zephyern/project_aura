// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/SocketCensus.h"

#include <errno.h>
#include <lwip/sockets.h>

namespace SocketCensus {

Count take() {
    // lwIP numbers its sockets LWIP_SOCKET_OFFSET .. +CONFIG_LWIP_MAX_SOCKETS-1.
    // F_GETFL succeeds on an open one and fails with EBADF on a free slot, and
    // changes nothing either way.
    const int saved_errno = errno;
    Count count{0, CONFIG_LWIP_MAX_SOCKETS};
    for (int i = 0; i < CONFIG_LWIP_MAX_SOCKETS; ++i) {
        if (lwip_fcntl(LWIP_SOCKET_OFFSET + i, F_GETFL, 0) >= 0) count.open++;
    }
    errno = saved_errno;
    return count;
}

}  // namespace SocketCensus
