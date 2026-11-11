// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// NAV edges from the observed CCS35up front controller; touch, duplicate status and initial held keys do not fire.
#ifndef ENTRY_AAD_HMIAPP_NAV_KEY_HPP
#define ENTRY_AAD_HMIAPP_NAV_KEY_HPP

#include "../platform/vmost_client.hpp"

namespace evo {
namespace app {

class NavKeyEdges {
public:
    NavKeyEdges() : known_(false), down_(false) {}
    bool feed(const VmostMsgView& m) {
        if (m.fblock != 0xe5 || m.inst != 3 || m.op != kMostOpStatus || (m.fkt != 0xc47 && m.fkt != 0xc4f) || !m.data ||
            (m.len != 7 && m.len != 8)) {
            return false;
        }
        const unsigned key = m.data[5];
        if (key > 4) {
            return false;  // 7 = no information; preserve the last known state
        }
        const bool down = key >= 1 && key <= 3;
        const bool edge = known_ && down && !down_;
        known_ = true;
        down_ = down;
        return edge;
    }

private:
    bool known_, down_;
};

}  // namespace app
}  // namespace evo
#endif
