// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// A native entry owned by this plugin; add/remove only this exact object and retain it until removal succeeds.
#ifndef ENTRY_AAD_HMIAPP_HOME_OWNED_HPP
#define ENTRY_AAD_HMIAPP_HOME_OWNED_HPP

#include "home_shortcut.hpp"

namespace evo {
namespace app {

struct OwnedHomeApi {
    HomeMenuApi menu;
    void* (*provider)();
    void (*releaseProvider)(void*);
    void* (*create)();  // transfers one intrusive reference; menu.find() can then acquire a second reference
    void* (*findIn)(void*, unsigned);  // transfers one intrusive reference
    bool (*add)(void*, void*);
    bool (*remove)(void*, void*);
};

class OwnedHomeSlot {
public:
    OwnedHomeSlot()
        : api_(), provider_(nullptr), entry_(nullptr), published_(false), changing_(false), removeRequested_(false) {}
    bool activate(const OwnedHomeApi& api);
    bool deactivate();
    bool active() const { return entry_ != nullptr; }
    bool takeClick() { return published_ && lease_.takeClick(); }

private:
    OwnedHomeApi api_;
    void* provider_;
    void* entry_;
    bool published_;
    bool changing_, removeRequested_;
    HomeShortcutLease lease_;
    bool activateImpl(const OwnedHomeApi& api);
    bool deactivateImpl();
};

}  // namespace app
}  // namespace evo
#endif
