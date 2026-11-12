// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Native provider publication with explicit reference ownership and rollback, including reentrant notifications.
#include "home_owned.hpp"

namespace evo {
namespace app {

bool OwnedHomeSlot::activate(const OwnedHomeApi& api) {
    if (changing_) {
        return false;
    }
    changing_ = true;
    const bool result = activateImpl(api);
    changing_ = false;
    if (removeRequested_) {
        removeRequested_ = false;
        deactivate();
        return false;
    }
    return result;
}

bool OwnedHomeSlot::activateImpl(const OwnedHomeApi& api) {
    if (entry_) {
        return published_;
    }
    if (!api.provider || !api.releaseProvider || !api.create || !api.findIn || !api.add || !api.remove ||
        !api.menu.release || !api.menu.expectedFocus) {
        return false;
    }
    api_ = api;
    provider_ = api.provider();
    if (!provider_) {
        return false;
    }
    void* existing = api.findIn(provider_, api.menu.expectedFocus);
    if (existing) {
        api.menu.release(existing);
        api.releaseProvider(provider_);
        provider_ = nullptr;
        return false;
    }
    entry_ = api.create();
    if (!entry_) {
        api.releaseProvider(provider_);
        provider_ = nullptr;
        return false;
    }
    if (!lease_.attach(api.menu)) {
        deactivate();
        return false;
    }
    // Treat add as possibly published even if it returns failure: callbacks may already have seen our entry.
    published_ = true;
    const bool added = api.add(provider_, entry_);
    void* actual = api.findIn(provider_, api.menu.expectedFocus);
    const bool matches = actual == entry_;
    if (actual) {
        api.menu.release(actual);
    }
    if (!added || !matches) {
        deactivate();
        return false;
    }
    return true;
}

bool OwnedHomeSlot::deactivate() {
    if (changing_) {
        removeRequested_ = true;
        return false;
    }
    changing_ = true;
    const bool result = deactivateImpl();
    changing_ = false;
    removeRequested_ = false;
    return result;
}

bool OwnedHomeSlot::deactivateImpl() {
    if (!entry_) {
        return true;
    }
    if (published_) {
        void* actual = api_.findIn(provider_, api_.menu.expectedFocus);
        const bool ours = actual == entry_;
        if (actual) {
            api_.menu.release(actual);
        }
        if (ours) {
            api_.remove(provider_, entry_);
            actual = api_.findIn(provider_, api_.menu.expectedFocus);
            const bool remains = actual == entry_;
            if (actual) {
                api_.menu.release(actual);
            }
            if (remains) {
                return false;  // retain object, vtable and provider; retry on the next HMI poll
            }
        }
    }
    published_ = false;
    lease_.detach();
    api_.menu.release(entry_);
    entry_ = nullptr;
    api_.releaseProvider(provider_);
    provider_ = nullptr;
    return true;
}

}  // namespace app
}  // namespace evo
