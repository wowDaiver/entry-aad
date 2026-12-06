// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#ifndef ENTRY_AAD_PLATFORM_WIRELESS_RETRY_HPP
#define ENTRY_AAD_PLATFORM_WIRELESS_RETRY_HPP

#include <stdint.h>

namespace evo {
// Only abnormal session ends arm recovery. At most three WPP starts per end, after 2/15/15 seconds.
class WirelessRetry {
public:
    explicit WirelessRetry(unsigned generation) : generation_(generation), attempts_(3), due_(0) {}
    bool turn(uint64_t now, unsigned generation, bool busy) {
        if (generation != generation_) {
            generation_ = generation;
            attempts_ = 0;
            due_ = now + 2000;
        }
        if (busy) {
            attempts_ = 3;  // a TCP connection arrived: never restart an active projection
        }
        if (attempts_ >= 3 || now < due_) {
            return false;
        }
        ++attempts_;
        due_ = now + 15000;
        return true;
    }

private:
    unsigned generation_, attempts_;
    uint64_t due_;
};
}  // namespace evo

#endif
