// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Native CarLife shortcut protocol, independently implemented from issue #55 (see docs/COMPATIBILITE.md).
#ifndef ENTRY_AAD_HMIAPP_CARLIFE_PROTOCOL_HPP
#define ENTRY_AAD_HMIAPP_CARLIFE_PROTOCOL_HPP

#include "../platform/vmost_client.hpp"

namespace evo {
namespace app {

class CarLifeProtocol {
public:
    typedef bool (*Send)(void*, uint16_t, uint16_t, uint32_t, const uint8_t*, uint16_t);
    CarLifeProtocol(Send send, void* user)
        : send_(send), user_(user), controller_(0), visible_(false), published_(-1), healthy_(true) {}

    bool healthy() const { return healthy_; }
    void visibility(bool visible) {
        visible_ = visible;
        publish(false);
    }
    // True means a press to send to the HMI app. Never starts AA or sends an unguarded UDP "show".
    bool feed(const VmostMsgView& m) {
        if (m.fblock != 0x24 || m.inst != 0x71 || m.op != 0 || (m.len && !m.data)) {
            return false;
        }
        if (m.fkt == 0x001 && m.len == 5 && m.data[0] == 1) {
            const uint16_t address = static_cast<uint16_t>((m.data[1] << 8) | m.data[2]);
            const uint16_t function = static_cast<uint16_t>((m.data[3] << 8) | m.data[4]);
            if (!address || address == 0xffff) {
                return false;
            }
            if (function == 0xcf1) {
                controller_ = address;
                publish(true);
            } else {
                const uint8_t error[] = {0x20, 0x10, m.data[3], m.data[4]};
                healthy_ = send_(user_, address, 0x001, 0xf, error, sizeof(error)) && healthy_;
            }
        }
        return healthy_ && controller_ && visible_ && m.fkt == 0xce8 && m.len == 1;
    }
    void close() {
        visible_ = false;
        publish(true);
        controller_ = 0;
        published_ = -1;
    }

private:
    Send send_;
    void* user_;
    uint16_t controller_;
    bool visible_;
    int published_;
    bool healthy_;
    void publish(bool force) {
        if (!controller_ || (!force && published_ == static_cast<int>(visible_))) {
            return;
        }
        // AppState alone: SessionActive and other CarLife properties can hide the native shortcut again.
        const uint8_t state = visible_ ? 0 : 1;
        const bool sent = send_(user_, controller_, 0xcf1, 0xc, &state, 1);
        healthy_ = sent && healthy_;
        if (sent) {
            published_ = visible_;
        }
    }
};

}  // namespace app
}  // namespace evo
#endif
