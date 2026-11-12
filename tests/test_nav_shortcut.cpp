// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Pure edge/policy tests plus the actual HMI-parent/worker handshake and lifecycle with a fake vMOST library on ARM.
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cstring>

#include "../hmiapp/nav_key.hpp"
#include "../hmiapp/nav_shortcut.hpp"
#include "../hmiapp/projection_entry.hpp"

namespace {
int g_failures = 0, g_ready = 0;
#define CHECK(x)                                        \
    do {                                                \
        if (!(x)) {                                     \
            printf("FAIL line %d: %s\n", __LINE__, #x); \
            ++g_failures;                               \
        }                                               \
    } while (0)

void edges() {
    evo::app::NavKeyEdges decoder;
    uint8_t keys[8] = {0, 0, 0, 0, 0, 1, 0, 7};
    evo::VmostMsgView msg = {0, 0xe5, 3, 0xc47, 0xc, 7, keys};
    CHECK(!decoder.feed(msg));  // Get reply when NAV was already held: do not open AA
    keys[5] = 3;
    CHECK(!decoder.feed(msg));
    keys[5] = 0;
    CHECK(!decoder.feed(msg));
    keys[5] = 4;
    CHECK(!decoder.feed(msg));  // finger resting on button
    keys[5] = 1;
    CHECK(decoder.feed(msg));
    msg.fkt = 0xc4f;
    msg.len = 8;
    CHECK(!decoder.feed(msg));  // duplicate from second status property
    keys[5] = 7;
    CHECK(!decoder.feed(msg));
    keys[5] = 1;
    CHECK(!decoder.feed(msg));
    keys[5] = 0;
    CHECK(!decoder.feed(msg));
    keys[6] = 1;
    CHECK(!decoder.feed(msg));  // MAP never recalls AA
    keys[5] = 1;
    msg.inst = 5;
    CHECK(!decoder.feed(msg));
    msg.inst = 3;
    msg.len = 6;
    CHECK(!decoder.feed(msg));
    msg.len = 7;
    msg.op = 1;
    CHECK(!decoder.feed(msg));
    msg.op = 0xc;
    CHECK(decoder.feed(msg));
}

void policy() {
    using namespace evo::app;
    const ServiceState states[] = {ServiceState("idle", 0, 0), ServiceState("connecting", 12, 0),
                                   ServiceState("connected", -1, 0), ServiceState("connected", 12, 0),
                                   ServiceState("connected", 12, 1)};
    for (unsigned i = 0; i < sizeof(states) / sizeof(states[0]); ++i) {
        CHECK(navRecallAllowed(states[i], false, false, false) == (i == 3));
        for (unsigned block = 1; block < 8; ++block) {
            CHECK(!navRecallAllowed(states[i], block & 1, block & 2, block & 4));
        }
    }
}

#if defined(__linux__)
void lifecycle(const char* worker) {
    char directory[] = "/tmp/nav-settingsXXXXXX";
    CHECK(mkdtemp(directory));
    evo::app::NavShortcutConfig config;
    config.carlifeFile = std::string(directory) + "/carlife-shortcut";
    config.stateFile = std::string(directory) + "/state";
    config.stopFile = std::string(directory) + "/stop";
    config.logFile = std::string(directory) + "/reader.log";
    config.maintenanceFile = std::string(directory) + "/maintenance";
    FILE* maintenance = fopen(config.maintenanceFile.c_str(), "w");
    CHECK(maintenance);
    if (maintenance) {
        fclose(maintenance);
    }
    // Only a socket node is needed for VmostClient's availability check; the fake library uses its own socket.
    int marker = socket(AF_UNIX, SOCK_DGRAM, 0);
    sockaddr_un address = {};
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, "/tmp/vmost_sockstream");
    unlink(address.sun_path);
    CHECK(bind(marker, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0);
    evo::app::NavShortcut nav(config);
    const int initial = g_ready;
    CHECK(!nav.poll(true, worker, 10));
    for (unsigned i = 0; i < 150 && g_ready == initial; ++i) {
        usleep(10000);
        CHECK(!nav.poll(true, worker, 10));
    }
    CHECK(g_ready == initial + 1);
    CHECK(access(config.logFile.c_str(), F_OK) == 0);
    if (g_ready != initial + 1) {
        FILE* log = fopen(config.logFile.c_str(), "r");
        char line[512];
        while (log && fgets(line, sizeof(line), log)) {
            fputs(line, stdout);
        }
        if (log) {
            fclose(log);
        }
    }
    int sender = socket(AF_UNIX, SOCK_DGRAM, 0);
    strcpy(address.sun_path, "/tmp/nav-test-feed");
    const uint8_t release[7] = {};
    const uint8_t press[7] = {0, 0, 0, 0, 0, 1, 0};
    CHECK(sendto(sender, release, 7, 0, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 7);
    CHECK(sendto(sender, press, 7, 0, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 7);
    bool fired = false;
    for (unsigned i = 0; i < 100 && !fired; ++i) {
        usleep(10000);
        fired = nav.poll(true, worker, 11);
    }
    CHECK(fired);
    CHECK(!nav.poll(true, worker, 11));
    CHECK(!nav.poll(false, worker, 12));
    for (unsigned i = 0; i < 100; ++i) {
        usleep(10000);
        CHECK(!nav.poll(false, worker, 12));
    }
    CHECK(g_ready == initial + 1);
    // An absent helper is refused once; no endless spawn loop and no generated clicks.
    CHECK(!nav.poll(true, "/not-a-helper", 13));
    CHECK(!nav.poll(true, worker, 14));
    CHECK(g_ready == initial + 1);
    nav.close();
    close(sender);
    close(marker);
    unlink("/tmp/vmost_sockstream");
    unlink(config.logFile.c_str());
    unlink(config.maintenanceFile.c_str());
    rmdir(directory);
}
#endif
}  // namespace

namespace evo {
namespace app {
void alog(const char* fmt, ...) {
    if (strstr(fmt, "READY: reader registered")) {
        ++g_ready;
    }
    va_list args;
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);
    putchar('\n');
}
}  // namespace app
}  // namespace evo

int main(int argc, char** argv) {
    edges();
    policy();
#if defined(__linux__)
    if (argc == 2) {
        lifecycle(argv[1]);
    }
#else
    (void)argc;
    (void)argv;
#endif
    printf("%s: NAV edges, connected-session policy and reader lifecycle\n", g_failures ? "FAIL" : "PASS");
    return g_failures ? 1 : 0;
}
