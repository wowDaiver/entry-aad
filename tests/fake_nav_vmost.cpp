// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Test-only vMOST provider for the isolated reader; rejects every write and unrelated subscription.
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>

#include "../platform/vmost_client.hpp"

namespace {
int g_fd = -1;
bool g_owned = false;
evo::VmostCallback g_callback;
void* g_user;
void event(const char* text) {
    FILE* file = fopen("/tmp/carlife-test-events", "a");
    if (file) {
        fprintf(file, "%s\n", text);
        fclose(file);
    }
}
}  // namespace

extern "C" {
int vmostConnect(evo::VmostCallback callback, void* user, int flags) {
    if (flags) {
        return -1;
    }
    g_callback = callback;
    g_user = user;
    g_fd = socket(AF_UNIX, SOCK_DGRAM, 0);
    sockaddr_un address = {};
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, "/tmp/nav-test-feed");
    unlink(address.sun_path);
    const int result = bind(g_fd, reinterpret_cast<sockaddr*>(&address), sizeof(address));
    fprintf(stderr, "fake NAV vMOST: flags=%d fd=%d bind=%d errno=%d\n", flags, g_fd, result, errno);
    return result;
}
int vmostFblockShadowRegister(uint8_t block, uint8_t instance) {
    return block == 0xe5 && instance == 3 ? 0 : -1;
}
int vmostFblockShadowDeregister(uint8_t block, uint8_t instance) {
    return vmostFblockShadowRegister(block, instance);
}
int vmostIsFblockRegistered(uint8_t block, uint8_t instance, uint8_t* occupied) {
    if (block != 0x24 || instance != 0x71 || !occupied) {
        return -1;
    }
    while (access("/tmp/carlife-test-hang", F_OK) == 0) {
        pause();
    }
    *occupied = g_owned || access("/tmp/carlife-test-occupied", F_OK) == 0;
    event(*occupied ? "occupied" : "free");
    return 0;
}
int vmostFblockRegister(uint8_t block, uint8_t instance) {
    if (block != 0x24 || instance != 0x71 || g_owned || access("/tmp/carlife-test-occupied", F_OK) == 0) {
        return -1;
    }
    g_owned = true;
    event("register");
    return 0;
}
int vmostFblockDeregister(uint8_t block, uint8_t instance) {
    if (block != 0x24 || instance != 0x71 || !g_owned) {
        event("INVALID_DEREGISTER");
        return -1;
    }
    g_owned = false;
    event("deregister");
    return 0;
}
int vmostMostMsgSend(void* raw) {
    const evo::VmostMsgOut& msg = *static_cast<const evo::VmostMsgOut*>(raw);
    if (g_owned && msg.addr == 0x2022 && msg.fblock == 0x24 && msg.inst == 0x71 && msg.data) {
        if (msg.fkt == 0xcf1 && msg.op == 0xc && msg.len == 1 && msg.data[0] <= 1) {
            event(msg.data[0] == 0 ? "shown" : "hidden");
            return 0;
        }
        if (msg.fkt == 1 && msg.op == 0xf && msg.len == 4 && msg.data[0] == 0x20 && msg.data[1] == 0x10) {
            event("unsupported");
            return 0;
        }
    }
    return msg.addr == 0xffff && msg.fblock == 0xe5 && msg.inst == 3 && (msg.fkt == 0xc47 || msg.fkt == 0xc4f) &&
                   msg.op == 1 && msg.len == 0
               ? 0
               : -1;
}
int vmostFileDescriptorGet(int* fd) {
    *fd = g_fd;
    return 0;
}
int vmostProcessMessages() {
    uint8_t bytes[32];
    const ssize_t n = recv(g_fd, bytes, sizeof(bytes), 0);
    if (n < 0) {
        return -1;
    }
    evo::VmostMsgOut msg = {};
    if (n >= 5 && bytes[0] == 0xfe) {
        msg.addr = 0x2022;
        msg.fblock = 0x24;
        msg.inst = 0x71;
        msg.fkt = static_cast<uint16_t>(bytes[1] | (bytes[2] << 8));
        msg.op = bytes[3];
        msg.len = n - 4;
        msg.data = bytes + 4;
        g_callback(&msg, g_user);
        return 0;
    }
    msg.fblock = 0xe5;
    msg.inst = 3;
    msg.fkt = 0xc47;
    msg.op = 0xc;
    msg.len = n;
    msg.data = bytes;
    g_callback(&msg, g_user);
    return 0;
}
int vmostDisconnect() {
    event(g_owned ? "INVALID_DISCONNECT_OWNED" : "disconnect");
    close(g_fd);
    unlink("/tmp/nav-test-feed");
    return 0;
}
}
