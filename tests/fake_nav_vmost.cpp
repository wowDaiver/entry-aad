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
evo::VmostCallback g_callback;
void* g_user;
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
int vmostMostMsgSend(void* raw) {
    const evo::VmostMsgOut& msg = *static_cast<const evo::VmostMsgOut*>(raw);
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
    uint8_t bytes[8];
    const ssize_t n = recv(g_fd, bytes, sizeof(bytes), 0);
    if (n < 0) {
        return -1;
    }
    evo::VmostMsgOut msg = {};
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
    close(g_fd);
    unlink("/tmp/nav-test-feed");
    return 0;
}
}
