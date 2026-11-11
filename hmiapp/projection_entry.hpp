// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// One decision for opening projection from a menu row or the experimental home shortcut.
#ifndef ENTRY_AAD_HMIAPP_PROJECTION_ENTRY_HPP
#define ENTRY_AAD_HMIAPP_PROJECTION_ENTRY_HPP

#include <string.h>

#include "service_state.hpp"

namespace evo {
namespace app {

enum ProjectionEntryAction { kEntryBlocked, kEntryShow, kEntryWait, kEntryLaunch };

inline ProjectionEntryAction projectionEntryAction(const ServiceState& service, bool stopping, bool call,
                                                   bool reverse) {
    if (stopping || call || reverse) {
        return kEntryBlocked;
    }
    if (service.pid > 0 && !strcmp(service.state, "connected")) {
        return kEntryShow;
    }
    return service.pid == 0 ? kEntryLaunch : kEntryWait;
}

inline bool navRecallAllowed(const ServiceState& service, bool stopping, bool call, bool reverse) {
    return !service.overlay && projectionEntryAction(service, stopping, call, reverse) == kEntryShow;
}

}  // namespace app
}  // namespace evo
#endif
