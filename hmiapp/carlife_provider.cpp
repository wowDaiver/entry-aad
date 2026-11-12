// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// The worker owns only FB 24.71, refuses an occupied slot, and hides/unregisters it before disconnecting.
#include "carlife_provider.hpp"

#include <dlfcn.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

namespace evo {
namespace app {
namespace {
template <typename T>
bool resolve(void* library, const char* name, T& function) {
    static_assert(sizeof(T) == sizeof(void*), "function pointer size");
    void* address = dlsym(library, name);
    memcpy(&function, &address, sizeof(address));
    return address != nullptr;
}
}  // namespace

bool carLifeSessionConnected(const char* state, const char* stop) {
    if (access(stop, F_OK) == 0) {
        return false;
    }
    FILE* file = fopen(state, "r");
    if (!file) {
        return false;
    }
    char name[32], extra;
    int pid = 0, overlay = 0;
    const int fields = fscanf(file, "%31s %d %d %c", name, &pid, &overlay, &extra);
    fclose(file);
    return fields == 3 && !strcmp(name, "connected") && pid > 1 && (overlay == 0 || overlay == 1) &&
           (kill(pid, 0) == 0 || errno == EPERM);
}

CarLifeProvider::CarLifeProvider(VmostClient& client)
    : client_(client),
      library_(nullptr),
      attempted_(false),
      registered_(false),
      errors_(0),
      protocol_(&send, this),
      register_(nullptr),
      deregister_(nullptr),
      isRegistered_(nullptr) {}

bool CarLifeProvider::send(void* user, uint16_t address, uint16_t function, uint32_t op, const uint8_t* data,
                           uint16_t size) {
    CarLifeProvider& self = *static_cast<CarLifeProvider*>(user);
    VmostMsgOut message = {};
    message.addr = address;
    message.fblock = 0x24;
    message.inst = 0x71;
    message.fkt = function;
    message.op = op;
    message.len = size;
    message.data = data;
    const int result = self.client_.send(&message);
    if (function == 0xcf1 || self.errors_++ < 12) {
        printf("[CarLifeShortcut] TX to=%04x function=%03x op=%x len=%u result=%d%s\n", address, function,
               static_cast<unsigned>(op), size, result,
               function == 0xcf1 ? (*data == 0 ? " SHOWN" : " HIDDEN") : " unsupported subscription");
    }
    return result == 0;
}

void CarLifeProvider::poll(bool enabled, bool connected) {
    if (!enabled) {
        close();
        attempted_ = false;
        return;
    }
    if (!attempted_) {
        attempted_ = true;
        // Resolve against the same library as the existing NAV client; no second vmostConnect call.
        Dl_info info = {};
        if (!dladdr(reinterpret_cast<void*>(client_.connect), &info) || !info.dli_fname) {
            return;
        }
        library_ = dlopen(info.dli_fname, RTLD_NOW | RTLD_LOCAL);
        if (!library_ || !resolve(library_, "vmostFblockRegister", register_) ||
            !resolve(library_, "vmostFblockDeregister", deregister_) ||
            !resolve(library_, "vmostIsFblockRegistered", isRegistered_)) {
            printf("[CarLifeShortcut] FAIL: provider API unavailable; NAV retained\n");
            close();
            return;
        }
        uint8_t occupied = 1;
        const int check = isRegistered_(0x24, 0x71, &occupied);
        if (check != 0 || occupied) {
            printf("[CarLifeShortcut] REFUSED: FB 24.71 occupied or check failed (%d/%u); NAV retained\n", check,
                   occupied);
            close();
            return;
        }
        const int result = register_(0x24, 0x71);
        registered_ = result == 0;
        printf("[CarLifeShortcut] provider FB 24.71 registration=%d; awaiting HMI subscription\n", result);
        if (!registered_) {
            close();
            return;
        }
        protocol_ = CarLifeProtocol(&send, this);
    }
    if (registered_) {
        protocol_.visibility(connected);
        if (!protocol_.healthy()) {
            printf("[CarLifeShortcut] FAIL: send refused; hiding and unregistering our provider\n");
            close();
        }
    }
}

bool CarLifeProvider::feed(const VmostMsgView& view) {
    if (!registered_) {
        return false;
    }
    const bool pressed = protocol_.feed(view);
    if (pressed) {
        printf("[CarLifeShortcut] PRESS source=%s -> guarded HMI recall\n", view.data[0] == 0 ? "home" : "media");
    }
    return pressed;
}

void CarLifeProvider::close() {
    if (registered_) {
        protocol_.close();
        const int result = deregister_(0x24, 0x71);
        printf("[CarLifeShortcut] our provider deregistration=%d\n", result);
        registered_ = false;
    }
    if (library_) {
        dlclose(library_);
        library_ = nullptr;
    }
}

}  // namespace app
}  // namespace evo
