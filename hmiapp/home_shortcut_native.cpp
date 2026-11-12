// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Opt-in 146 home shortcut prototype: resolve named native APIs only after matching the loaded HMI Build ID.
#include <dlfcn.h>
#include <string.h>
#include <unistd.h>

#include "../platform/service_contract.hpp"
#include "app_log.hpp"
#include "home_shortcut.hpp"

#if defined(__linux__) && defined(__arm__)
#include <elf.h>
#include <link.h>
#endif

namespace evo {
namespace app {
namespace {

HomeShortcutLease g_home;
HomeMenuApi g_api = {};
bool g_checked = false, g_supported = false, g_blocked = false;
int g_reported = -1;

#if defined(__linux__) && defined(__arm__)
struct MainModule {
    uintptr_t bias;
    bool matched;
};

bool mapped(const dl_phdr_info* info, Elf32_Addr va, size_t size) {
    for (unsigned i = 0; i < info->dlpi_phnum; ++i) {
        const Elf32_Phdr& p = info->dlpi_phdr[i];
        if (p.p_type == PT_LOAD && (p.p_flags & PF_R) && va >= p.p_vaddr &&
            uint64_t(va) + size <= uint64_t(p.p_vaddr) + p.p_memsz) {
            return true;
        }
    }
    return false;
}

int inspectMain(dl_phdr_info* info, size_t, void* data) {
    if (info->dlpi_name && info->dlpi_name[0]) {
        return 0;
    }
    MainModule* main = static_cast<MainModule*>(data);
    main->bias = info->dlpi_addr;
    const unsigned char expected[] = {0xb5, 0x54, 0x9e, 0x30, 0x78, 0xe3, 0xa3, 0x47, 0xb8, 0xf1,
                                      0xbf, 0x85, 0x6a, 0x36, 0xe1, 0x3c, 0x45, 0x65, 0x47, 0xdb};
    for (unsigned i = 0; i < info->dlpi_phnum; ++i) {
        const Elf32_Phdr& p = info->dlpi_phdr[i];
        if (p.p_type != PT_NOTE || p.p_filesz > 4096 || !mapped(info, p.p_vaddr, p.p_filesz)) {
            continue;
        }
        const unsigned char* note = reinterpret_cast<const unsigned char*>(info->dlpi_addr + p.p_vaddr);
        size_t offset = 0;
        while (offset <= p.p_filesz && p.p_filesz - offset >= sizeof(Elf32_Nhdr)) {
            Elf32_Nhdr header;
            memcpy(&header, note + offset, sizeof(header));
            offset += sizeof(header);
            const uint64_t names = (uint64_t(header.n_namesz) + 3) & ~uint64_t(3);
            const uint64_t descs = (uint64_t(header.n_descsz) + 3) & ~uint64_t(3);
            if (names + descs > p.p_filesz - offset) {
                break;
            }
            if (header.n_type == NT_GNU_BUILD_ID && header.n_namesz == 4 && header.n_descsz == sizeof(expected) &&
                !memcmp(note + offset, "GNU", 4) && !memcmp(note + offset + names, expected, sizeof(expected))) {
                main->matched = true;
            }
            offset += static_cast<size_t>(names + descs);
        }
    }
    return 1;
}

void* (*g_registry)() = nullptr;
void (*g_find)(void**, void*, unsigned) = nullptr;
void (*g_release)(void*) = nullptr;
bool (*g_isString)(const void*) = nullptr;
bool (*g_isResource)(const void*) = nullptr;

bool validLabel(const void* label) {
    return label && (g_isString(label) || g_isResource(label));
}

void* findEntry() {
    // The named native get<> returns CPluginInstanceCacheUsage (one pointer, returned in r0 on ARM).
    // The holder's +8 pointer is also used by native EntertainmentHero::getMainMenuEntry on this exact build.
    void* holder = g_registry();
    if (!holder) {
        return nullptr;
    }
    void* registry = nullptr;
    memcpy(&registry, static_cast<unsigned char*>(holder) + 8, sizeof(registry));
    void* entry = nullptr;
    if (registry) {
        g_find(&entry, registry, HomeShortcutLease::kFocus);  // intrusive_ptr return uses a hidden first argument
    }
    return entry;
}

void releaseEntry(void* entry) {
    // Use BMW's intrusive_ptr destructor: never guess the reference count, virtual base or deleting destructor.
    g_release(&entry);
}

void* resolve(const MainModule& main, const char* name, uintptr_t va) {
    void* address = dlsym(RTLD_DEFAULT, name);
    return reinterpret_cast<uintptr_t>(address) == main.bias + va ? address : nullptr;
}

bool resolveNative() {
    if (sizeof(void*) != 4) {
        return false;
    }
    MainModule main = {0, false};
    dl_iterate_phdr(&inspectMain, &main);
    if (!main.matched) {
        return false;
    }
#define RESOLVE(field, type, name, va) field = reinterpret_cast<type>(resolve(main, name, va))
    RESOLVE(g_registry, void* (*)(),
            "_ZN9hmiplugin3getI24CHmiMenuProviderRegistryEENS_25CPluginInstanceCacheUsageIT_EEv", 0x025407dd);
    RESOLVE(g_find, void (*)(void**, void*, unsigned), "_ZN24CHmiMenuProviderRegistry13findMenuEntryEj", 0x02507f71);
    RESOLVE(g_release, void (*)(void*), "_ZN5boost13intrusive_ptrI13IHmiMenuEntryED1Ev", 0x0253e1f1);
    RESOLVE(g_api.table, void**, "_ZTV24CHmiCarPlayMainMenuEntry", 0x036df930);
    RESOLVE(g_api.focus, unsigned (*)(void*), "_ZNK13CHmiMenuEntry10getFocusIdEv", 0x02553b23);
    RESOLVE(g_api.available, int (*)(void*), "_ZNK13CHmiMenuEntry11isAvailableEv", 0x02553a7b);
    RESOLVE(g_api.text, const void* (*)(void*), "_ZNK13CHmiMenuEntry16getMenuEntryTextEv", 0x02553a8b);
    RESOLVE(g_isString, bool (*)(const void*), "_ZNK14CHmiGfxVariant8isOfTypeI10THmiStringItEEEbv", 0x02513755);
    RESOLVE(g_isResource, bool (*)(const void*), "_ZNK14CHmiGfxVariant8isOfTypeI18SHmiResourceHandleEEbv", 0x0252525d);
    RESOLVE(g_api.equalVariant, bool (*)(const void*, const void*), "_ZNK14CHmiGfxVarianteqIS_EEbRKT_", 0x0251cfff);
    RESOLVE(g_api.copyVariant, void (*)(void*, const void*), "_ZN14CHmiGfxVariantC1ERKS_", 0x0306a337);
    RESOLVE(g_api.assignVariant, void (*)(void*, const void*), "_ZN14CHmiGfxVariantaSERKS_", 0x0306a625);
    RESOLVE(g_api.destroyVariant, void (*)(void*), "_ZN14CHmiGfxVariantD1Ev", 0x0306a571);
    RESOLVE(g_api.makeString, void (*)(void*, const char*), "_ZN10THmiStringItEC1ItvEEPKc", 0x024cbc45);
    RESOLVE(g_api.destroyString, void (*)(void*), "_ZN10THmiStringItED1Ev", 0x024c5eaf);
    RESOLVE(g_api.setSid, void (*)(void*, const void*, bool),
            "_ZN13CHmiMenuEntry15setMenuEntrySIDERK18SHmiResourceHandleb", 0x03518a85);
    RESOLVE(g_api.setText, void (*)(void*, const void*, bool),
            "_ZN13CHmiMenuEntry16setMenuEntryTextERK10THmiStringItEb", 0x03518a17);
    RESOLVE(g_api.setVariant, void (*)(void*, const void*, bool),
            "_ZN13CHmiMenuEntry19setMenuEntryVariantERK14CHmiGfxVariantb", 0x035188b1);
    RESOLVE(g_api.execute, int (*)(void*, unsigned), "_ZN24CHmiCarPlayMainMenuEntry7executeE14EExecuteReason",
            0x025eafb7);
#undef RESOLVE
    g_api.find = &findEntry;
    g_api.release = &releaseEntry;
    g_api.validLabel = &validLabel;
    return g_registry && g_find && g_release && g_isString && g_isResource && g_api.equalVariant && g_api.table &&
           g_api.focus && g_api.available && g_api.text && g_api.copyVariant && g_api.assignVariant &&
           g_api.destroyVariant && g_api.makeString && g_api.destroyString && g_api.setSid && g_api.setText &&
           g_api.setVariant && g_api.execute;
}

bool pinPlugin() {
    static bool pinned = false;
    if (pinned) {
        return true;
    }
    Dl_info self;
    memset(&self, 0, sizeof(self));
    if (!dladdr(reinterpret_cast<void*>(&pollHomeShortcut), &self) || !self.dli_fname) {
        return false;
    }
    // Native callers can have fetched a shim just before detach. Keep its code resident until HMI exits;
    // late shims then see no lease and touch neither the released entry nor an application object.
    void* handle = dlopen(self.dli_fname, RTLD_NOW | RTLD_NOLOAD | RTLD_NODELETE);
    if (!handle) {
        return false;
    }
    dlclose(handle);
    pinned = true;
    return true;
}
#else
bool resolveNative() {
    return false;
}
bool pinPlugin() {
    return false;
}
#endif

void report(int state, const char* message) {
    if (state != g_reported) {
        alog("[HomeShortcut] %s", message);
        g_reported = state;
    }
}

}  // namespace

bool resolveHomeMenu146(HomeMenuApi* api) {
    if (!g_checked) {
        g_supported = resolveNative();
        g_checked = true;
    }
    if (g_supported) {
        *api = g_api;
    }
    return g_supported;
}

void* homeRegistry146() {
#if defined(__linux__) && defined(__arm__)
    void* holder = g_registry ? g_registry() : nullptr;
    void* registry = nullptr;
    if (holder) {
        memcpy(&registry, static_cast<unsigned char*>(holder) + 8, sizeof(registry));
    }
    return registry;
#else
    return nullptr;
#endif
}

void* homeSymbol146(const char* name, uintptr_t address) {
#if defined(__linux__) && defined(__arm__)
    MainModule main = {0, false};
    dl_iterate_phdr(&inspectMain, &main);
    return main.matched ? resolve(main, name, address) : nullptr;
#else
    (void)name;
    (void)address;
    return nullptr;
#endif
}

bool pinHomeShortcutCode() {
    return pinPlugin();
}

bool pollLegacyHomeShortcut(bool connected) {
    const bool enabled = connected && access(contract::kHomeShortcut, F_OK) == 0;
    const bool probe = access(contract::kHomeShortcutProbe, F_OK) == 0;
    if (!enabled) {
        if (g_home.active()) {
            g_home.detach();
            report(0, "disabled: native shortcut restored");
        }
        g_blocked = false;
        if (!probe) {
            g_reported = -1;
            return false;
        }
    }
    if (!g_checked) {
        g_supported = resolveNative();
        g_checked = true;
    }
    if (!g_supported) {
        report(1, "refused: loaded HMI Build ID or named APIs do not match the 146 prototype");
        return false;
    }
    if (!enabled) {
        void* entry = g_api.find();
        if (!entry) {
            report(2, "probe: focus 0x2535 not built yet (no menu change)");
        } else {
            const bool expected = *static_cast<void***>(entry) == g_api.table + 2 &&
                                  g_api.focus(entry) == HomeShortcutLease::kFocus &&
                                  g_api.table[4] == reinterpret_cast<void*>(g_api.execute) &&
                                  g_api.table[17] == reinterpret_cast<void*>(g_api.setSid) &&
                                  g_api.table[18] == reinterpret_cast<void*>(g_api.setText) &&
                                  g_api.table[19] == reinterpret_cast<void*>(g_api.setVariant);
            const int available = expected ? g_api.available(entry) : -1;
            if (expected && available == HomeShortcutLease::kAvailable && g_api.validLabel(g_api.text(entry))) {
                report(3, "probe: native CarPlay home entry found, type and slots match, available (no menu change)");
            } else {
                report(4, "probe: entry type or availability differs; shortcut would be left untouched");
            }
            g_api.release(entry);
        }
        return false;
    }
    if (g_blocked) {
        return false;
    }
    if (!g_home.active() && !pinPlugin()) {
        g_blocked = true;
        report(8, "refused: could not keep native callback code resident");
        return false;
    }
    if (!g_home.active() && !g_home.attach(g_api)) {
        report(5, "waiting: home entry missing, hidden or different; no menu change");
        return false;
    }
    if (!g_home.update("Android Auto")) {
        g_home.detach();
        g_blocked = true;
        report(6, "native entry/thread changed: restored and blocked until home-shortcut is removed");
        return false;
    }
    report(7, "experimental shortcut active: native CarPlay home slot leased to Android Auto");
    return g_home.takeClick();
}

void closeHomeShortcut() {
    setHomeShortcutWake(nullptr);
    closeOwnedHomeShortcut();
    g_home.detach();
    g_blocked = false;
}

bool pollHomeShortcut(bool connected) {
    return pollOwnedHomeShortcut(connected);
}

}  // namespace app
}  // namespace evo
