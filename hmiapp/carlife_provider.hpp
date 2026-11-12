// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Opt-in provider for the isolated vMOST worker; no client state or provider registration inside HmiMain3D.
#ifndef ENTRY_AAD_HMIAPP_CARLIFE_PROVIDER_HPP
#define ENTRY_AAD_HMIAPP_CARLIFE_PROVIDER_HPP

#include "carlife_protocol.hpp"

namespace evo {
namespace app {

class CarLifeProvider {
public:
    explicit CarLifeProvider(VmostClient& client);
    void poll(bool enabled, bool connected);
    bool feed(const VmostMsgView& view);
    void close();

private:
    VmostClient& client_;
    void* library_;
    bool attempted_, registered_;
    unsigned errors_;
    CarLifeProtocol protocol_;
    int (*register_)(uint8_t, uint8_t);
    int (*deregister_)(uint8_t, uint8_t);
    int (*isRegistered_)(uint8_t, uint8_t, uint8_t*);
    static bool send(void*, uint16_t, uint16_t, uint32_t, const uint8_t*, uint16_t);
};

// State file is only a visibility hint. HMI independently rechecks session, call, reverse and Stop before opening.
bool carLifeSessionConnected(const char* state, const char* stop);

}  // namespace app
}  // namespace evo
#endif
