// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Owns one native menu reference, its saved label, and a private vtable; restores them before releasing the reference.
#include "home_shortcut.hpp"

#include <stdio.h>
#include <string.h>

namespace evo {
namespace app {
namespace {

pthread_once_t g_once = PTHREAD_ONCE_INIT;
pthread_mutex_t g_mutex;
HomeShortcutLease* g_lease = nullptr;
void (*g_wake)() = nullptr;

void initMutex() {
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&g_mutex, &attr);
    pthread_mutexattr_destroy(&attr);
}
struct Lock {
    Lock() {
        pthread_once(&g_once, &initMutex);
        pthread_mutex_lock(&g_mutex);
    }
    ~Lock() { pthread_mutex_unlock(&g_mutex); }
};

bool complete(const HomeMenuApi& a) {
    return a.table && a.find && a.release && a.focus && a.available && a.text && a.validLabel && a.equalVariant &&
           a.copyVariant && a.assignVariant && a.destroyVariant && a.makeString && a.destroyString && a.setSid &&
           a.setText && a.setVariant && a.execute;
}

}  // namespace

void setHomeShortcutWake(void (*wake)()) {
    Lock lock;
    g_wake = wake;
}

void wakeHomeShortcut() {
    Lock lock;
    if (g_wake) {
        g_wake();
    }
}

HomeShortcutLease::HomeShortcutLease()
    : api_(),
      entry_(nullptr),
      table_(),
      thread_(),
      pending_(false),
      fault_(false),
      shownReady_(false),
      changing_(false),
      detachRequested_(false),
      labelDirty_(false) {
    label_[0] = 0;
}

bool HomeShortcutLease::attach(const HomeMenuApi& api) {
    Lock lock;
    if (entry_) {
        return healthy();
    }
    if (g_lease || changing_ || !complete(api)) {
        return false;
    }
    void* entry = api.find();
    if (!entry) {
        return false;
    }
    if (*static_cast<void***>(entry) != api.table + 2 ||
        api.focus(entry) != (api.expectedFocus ? api.expectedFocus : kFocus) || api.available(entry) != kAvailable ||
        !api.text(entry) || !api.validLabel(api.text(entry))) {
        api.release(entry);
        return false;
    }
    // Validate the slots we replace, rather than trusting the RTTI name alone.
    if (api.table[4] != reinterpret_cast<void*>(api.execute) || api.table[17] != reinterpret_cast<void*>(api.setSid) ||
        api.table[18] != reinterpret_cast<void*>(api.setText) ||
        api.table[19] != reinterpret_cast<void*>(api.setVariant)) {
        api.release(entry);
        return false;
    }
    api.copyVariant(saved_.bytes, api.text(entry));
    api_ = api;
    memcpy(table_, api.table, sizeof(table_));
    table_[4] = reinterpret_cast<void*>(&clicked);
    table_[17] = reinterpret_cast<void*>(&sidChanged);
    table_[18] = reinterpret_cast<void*>(&textChanged);
    table_[19] = reinterpret_cast<void*>(&variantChanged);
    entry_ = entry;
    thread_ = pthread_self();
    pending_ = fault_ = false;
    shownReady_ = false;
    snprintf(label_, sizeof(label_), "%s", "Android Auto");
    g_lease = this;
    *static_cast<void***>(entry_) = table_ + 2;
    writeLabel(true);
    return entry_ != nullptr;
}

bool HomeShortcutLease::healthy() const {
    if (!entry_ || fault_ || changing_ || !shownReady_ || !pthread_equal(thread_, pthread_self()) ||
        *static_cast<void***>(entry_) != table_ + 2 || api_.available(entry_) != kAvailable) {
        return false;
    }
    const void* label = api_.text(entry_);
    return label && api_.validLabel(label) && api_.equalVariant(label, shown_.bytes);
}

bool HomeShortcutLease::active() const {
    Lock lock;
    return entry_ != nullptr;
}

void HomeShortcutLease::writeLabel(bool notify) {
    changing_ = true;
    labelDirty_ = false;
    Storage text;
    api_.makeString(text.bytes, label_);
    // Direct native setter, not the virtual hook: our own label must not replace the saved native label.
    api_.setText(entry_, text.bytes, notify);
    // A native observer may have changed the caption during notification. Keep its saved value, then reapply
    // our caption without another notification cycle (and without recursive calls into the same observer).
    if (labelDirty_) {
        api_.setText(entry_, text.bytes, false);
    }
    api_.destroyString(text.bytes);
    if (shownReady_) {
        api_.assignVariant(shown_.bytes, api_.text(entry_));
    } else {
        api_.copyVariant(shown_.bytes, api_.text(entry_));
        shownReady_ = true;
    }
    changing_ = false;
    if (detachRequested_) {
        detachRequested_ = false;
        detach();
    }
}

bool HomeShortcutLease::update(const char* label) {
    Lock lock;
    if (!healthy()) {
        return false;
    }
    char next[sizeof(label_)];
    snprintf(next, sizeof(next), "%s", label);
    if (strcmp(label_, next)) {
        memcpy(label_, next, strlen(next) + 1);
        writeLabel(true);
    }
    return healthy();
}

void HomeShortcutLease::detach() {
    Lock lock;
    if (changing_) {
        detachRequested_ = true;
        return;
    }
    if (!entry_) {
        return;
    }
    changing_ = true;
    void* entry = entry_;
    if (*static_cast<void***>(entry) == table_ + 2) {
        // A foreign-thread native setter was forwarded untouched; preserve its newer native label on restoration.
        if (api_.validLabel(api_.text(entry)) &&
            (fault_ || (shownReady_ && !api_.equalVariant(api_.text(entry), shown_.bytes)))) {
            api_.assignVariant(saved_.bytes, api_.text(entry));
        }
        *static_cast<void***>(entry) = api_.table + 2;
        // Unpublish before notifying observers: reentrant native updates must stay native.
        g_lease = nullptr;
        api_.setVariant(entry, saved_.bytes, pthread_equal(thread_, pthread_self()));
    } else {
        // Another owner changed this instance. Do not overwrite its vptr or label.
        g_lease = nullptr;
    }
    entry_ = nullptr;
    pending_ = false;
    api_.destroyVariant(saved_.bytes);
    if (shownReady_) {
        api_.destroyVariant(shown_.bytes);
        shownReady_ = false;
    }
    api_.release(entry);
    changing_ = detachRequested_ = false;
}

bool HomeShortcutLease::takeClick() {
    Lock lock;
    const bool clicked = healthy() && pending_;
    pending_ = false;
    return clicked;
}

int HomeShortcutLease::clicked(void* entry, unsigned) {
    Lock lock;
    if (g_lease && g_lease->entry_ == entry) {
        if (g_lease->healthy() && !g_lease->pending_) {
            g_lease->pending_ = true;
            if (g_wake) {
                g_wake();
            }
        }
        return 1;
    }
    // A callback fetched before detach may arrive later. Its entry may already have been released.
    return 0;
}

void HomeShortcutLease::changed(void* entry, const void* value, bool notify, unsigned kind) {
    Lock lock;
    HomeShortcutLease* lease = g_lease;
    if (!lease || lease->entry_ != entry) {
        return;
    }
    Setter setter = kind == 0 ? lease->api_.setSid : kind == 1 ? lease->api_.setText : lease->api_.setVariant;
    if (!pthread_equal(lease->thread_, pthread_self()) || lease->fault_) {
        lease->fault_ = true;
        setter(entry, value, notify);
        return;
    }
    // Preserve native changes (resource IDs as well as strings), while presenting a consistent AA label/action pair.
    setter(entry, value, false);
    lease->api_.assignVariant(lease->saved_.bytes, lease->api_.text(entry));
    if (lease->changing_) {
        lease->labelDirty_ = true;
        return;
    }
    lease->writeLabel(notify);
}

void HomeShortcutLease::sidChanged(void* entry, const void* value, bool notify) {
    changed(entry, value, notify, 0);
}
void HomeShortcutLease::textChanged(void* entry, const void* value, bool notify) {
    changed(entry, value, notify, 1);
}
void HomeShortcutLease::variantChanged(void* entry, const void* value, bool notify) {
    changed(entry, value, notify, 2);
}

}  // namespace app
}  // namespace evo
