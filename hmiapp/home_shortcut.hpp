// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// An optional, reversible lease of the native home shortcut; the native ABI is resolved separately.
#ifndef ENTRY_AAD_HMIAPP_HOME_SHORTCUT_HPP
#define ENTRY_AAD_HMIAPP_HOME_SHORTCUT_HPP

#include <pthread.h>
#include <stdint.h>

namespace evo {
namespace app {

// Functions operate on opaque native objects. find() transfers one intrusive reference to release().
// table points at both Itanium ABI header words, followed by 60 primary slots and the secondary group.
struct HomeMenuApi {
    void** table;
    void* (*find)();
    void (*release)(void*);
    unsigned (*focus)(void*);
    int (*available)(void*);
    const void* (*text)(void*);
    bool (*validLabel)(const void*);
    bool (*equalVariant)(const void*, const void*);
    void (*copyVariant)(void*, const void*);
    void (*assignVariant)(void*, const void*);
    void (*destroyVariant)(void*);
    void (*makeString)(void*, const char*);
    void (*destroyString)(void*);
    void (*setSid)(void*, const void*, bool);
    void (*setText)(void*, const void*, bool);
    void (*setVariant)(void*, const void*, bool);
    int (*execute)(void*, unsigned);
    unsigned expectedFocus;  // zero keeps the legacy CarPlay focus; owned entries use their reserved focus
};

class HomeShortcutLease {
public:
    enum { kFocus = 0x2535, kTableWords = 66, kAvailable = 2 };
    HomeShortcutLease();
    // Called on the HMI app thread. Missing/not-yet-built/native-hidden entries are left unchanged.
    bool attach(const HomeMenuApi& api);
    void detach();
    bool update(const char* label);
    bool takeClick();
    bool active() const;

    // Only our per-instance table uses these callbacks. Clicks are queued, never dispatched on a native callback.
    static int clicked(void* entry, unsigned reason);
    static void sidChanged(void* entry, const void* value, bool notify);
    static void textChanged(void* entry, const void* value, bool notify);
    static void variantChanged(void* entry, const void* value, bool notify);

private:
    HomeShortcutLease(const HomeShortcutLease&) = delete;
    HomeShortcutLease& operator=(const HomeShortcutLease&) = delete;
    typedef void (*Setter)(void*, const void*, bool);
    static void changed(void* entry, const void* value, bool notify, unsigned kind);
    void writeLabel(bool notify);
    bool healthy() const;
    // Native CHmiGfxVariant copy ctor writes through +0x14 on 146 (24 bytes); leave spare aligned storage.
    union Storage {
        uint64_t align;
        unsigned char bytes[64];
    } saved_, shown_;
    HomeMenuApi api_;
    void* entry_;
    void* table_[kTableWords];
    pthread_t thread_;
    bool pending_, fault_, shownReady_, changing_, detachRequested_, labelDirty_;
    char label_[96];
};

// Reads the two opt-in files before resolving anything. Returns a click to consume on the app's status poll.
bool pollHomeShortcut(bool connected);
bool pollOwnedHomeShortcut(bool connected);
void closeOwnedHomeShortcut();
bool resolveHomeMenu146(HomeMenuApi* api);
void* homeRegistry146();
void* homeSymbol146(const char* name, uintptr_t address);
bool pinHomeShortcutCode();
void setOwnedHomeApp(void* app);
void wakeHomeShortcut();
void closeHomeShortcut();
void setHomeShortcutWake(void (*wake)());  // schedule the app's Runnable without waiting for the status poll

}  // namespace app
}  // namespace evo
#endif
