// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// A fake native menu drives the real lease, including callback dispatch, resource ownership and restoration.
#include <stdio.h>
#include <string.h>

#include <new>
#include <string>

#include "../hmiapp/home_owned.hpp"
#include "../hmiapp/home_shortcut.hpp"
#include "../hmiapp/projection_entry.hpp"

using namespace evo::app;

namespace {
int failures = 0, finds = 0, releases = 0, copies = 0, destroys = 0, nativeClicks = 0;
int wakes = 0;
void wake() {
    ++wakes;
}
#define CHECK(x)                                        \
    do {                                                \
        if (!(x)) {                                     \
            printf("FAIL line %d: %s\n", __LINE__, #x); \
            ++failures;                                 \
        }                                               \
    } while (0)

struct Variant {
    std::string text;
    unsigned sid;
    bool valid;
    Variant() : text("Apple CarPlay"), sid(0), valid(true) {}
};
struct Entry {
    void** vptr;
    Variant label;
    unsigned focus;
    int available, refs, notifications;
    void (*observer)();
    Entry()
        : vptr(nullptr), focus(HomeShortcutLease::kFocus), available(2), refs(1), notifications(0), observer(nullptr) {}
};
static_assert(sizeof(Variant) <= 64, "fake variant exceeds opaque storage");

Entry* current = nullptr;
void* table[HomeShortcutLease::kTableWords];
bool nullText = false;

void notify(Entry& e, bool enabled) {
    if (enabled) {
        ++e.notifications;
        if (e.observer) {
            e.observer();
        }
    }
}

void* find() {
    ++finds;
    if (current) {
        ++current->refs;
    }
    return current;
}
void release(void* p) {
    ++releases;
    --static_cast<Entry*>(p)->refs;
}
unsigned focus(void* p) {
    return static_cast<Entry*>(p)->focus;
}
int available(void* p) {
    return static_cast<Entry*>(p)->available;
}
const void* text(void* p) {
    return nullText ? nullptr : &static_cast<Entry*>(p)->label;
}
bool validLabel(const void* p) {
    return static_cast<const Variant*>(p)->valid;
}
bool equalVariant(const void* a, const void* b) {
    const Variant& left = *static_cast<const Variant*>(a);
    const Variant& right = *static_cast<const Variant*>(b);
    return left.valid == right.valid && left.text == right.text && left.sid == right.sid;
}
void copyVariant(void* out, const void* in) {
    new (out) Variant(*static_cast<const Variant*>(in));
    ++copies;
}
void assignVariant(void* out, const void* in) {
    *static_cast<Variant*>(out) = *static_cast<const Variant*>(in);
}
void destroyVariant(void* p) {
    static_cast<Variant*>(p)->~Variant();
    ++destroys;
}
void makeString(void* out, const char* in) {
    new (out) std::string(in);
}
void destroyString(void* p) {
    static_cast<std::string*>(p)->~basic_string();
}
void setSid(void* p, const void* in, bool notify) {
    Entry* e = static_cast<Entry*>(p);
    e->label.sid = *static_cast<const unsigned*>(in);
    e->label.text.clear();
    ::notify(*e, notify);
}
void setText(void* p, const void* in, bool notify) {
    Entry* e = static_cast<Entry*>(p);
    e->label.text = *static_cast<const std::string*>(in);
    e->label.sid = 0;
    ::notify(*e, notify);
}
void setVariant(void* p, const void* in, bool notify) {
    Entry* e = static_cast<Entry*>(p);
    e->label = *static_cast<const Variant*>(in);
    ::notify(*e, notify);
}
int execute(void*, unsigned) {
    ++nativeClicks;
    return 9;
}

HomeMenuApi api(Entry& entry) {
    current = &entry;
    nullText = false;
    memset(table, 0, sizeof(table));
    table[4] = reinterpret_cast<void*>(&execute);
    table[17] = reinterpret_cast<void*>(&setSid);
    table[18] = reinterpret_cast<void*>(&setText);
    table[19] = reinterpret_cast<void*>(&setVariant);
    entry.vptr = table + 2;
    HomeMenuApi result = {table,         find,         release,     focus,         available,      text,
                          validLabel,    equalVariant, copyVariant, assignVariant, destroyVariant, makeString,
                          destroyString, setSid,       setText,     setVariant,    execute,        0};
    return result;
}

void click(Entry& e) {
    reinterpret_cast<int (*)(void*, unsigned)>(e.vptr[2])(&e, 0);
}
void nativeText(Entry& e, const std::string& value, bool notify) {
    reinterpret_cast<void (*)(void*, const void*, bool)>(e.vptr[16])(&e, &value, notify);
}

void lifecycle() {
    setHomeShortcutWake(&wake);
    Entry e;
    HomeMenuApi native = api(e);
    HomeShortcutLease lease, other;
    CHECK(e.refs == 1 && e.label.text == "Apple CarPlay");
    CHECK(lease.attach(native));
    CHECK(e.refs == 2 && e.vptr != table + 2 && e.label.text == "Android Auto");
    CHECK(!other.attach(native));
    CHECK(table[4] == reinterpret_cast<void*>(&execute));  // shared BMW table stays unchanged
    for (unsigned i = 0; i < HomeShortcutLease::kTableWords; ++i) {
        if (i != 4 && i != 17 && i != 18 && i != 19) {
            CHECK((e.vptr - 2)[i] == table[i]);
        }
    }
    click(e);
    click(e);
    CHECK(nativeClicks == 0 && wakes == 1 && lease.takeClick() && !lease.takeClick());
    CHECK(lease.update("Android Auto : connexion..."));
    const int notifications = e.notifications;
    CHECK(lease.update("Android Auto : connexion...") && e.notifications == notifications);
    CHECK(e.label.text == "Android Auto : connexion...");
    click(e);
    lease.detach();
    CHECK(e.refs == 1 && e.vptr == table + 2 && e.label.text == "Apple CarPlay");
    CHECK(!lease.active() && !lease.takeClick());
    lease.detach();
    click(e);
    CHECK(nativeClicks == 1);
    // A late callback must not dereference even a dead entry address after restoration.
    CHECK(HomeShortcutLease::clicked(reinterpret_cast<void*>(1), 0) == 0);
    HomeShortcutLease::textChanged(reinterpret_cast<void*>(1), nullptr, true);
    setHomeShortcutWake(nullptr);
}

void preserveNativeLabels() {
    for (unsigned kind = 0; kind < 3; ++kind) {
        Entry e;
        HomeMenuApi native = api(e);
        HomeShortcutLease lease;
        CHECK(lease.attach(native));
        const int before = e.notifications;
        Variant value;
        value.text = "New native text";
        value.sid = 77;
        unsigned sid = 42;
        std::string name("Native connection changed");
        const void* in = kind == 0   ? static_cast<const void*>(&sid)
                         : kind == 1 ? static_cast<const void*>(&name)
                                     : static_cast<const void*>(&value);
        reinterpret_cast<void (*)(void*, const void*, bool)>(e.vptr[15 + kind])(&e, in, true);
        CHECK(e.label.text == "Android Auto" && e.label.sid == 0);
        CHECK(e.notifications == before + 1);
        lease.detach();
        CHECK(e.refs == 1);
        CHECK(kind != 0 || (e.label.sid == sid && e.label.text.empty()));
        CHECK(kind != 1 || (e.label.sid == 0 && e.label.text == name));
        CHECK(kind != 2 || (e.label.sid == 77 && e.label.text == value.text));
    }
    Entry e;
    HomeMenuApi native = api(e);
    HomeShortcutLease lease;
    CHECK(lease.attach(native));
    const int before = e.notifications;
    nativeText(e, "Silent native update", false);
    CHECK(e.notifications == before && e.label.text == "Android Auto");
    lease.detach();
    CHECK(e.label.text == "Silent native update");
}

void refusals() {
    Entry e;
    HomeMenuApi native = api(e);
    HomeShortcutLease lease;
    HomeMenuApi incomplete = native;
    incomplete.copyVariant = nullptr;
    const int before = finds;
    CHECK(!lease.attach(incomplete) && finds == before);
    current = nullptr;
    CHECK(!lease.attach(native));
    current = &e;
    for (unsigned kind = 0; kind < 6; ++kind) {
        native = api(e);
        void* different[HomeShortcutLease::kTableWords] = {};
        if (kind == 0) {
            e.vptr = different + 2;
        } else if (kind == 1) {
            e.focus = 20;
        } else if (kind == 2) {
            e.available = 0;
        } else if (kind == 3) {
            nullText = true;
        } else if (kind == 4) {
            table[4] = nullptr;
        } else {
            e.label.valid = false;
        }
        CHECK(!lease.attach(native) && e.refs == 1 && e.label.text == "Apple CarPlay");
        e.focus = HomeShortcutLease::kFocus;
        e.available = 2;
        e.label.valid = true;
    }
    native = api(e);
    CHECK(lease.attach(native));
    e.available = 0;
    click(e);
    CHECK(!lease.takeClick() && !lease.update("Android Auto"));
    lease.detach();
    CHECK(e.available == 0 && e.label.text == "Apple CarPlay");

    e.available = 2;
    CHECK(lease.attach(native));
    void* anotherTable[HomeShortcutLease::kTableWords] = {};
    e.vptr = anotherTable + 2;
    e.label.text = "Another owner";
    CHECK(!lease.update("Android Auto"));
    lease.detach();
    CHECK(e.vptr == anotherTable + 2 && e.label.text == "Another owner" && e.refs == 1);
}

void* foreignSetter(void* p) {
    nativeText(*static_cast<Entry*>(p), "Native update on a different thread", true);
    return nullptr;
}
void* foreignClick(void* p) {
    click(*static_cast<Entry*>(p));
    return nullptr;
}
void threads() {
    Entry e;
    HomeMenuApi native = api(e);
    HomeShortcutLease lease;
    CHECK(lease.attach(native));
    pthread_t other;
    CHECK(pthread_create(&other, nullptr, &foreignClick, &e) == 0);
    CHECK(pthread_join(other, nullptr) == 0);
    CHECK(!lease.takeClick());
    click(e);
    CHECK(lease.takeClick());
    CHECK(pthread_create(&other, nullptr, &foreignSetter, &e) == 0);
    CHECK(pthread_join(other, nullptr) == 0);
    CHECK(!lease.update("Android Auto"));
    click(e);
    CHECK(!lease.takeClick());
    lease.detach();
    CHECK(e.label.text == "Native update on a different thread" && e.refs == 1);
}

void directNativeUpdate() {
    Entry e;
    HomeMenuApi native = api(e);
    HomeShortcutLease lease;
    CHECK(lease.attach(native));
    // A devirtualized native setter bypasses our hooks. A native label must never launch AA accidentally.
    const std::string name("Native direct update");
    setText(&e, &name, true);
    click(e);
    CHECK(!lease.takeClick() && !lease.update("Android Auto"));
    lease.detach();
    CHECK(e.label.text == name && e.vptr == table + 2 && e.refs == 1);
}

HomeShortcutLease* observedLease = nullptr;
void closeFromObserver() {
    current->observer = nullptr;
    observedLease->detach();
}
void changeFromObserver() {
    current->observer = nullptr;
    nativeText(*current, "Native observer update", true);
}
void reentrantObservers() {
    Entry e;
    HomeMenuApi native = api(e);
    HomeShortcutLease lease;
    observedLease = &lease;
    e.observer = &closeFromObserver;
    CHECK(!lease.attach(native));
    CHECK(!lease.active() && e.refs == 1 && e.vptr == table + 2 && e.label.text == "Apple CarPlay");

    e.observer = &changeFromObserver;
    CHECK(lease.attach(native));
    CHECK(e.label.text == "Android Auto");
    lease.detach();
    CHECK(e.label.text == "Native observer update" && e.refs == 1);

    CHECK(lease.attach(native));
    e.observer = &closeFromObserver;
    lease.detach();
    CHECK(!lease.active() && e.refs == 1 && e.vptr == table + 2);
    observedLease = nullptr;
}

void projectionActions() {
    const ServiceState states[] = {ServiceState("stopped", 0, 0),      ServiceState("starting", -1, 0),
                                   ServiceState("connecting", 123, 0), ServiceState("connected", 123, 0),
                                   ServiceState("connected", 123, 1),  ServiceState("error", 123, 0)};
    const ProjectionEntryAction wanted[] = {kEntryLaunch, kEntryWait, kEntryWait, kEntryShow, kEntryShow, kEntryWait};
    for (unsigned i = 0; i < sizeof(states) / sizeof(states[0]); ++i) {
        CHECK(projectionEntryAction(states[i], false, false, false) == wanted[i]);
        for (unsigned block = 1; block < 8; ++block) {
            CHECK(projectionEntryAction(states[i], block & 1, block & 2, block & 4) == kEntryBlocked);
        }
    }
}

Entry* ownedPublished = nullptr;
int providerRefs = 0;
bool refuseAdd = false, refuseRemove = false, missingAfterAdd = false;
OwnedHomeSlot* reentrantOwned = nullptr;
void* ownProvider() {
    ++providerRefs;
    return &providerRefs;
}
void ownReleaseProvider(void*) {
    --providerRefs;
}
void* ownCreate() {
    return current;
}
void* ownFind(void*, unsigned wanted) {
    if (ownedPublished && ownedPublished->focus == wanted) {
        ++ownedPublished->refs;
        return ownedPublished;
    }
    return nullptr;
}
bool ownAdd(void*, void* entry) {
    if (!missingAfterAdd) {
        ownedPublished = static_cast<Entry*>(entry);
        ++ownedPublished->refs;
    }
    if (reentrantOwned) {
        reentrantOwned->deactivate();
    }
    return !refuseAdd;
}
bool ownRemove(void*, void*) {
    if (refuseRemove) {
        return false;
    }
    --ownedPublished->refs;
    ownedPublished = nullptr;
    return true;
}
OwnedHomeApi ownedApi(Entry& e) {
    e.focus = 0x7ff1;
    OwnedHomeApi result = {api(e), ownProvider, ownReleaseProvider, ownCreate, ownFind, ownAdd, ownRemove};
    result.menu.expectedFocus = e.focus;
    ownedPublished = nullptr;
    refuseAdd = refuseRemove = missingAfterAdd = false;
    return result;
}
void ownedLifecycle() {
    {
        Entry e;
        OwnedHomeApi native = ownedApi(e);
        OwnedHomeSlot slot;
        CHECK(slot.activate(native) && slot.active() && ownedPublished == &e && e.refs == 3);
        CHECK(providerRefs == 1 && e.label.text == "Android Auto");
        click(e);
        CHECK(slot.takeClick() && !slot.takeClick());
        CHECK(slot.deactivate() && !slot.active() && ownedPublished == nullptr && e.refs == 0);
        CHECK(e.vptr == table + 2 && providerRefs == 0);
    }
    {
        Entry e;
        OwnedHomeApi native = ownedApi(e);
        OwnedHomeSlot slot;
        CHECK(slot.activate(native));
        refuseRemove = true;
        CHECK(!slot.deactivate() && slot.active() && e.refs == 3 && providerRefs == 1);
        refuseRemove = false;
        CHECK(slot.deactivate() && e.refs == 0 && providerRefs == 0);
    }
    {
        Entry e;
        OwnedHomeApi native = ownedApi(e);
        OwnedHomeSlot slot;
        refuseAdd = true;
        CHECK(!slot.activate(native) && !slot.active() && !ownedPublished && e.refs == 0 && providerRefs == 0);
    }
    {
        Entry e;
        OwnedHomeApi native = ownedApi(e);
        OwnedHomeSlot slot;
        missingAfterAdd = true;
        CHECK(!slot.activate(native) && !slot.active() && e.refs == 0 && providerRefs == 0);
    }
    {
        Entry e, foreign;
        OwnedHomeApi native = ownedApi(e);
        OwnedHomeSlot slot;
        foreign.focus = 0x7ff1;
        ownedPublished = &foreign;
        CHECK(!slot.activate(native) && foreign.refs == 1 && e.refs == 1 && providerRefs == 0);
        ownedPublished = nullptr;
    }
    {
        Entry e, foreign;
        OwnedHomeApi native = ownedApi(e);
        OwnedHomeSlot slot;
        CHECK(slot.activate(native));
        foreign.focus = 0x7ff1;
        --e.refs;
        ownedPublished = &foreign;
        CHECK(slot.deactivate() && foreign.refs == 1 && ownedPublished == &foreign && e.refs == 0 && providerRefs == 0);
        ownedPublished = nullptr;
    }
    {
        Entry e;
        OwnedHomeApi native = ownedApi(e);
        OwnedHomeSlot slot;
        reentrantOwned = &slot;
        CHECK(!slot.activate(native) && !slot.active() && !ownedPublished && e.refs == 0 && providerRefs == 0);
        reentrantOwned = nullptr;
    }
}
}  // namespace

int main() {
    lifecycle();
    preserveNativeLabels();
    refusals();
    threads();
    directNativeUpdate();
    reentrantObservers();
    projectionActions();
    CHECK(copies == destroys);
    CHECK(finds >= releases && releases > 0);
    ownedLifecycle();
    CHECK(copies == destroys);
    if (!failures) {
        puts("PASS home shortcut: guarded lease, native labels, queued clicks, restoration, threads and entry actions");
    }
    return failures ? 1 : 0;
}
