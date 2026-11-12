// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Own MainMenuEntry in the state-1 provider, instead of borrowing an absent CarPlay object. Exact 146 profile only.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <new>

#include "../platform/service_contract.hpp"
#include "app_log.hpp"
#include "home_dispatch.hpp"
#include "home_owned.hpp"

#if defined(__linux__)
#include <sys/syscall.h>
#endif

namespace evo {
namespace app {
namespace {

const unsigned kOwnedFocus = 0x7ff1;
OwnedHomeSlot g_owned;
OwnedHomeApi g_ownedApi = {};
void* g_created = nullptr;
bool g_resolved = false, g_ok = false;
int g_reported = -1;

void (*g_getProvider)(void**, void*, const int*) = nullptr;
void (*g_releaseProvider)(void*) = nullptr;
void (*g_entryCtor)(void*, unsigned, int, const void*) = nullptr;
void (*g_reference)(void**, void*, bool) = nullptr;
bool (*g_add)(void*, const void*) = nullptr;
bool (*g_remove)(void*, const void*) = nullptr;
void (*g_setDomain)(void*, float) = nullptr;
void (*g_setPad)(void*, int) = nullptr;
void (*g_setPriority)(void*, unsigned) = nullptr;
void (*g_setAvailability)(void*, int) = nullptr;
unsigned (*g_priority)(void*) = nullptr;
int (*g_target)(void*) = nullptr;
unsigned (*g_focusForTarget)(void*, int) = nullptr;
void** g_providerTable = nullptr;
float g_mediaDomain = 0;
unsigned g_mediaPriority = 0;
// Addresses and scalar metadata only, refreshed on the native thread. No ownership is implied by this snapshot.
struct ProbeSnapshot {
    void* root;
    void* media;
    void* occupied;
    void* table;
    unsigned focus;
    int target;
    float domain;
    unsigned priority;
};
ProbeSnapshot g_probeSnapshot = {};

void report(int state, const char* line) {
    if (state != g_reported) {
        alog("[HomeOwned] %s", line);
        g_reported = state;
    }
}

bool hmiThread() {
    return onOwnedNativeThread();
}

void* provider() {
    void* registry = homeRegistry146();
    void* result = nullptr;
    const int state = 1;
    if (registry) {
        g_getProvider(&result, registry, &state);
    }
    if (result && *static_cast<void***>(result) != g_providerTable + 2) {
        g_releaseProvider(&result);
        result = nullptr;
    }
    return result;
}
void releaseProvider(void* value) {
    g_releaseProvider(&value);
}
void* findIn(void* container, unsigned focus) {
    void* value = nullptr;
    void** table = *static_cast<void***>(container);
    // getMenuEntry is slot 6 of the validated CHmiMenuProviderBase primary table.
    reinterpret_cast<void (*)(void**, void*, unsigned)>(table[6])(&value, container, focus);
    return value;
}
void* findCreated() {
    void* result = nullptr;
    if (g_created) {
        g_reference(&result, g_created, true);
    }
    return result;
}
bool add(void* container, void* entry) {
    void* argument = nullptr;
    g_reference(&argument, entry, true);
    const bool ok = g_add(container, &argument);
    g_ownedApi.menu.release(argument);
    return ok;
}
bool remove(void* container, void* entry) {
    void* argument = nullptr;
    g_reference(&argument, entry, true);
    const bool ok = g_remove(container, &argument);
    g_ownedApi.menu.release(argument);
    return ok;
}
void* create() {
    // Native registerPlayer allocates 0x9c for this exact type. Keep its target as the existing Media state,
    // so a stale native action after removal falls back to Media; our private execute slot opens connected AA.
    void* memory = ::operator new(0x9c);
    memset(memory, 0, 0x9c);
    unsigned char text[64] __attribute__((aligned(8)));
    g_ownedApi.menu.makeString(text, "Android Auto");
    g_entryCtor(memory, kOwnedFocus, 20, text);
    g_ownedApi.menu.destroyString(text);
    g_reference(&g_created, memory, true);
    g_setDomain(memory, g_mediaDomain);
    g_setPad(memory, 20);
    g_setPriority(memory, g_mediaPriority + 1);
    g_setAvailability(memory, HomeShortcutLease::kAvailable);
    return g_created;
}

bool resolve() {
    if (!resolveHomeMenu146(&g_ownedApi.menu)) {
        return false;
    }
#define OWN_RESOLVE(field, type, name, address)                   \
    field = reinterpret_cast<type>(homeSymbol146(name, address)); \
    if (!field) {                                                 \
        return false;                                             \
    }
    OWN_RESOLVE(g_ownedApi.menu.table, void**, "_ZTV17CHmiMainMenuEntry", 0x0369e5e8);
    OWN_RESOLVE(g_ownedApi.menu.execute, int (*)(void*, unsigned), "_ZN17CHmiMainMenuEntry7executeE14EExecuteReason",
                0x02553441);
    OWN_RESOLVE(g_providerTable, void**, "_ZTV20CHmiMenuProviderBase", 0x03b963f8);
    OWN_RESOLVE(g_getProvider, void (*)(void**, void*, const int*),
                "_ZN24CHmiMenuProviderRegistry15getMenuProviderERKi", 0x0250806b);
    OWN_RESOLVE(g_releaseProvider, void (*)(void*), "_ZN5boost13intrusive_ptrI16IHmiMenuProviderED1Ev", 0x0250819d);
    OWN_RESOLVE(g_entryCtor, void (*)(void*, unsigned, int, const void*),
                "_ZN17CHmiMainMenuEntryC1EjiRK10THmiStringItE", 0x0255345d);
    OWN_RESOLVE(g_reference, void (*)(void**, void*, bool), "_ZN5boost13intrusive_ptrI13IHmiMenuEntryEC1EPS1_b",
                0x025d6869);
    OWN_RESOLVE(g_add, bool (*)(void*, const void*),
                "_ZN20CHmiMenuProviderBase12addMenuEntryEN5boost13intrusive_ptrI13IHmiMenuEntryEE", 0x03519fdd);
    OWN_RESOLVE(g_remove, bool (*)(void*, const void*),
                "_ZN20CHmiMenuProviderBase15removeMenuEntryEN5boost13intrusive_ptrI13IHmiMenuEntryEE", 0x03519aa5);
    OWN_RESOLVE(g_setDomain, void (*)(void*, float), "_ZN17CHmiMainMenuEntry18setMenuEntryDomainEf", 0x025533a1);
    OWN_RESOLVE(g_setPad, void (*)(void*, int), "_ZN17CHmiMainMenuEntry22setMenuEntryPadStateIDEi", 0x025533ab);
    OWN_RESOLVE(g_setPriority, void (*)(void*, unsigned), "_ZN13CHmiMenuEntry11setPriorityEj", 0x02553a73);
    OWN_RESOLVE(g_setAvailability, void (*)(void*, int), "_ZN17CHmiMainMenuEntry15setAvailabilityE13EAvailability",
                0x025535db);
    OWN_RESOLVE(g_focusForTarget, unsigned (*)(void*, int),
                "_ZNK20CHmiMenuProviderBase29getMenuEntryFidForTargetStateEi", 0x03519861);
    OWN_RESOLVE(g_priority, unsigned (*)(void*), "_ZNK13CHmiMenuEntry11getPriorityEv", 0x02553b1b);
    OWN_RESOLVE(g_target, int (*)(void*), "_ZNK13CHmiMenuEntry16getTargetStateIdEv", 0x02553ad5);
#undef OWN_RESOLVE
    g_ownedApi.menu.find = &findCreated;
    g_ownedApi.menu.expectedFocus = kOwnedFocus;
    g_ownedApi.provider = &provider;
    g_ownedApi.releaseProvider = &releaseProvider;
    g_ownedApi.create = &create;
    g_ownedApi.findIn = &findIn;
    g_ownedApi.add = &add;
    g_ownedApi.remove = &remove;
    return true;
}

bool probe() {
    void* root = provider();
    if (!root) {
        report(2, "probe: state-1 main-menu provider unavailable; no menu change");
        return false;
    }
    // Ask the verified provider which native focus opens Media. Focus IDs may follow the configured menu.
    const unsigned mediaFocus = g_focusForTarget(root, 20);
    void* media = findIn(root, mediaFocus ? mediaFocus : 0x1c8a);
    void* occupied = findIn(root, kOwnedFocus);
    g_probeSnapshot.root = root;
    g_probeSnapshot.media = media;
    g_probeSnapshot.occupied = occupied;
    g_probeSnapshot.table = media ? *static_cast<void***>(media) : nullptr;
    const bool knownType = media && g_probeSnapshot.table == g_ownedApi.menu.table + 2;
    g_probeSnapshot.focus = knownType ? g_ownedApi.menu.focus(media) : 0;
    g_probeSnapshot.target = knownType ? g_target(media) : -1;
    g_probeSnapshot.domain = 0;
    g_probeSnapshot.priority = 0;
    const bool valid =
        knownType && !occupied && mediaFocus && g_probeSnapshot.focus == mediaFocus && g_probeSnapshot.target == 20;
    if (knownType) {
        memcpy(&g_probeSnapshot.domain, static_cast<unsigned char*>(media) + 0x94, sizeof(float));
        g_probeSnapshot.priority = g_priority(media);
    }
    if (valid) {
        g_mediaDomain = g_probeSnapshot.domain;
        g_mediaPriority = g_probeSnapshot.priority;
    }
    if (g_reported != 3 &&
        (!valid || !isfinite(g_mediaDomain) || g_mediaDomain < 0 || g_mediaDomain > 128 || g_mediaPriority > 1000000)) {
        alog("[HomeOwned] profile: root=%p media=%p occupied=%p table=%p focus=0x%x target=%d domain=%.3f priority=%u",
             root, media, occupied, g_probeSnapshot.table, g_probeSnapshot.focus, g_probeSnapshot.target,
             static_cast<double>(g_probeSnapshot.domain), g_probeSnapshot.priority);
    }
    if (media) {
        g_ownedApi.menu.release(media);
    }
    if (occupied) {
        g_ownedApi.menu.release(occupied);
    }
    releaseProvider(root);
    if (!valid || !isfinite(g_mediaDomain) || g_mediaDomain < 0 || g_mediaDomain > 128 || g_mediaPriority > 1000000) {
        report(3, "probe: Media identity/layout differs or reserved focus occupied; no menu change");
        return false;
    }
    report(4, "probe ready: state-1 provider and Media verified, owned focus 0x7ff1 free; no menu change");
    return true;
}

}  // namespace

bool nativeOwnedHomeUpdate(bool wanted, bool probing, bool connected) {
    if (!wanted && !probing && !g_owned.active()) {
        g_reported = -1;
        return false;
    }
    if (!hmiThread()) {
        report(0, "refused: app callback is not the native HMI main thread; no menu change");
        return false;
    }
    if (!g_resolved) {
        g_ok = resolve();
        g_resolved = true;
    }
    if (!g_ok) {
        report(1, "refused: owned-entry native API profile does not match 146");
        return false;
    }
    if (!wanted || !connected) {
        if (!g_owned.deactivate()) {
            report(7, "remove pending: retaining owned entry and references, no AA action");
            return false;
        }
        g_created = nullptr;
        if (probing) {
            probe();
        } else {
            report(5, "disabled/disconnected: owned main-menu entry removed");
        }
        return false;
    }
    if (!g_owned.active()) {
        if (!probe() || !pinHomeShortcutCode() || !g_owned.activate(g_ownedApi)) {
            report(6, "refused: owned main-menu publication did not pass; no AA action");
            return false;
        }
    }
    report(8, "active: owned Android Auto main-menu entry 0x7ff1 published");
    return g_owned.takeClick();
}

void nativeOwnedHomeClose() {
    if (g_owned.active() && hmiThread()) {
        g_owned.deactivate();
    }
}

bool nativeOwnedHomeActive() {
    return g_owned.active();
}

}  // namespace app
}  // namespace evo
