// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Use the verified native coroutine event. No menu object is touched on the PluginApp bmw::Looper thread.
#include "home_dispatch.hpp"

#include <dlfcn.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

#include <atomic>
#include <memory>

#include "../platform/service_contract.hpp"
#include "app_log.hpp"
#include "home_shortcut.hpp"

#if defined(__linux__) && defined(__arm__)
#include <elf.h>
#include <link.h>
#endif

// Native IHmiCoroutine has D1, D0, step, getIsError. Returning false from step completes a native job.
class IHmiCoroutine {
public:
    virtual ~IHmiCoroutine() {}
    virtual bool step() = 0;
    virtual bool getIsError() = 0;
};

namespace evo {
namespace app {
namespace {
void* g_ownerApp = nullptr;
void* g_procUnit = nullptr;
std::atomic<bool> g_queued(false), g_requested(false), g_probe(false), g_connected(false), g_clicked(false);
std::atomic<bool> g_published(false), g_closed(false);
std::atomic<bool> g_dirty(false);
bool g_checked = false, g_supported = false, g_refusal = false;
void** g_eventTable = nullptr;
unsigned short* g_eventGroup = nullptr;
void (*g_setCoroutine)(void*, const void*) = nullptr;
void* (*g_currentProcUnit)() = nullptr;

#if defined(__linux__) && defined(__arm__)
struct Module {
    uintptr_t base;
    bool matched;
};
int inspectCom(dl_phdr_info* info, size_t, void* raw) {
    const char* path = info->dlpi_name;
    const char* name = path ? strrchr(path, '/') : nullptr;
    name = name ? name + 1 : path;
    if (!name || strcmp(name, "libhmicom.so")) {
        return 0;
    }
    Module* result = static_cast<Module*>(raw);
    const unsigned char expected[20] = {0x65, 0x2c, 0xda, 0x55, 0x03, 0x44, 0x62, 0x98, 0xd8, 0x9c,
                                        0x0c, 0x5f, 0xf7, 0x2d, 0xb2, 0x1d, 0xe4, 0x33, 0x79, 0x6d};
    for (unsigned i = 0; i < info->dlpi_phnum; ++i) {
        const Elf32_Phdr& note = info->dlpi_phdr[i];
        if (note.p_type != PT_NOTE || note.p_filesz > 4096) {
            continue;
        }
        bool mapped = false;
        for (unsigned j = 0; j < info->dlpi_phnum; ++j) {
            const Elf32_Phdr& load = info->dlpi_phdr[j];
            if (load.p_type == PT_LOAD && (load.p_flags & PF_R) && note.p_vaddr >= load.p_vaddr &&
                uint64_t(note.p_vaddr) + note.p_filesz <= uint64_t(load.p_vaddr) + load.p_memsz) {
                mapped = true;
            }
        }
        if (!mapped) {
            continue;
        }
        const unsigned char* bytes = reinterpret_cast<const unsigned char*>(info->dlpi_addr + note.p_vaddr);
        size_t offset = 0;
        while (offset <= note.p_filesz && note.p_filesz - offset >= sizeof(Elf32_Nhdr)) {
            Elf32_Nhdr header;
            memcpy(&header, bytes + offset, sizeof(header));
            offset += sizeof(header);
            const uint64_t names = (uint64_t(header.n_namesz) + 3) & ~uint64_t(3);
            const uint64_t descs = (uint64_t(header.n_descsz) + 3) & ~uint64_t(3);
            if (names + descs > note.p_filesz - offset) {
                break;
            }
            if (header.n_type == NT_GNU_BUILD_ID && header.n_namesz == 4 && header.n_descsz == 20 &&
                !memcmp(bytes + offset, "GNU", 4) && !memcmp(bytes + offset + names, expected, 20)) {
                result->base = info->dlpi_addr;
                result->matched = true;
            }
            offset += static_cast<size_t>(names + descs);
        }
    }
    return 1;
}

bool prepare() {
    HomeMenuApi original;
    if (!g_ownerApp || !resolveHomeMenu146(&original) || !pinHomeShortcutCode()) {
        return false;
    }
    Module com = {0, false};
    dl_iterate_phdr(&inspectCom, &com);
    if (!com.matched) {
        alog("[HomeOwned] refused: loaded libhmicom Build ID differs");
        return false;
    }
    // HmiMain3D exports canonical PLT addresses for these undefined functions. RTLD_DEFAULT can return
    // those stubs; resolve from the already-loaded defining library, as the native integration test does.
    void* handle = dlopen("libhmicom.so", RTLD_LAZY | RTLD_NOLOAD);
    if (!handle) {
        alog("[HomeOwned] refused: loaded libhmicom handle unavailable");
        return false;
    }
    void* current = dlsym(handle, "_Z14getHmiProcUnitv");
    void* setter = dlsym(handle, "_ZN25CHmiCoroutineExecuteEvent12setCoroutineESt10shared_ptrI13IHmiCoroutineE");
    dlclose(handle);
    if (reinterpret_cast<uintptr_t>(current) != com.base + 0x157fd ||
        reinterpret_cast<uintptr_t>(setter) != com.base + 0x1ad77) {
        alog("[HomeOwned] refused: libhmicom function addresses current=%p setter=%p base=%p", current, setter,
             reinterpret_cast<void*>(com.base));
        return false;
    }
    g_currentProcUnit = reinterpret_cast<void* (*)()>(current);
    g_setCoroutine = reinterpret_cast<void (*)(void*, const void*)>(setter);
    g_eventTable = static_cast<void**>(homeSymbol146("_ZTV25CHmiCoroutineExecuteEvent", 0x040f1e98));
    g_eventGroup =
        static_cast<unsigned short*>(homeSymbol146("_ZN25CHmiCoroutineExecuteEvent10EVENTGROUPE", 0x040f26ac));
    void** connectorTable = static_cast<void**>(homeSymbol146("_ZTV24CLocalPluginAppConnector", 0x040c8198));
    void** adapterTable = static_cast<void**>(homeSymbol146("_ZTV17CLocalCommAdapter", 0x040c8380));
    void** messengerTable = static_cast<void**>(homeSymbol146("_ZTV16CHmiGenMessenger", 0x040c8800));
    void** procTable = static_cast<void**>(homeSymbol146("_ZTV15CHmiAppProcUnit", 0x0367c1c0));
    if (!g_eventTable || !g_eventGroup || !*g_eventGroup || !connectorTable || !adapterTable || !messengerTable ||
        !procTable) {
        return false;
    }
    void* connector = nullptr;
    memcpy(&connector, static_cast<unsigned char*>(g_ownerApp) + 0x68, sizeof(connector));
    if (!connector || *static_cast<void***>(connector) != connectorTable + 2) {
        alog("[HomeOwned] refused: connector table differs (connector=%p table=%p)", connector,
             connector ? *static_cast<void***>(connector) : nullptr);
        return false;
    }
    void* adapter = nullptr;
    memcpy(&adapter, static_cast<unsigned char*>(connector) + 4, sizeof(adapter));
    if (!adapter || *static_cast<void***>(adapter) != adapterTable + 2) {
        alog("[HomeOwned] refused: adapter table differs (adapter=%p table=%p)", adapter,
             adapter ? *static_cast<void***>(adapter) : nullptr);
        return false;
    }
    // CLocalCommAdapter constructs CHmiGenMessenger at +0x108. Its init stores getHmiProcUnit() at
    // messenger+0x10; every invoke queues to that exact pointer (virtual slot 5). CommAdapterBase is
    // a different subobject at +0x54 and its optional proc-unit field is not this outgoing queue.
    void* messenger = static_cast<unsigned char*>(adapter) + 0x108;
    if (*static_cast<void***>(messenger) != messengerTable + 2) {
        alog("[HomeOwned] refused: native messenger table differs");
        return false;
    }
    memcpy(&g_procUnit, static_cast<unsigned char*>(messenger) + 0x10, sizeof(g_procUnit));
    if (!g_procUnit || *static_cast<void***>(g_procUnit) != procTable + 2) {
        alog("[HomeOwned] refused: native AppProcUnit table differs (unit=%p)", g_procUnit);
        g_procUnit = nullptr;
        return false;
    }
    return true;
}
#else
bool prepare() {
    return false;
}
#endif

void enqueue();
class MenuJob : public IHmiCoroutine {
public:
    bool step() override {
        g_dirty = false;
        if (g_closed) {
            nativeOwnedHomeClose();
            g_published = nativeOwnedHomeActive();
        } else if (onOwnedNativeThread()) {
            const bool wanted = g_requested, connected = g_connected, probing = g_probe;
            if (nativeOwnedHomeUpdate(wanted, probing, connected)) {
                g_clicked = true;
                wakeHomeShortcut();
            }
            g_published = nativeOwnedHomeActive();
        } else {
            alog("[HomeOwned] refused: coroutine executed in a different native proc unit");
        }
        g_queued = false;
        if (g_dirty.exchange(false)) {
            enqueue();
        }
        return false;
    }
    bool getIsError() override { return false; }
};

void enqueue() {
    g_dirty = true;
    if (!g_checked) {
        g_supported = prepare();
        g_checked = true;
    }
    if (!g_supported) {
        if (!g_refusal) {
            alog("[HomeOwned] refused: native dispatcher/connector profile mismatch");
            g_refusal = true;
        }
        return;
    }
    if (g_queued.exchange(true)) {
        return;
    }
    std::shared_ptr<IHmiCoroutine> job(new MenuJob);
    // Same zero-initialized 0x20-byte event as the native coroutine executor creates when requeuing a job.
    void* event = ::operator new(0x20);
    memset(event, 0, 0x20);
    *static_cast<void***>(event) = g_eventTable + 2;
    const uint32_t identity = (uint32_t(*g_eventGroup) << 16) | 0xffff;
    memcpy(static_cast<unsigned char*>(event) + 4, &identity, sizeof(identity));
    g_setCoroutine(event, &job);
    void** unitTable = *static_cast<void***>(g_procUnit);
    reinterpret_cast<void (*)(void*, void*)>(unitTable[5])(g_procUnit, event);
}
}  // namespace

void setOwnedHomeApp(void* app) {
    g_ownerApp = app;
    g_closed = false;
}
bool onOwnedNativeThread() {
    return g_currentProcUnit && g_currentProcUnit() == g_procUnit;
}

bool pollOwnedHomeShortcut(bool connected) {
    const bool wasRequested = g_requested, wasProbing = g_probe;
    g_requested = access(contract::kHomeShortcut, F_OK) == 0;
    g_probe = access(contract::kHomeShortcutProbe, F_OK) == 0;
    g_connected = connected;
    if (g_requested || g_probe || g_published || g_queued || wasRequested != g_requested || wasProbing != g_probe) {
        enqueue();
    }
    return g_clicked.exchange(false);
}

void closeOwnedHomeShortcut() {
    g_closed = true;
    g_requested = false;
    g_probe = false;
    g_connected = false;
    g_clicked = false;
    if (g_supported) {
        enqueue();
    }
}

}  // namespace app
}  // namespace evo
