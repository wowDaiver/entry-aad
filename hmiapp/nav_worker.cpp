// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Isolated vMOST reader. Never connect libvmostclient inside HmiMain3D: its client state is process-global.
#include <dlfcn.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <unistd.h>

#include "../platform/service_contract.hpp"
#include "carlife_provider.hpp"
#include "nav_key.hpp"

namespace {
evo::app::NavKeyEdges g_edges;
unsigned g_events = 0;
bool g_peer = true;
volatile sig_atomic_t g_stop = 0;
evo::app::CarLifeProvider* g_carlife = nullptr;

void stop(int) {
    g_stop = 1;
}

bool notify(const char* message, size_t size) {
    return send(0, message, size, MSG_DONTWAIT | MSG_NOSIGNAL) == static_cast<ssize_t>(size);
}
void message(void* raw, void*) {
    evo::VmostMsgView view;
    if (!evo::parseVmostMsg(raw, view)) {
        return;
    }
    if (g_carlife && g_carlife->feed(view)) {
        g_peer = notify("HOME", 4);
    }
    if (g_edges.feed(view)) {
        g_peer = notify("NAV", 3);
        if (++g_events <= 200) {
            printf("[NavShortcut] NAV edge %u: %s\n", g_events, g_peer ? "sent to HMI" : "peer unavailable");
        }
    }
}
}  // namespace

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IOLBF, 0);
    if (argc != 2) {
        return 2;
    }
    char* end = nullptr;
    const long parent = strtol(argv[1], &end, 10);
    if (!end || *end || parent <= 1 || getppid() != parent || prctl(PR_SET_PDEATHSIG, SIGTERM) != 0 ||
        getppid() != parent) {
        return 2;
    }
    struct sigaction action = {};
    action.sa_handler = &stop;
    sigemptyset(&action.sa_mask);
    sigaction(SIGTERM, &action, nullptr);
    sigaction(SIGINT, &action, nullptr);
    action.sa_handler = SIG_DFL;
    sigaction(SIGALRM, &action, nullptr);
    evo::VmostClient client;
    if (client.load() != evo::VmostClient::kLoaded) {
        printf("[NavShortcut] FAIL: vMOST library/socket unavailable: %s\n", client.error().c_str());
        return 3;
    }
    Dl_info library = {};
    if (dladdr(reinterpret_cast<void*>(client.connect), &library)) {
        printf("[NavShortcut] vMOST API loaded from %s\n", library.dli_fname ? library.dli_fname : "?");
    }
    if (client.connect(&message, nullptr, 0) != 0) {
        printf("[NavShortcut] FAIL: vMOST connect refused\n");
        return 3;
    }
    const bool registered = client.shadowRegister(0xe5, 3) == 0;
    int fd = -1;
    bool ready = registered && client.fileDescriptorGet(&fd) == 0 && fd >= 0;
    const uint16_t functions[] = {0xc47, 0xc4f};
    if (ready) {
        for (unsigned i = 0; i < 2; ++i) {
            evo::VmostMsgOut request;
            evo::buildVmostGet(request, 0xe5, 3, functions[i], nullptr);
            ready = client.send(&request) == 0 && ready;
        }
    }
    int result = 3;
    evo::app::CarLifeProvider carlife(client);
    g_carlife = &carlife;
    if (ready && notify("READY", 5)) {
        printf("[NavShortcut] READY: shadow E5.03, read-only Get C47/C4F; native BMW input unchanged\n");
        while (!g_stop && getppid() == parent && g_peer) {
            const bool home = access(evo::contract::kCarLifeShortcut, F_OK) == 0;
            // Provider requests are synchronous. A stalled daemon must only end this worker, never stall HMI.
            alarm(2);
            carlife.poll(home, home && evo::app::carLifeSessionConnected(evo::contract::kStateFile,
                                                                         evo::contract::kServiceStop));
            alarm(0);
            pollfd item = {fd, POLLIN, 0};
            const int rc = poll(&item, 1, 100);
            if ((rc < 0 && errno != EINTR) || (item.revents & (POLLERR | POLLHUP | POLLNVAL))) {
                break;
            }
            if (rc > 0 && (item.revents & POLLIN)) {
                alarm(home ? 2 : 0);
                const int processed = client.processMessages();
                alarm(0);
                if (processed != 0) {
                    break;
                }
            }
        }
        result = 4;
    } else {
        printf("[NavShortcut] FAIL: registration/filter/descriptor refused\n");
    }
    alarm(2);
    carlife.close();
    alarm(0);
    g_carlife = nullptr;
    if (registered) {
        client.shadowDeregister(0xe5, 3);
    }
    client.disconnect();
    return result;
}
