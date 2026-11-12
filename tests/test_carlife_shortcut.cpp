// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Native shortcut wire protocol and real worker lifecycle with a fake MOST provider; never opens AA in tests.
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cstring>
#include <string>
#include <vector>

#include "../hmiapp/carlife_protocol.hpp"
#include "../hmiapp/carlife_provider.hpp"
#include "../hmiapp/nav_shortcut.hpp"

namespace {
int failures = 0, ready = 0, ended = 0;
#define CHECK(x)                                        \
    do {                                                \
        if (!(x)) {                                     \
            printf("FAIL line %d: %s\n", __LINE__, #x); \
            ++failures;                                 \
        }                                               \
    } while (0)
struct Reply {
    uint16_t address, function;
    uint32_t op;
    std::vector<uint8_t> data;
};
std::vector<Reply> replies;
bool sendOk = true;
bool send(void*, uint16_t address, uint16_t function, uint32_t op, const uint8_t* data, uint16_t size) {
    Reply reply = {address, function, op, std::vector<uint8_t>(data, data + size)};
    replies.push_back(reply);
    return sendOk;
}
void protocol() {
    evo::app::CarLifeProtocol p(&send, nullptr);
    uint8_t subscription[] = {1, 0x20, 0x22, 0x0c, 0xf1};
    uint8_t press = 0;
    evo::VmostMsgView m = {0x2022, 0x24, 0x71, 0x001, 0, 5, subscription};
    p.visibility(true);
    CHECK(replies.empty());  // no guessed or broadcast controller address
    m.len = 4;
    CHECK(!p.feed(m) && replies.empty());
    m.len = 5;
    m.inst = 0x70;
    CHECK(!p.feed(m) && replies.empty());
    m.inst = 0x71;
    subscription[1] = subscription[2] = 0xff;
    CHECK(!p.feed(m) && replies.empty());
    subscription[1] = 0x20;
    subscription[2] = 0x22;
    CHECK(!p.feed(m) && replies.size() == 1);
    CHECK(replies.back().address == 0x2022 && replies.back().function == 0xcf1 && replies.back().op == 0xc &&
          replies.back().data.size() == 1 && replies.back().data[0] == 0);
    p.visibility(true);
    CHECK(replies.size() == 1);  // no unsolicited refresh flood
    subscription[4] = 0xf0;
    CHECK(!p.feed(m) && replies.size() == 2);
    CHECK(replies.back().function == 1 && replies.back().op == 0xf &&
          replies.back().data == std::vector<uint8_t>({0x20, 0x10, 0x0c, 0xf0}));
    m.fkt = 0xce8;
    m.len = 1;
    m.data = &press;
    CHECK(p.feed(m));
    press = 1;
    CHECK(p.feed(m));  // Media source uses the same guarded recall
    m.op = 0xc;
    CHECK(!p.feed(m));
    m.op = 0;
    m.data = nullptr;
    CHECK(!p.feed(m));
    m.data = &press;
    p.visibility(false);
    CHECK(replies.back().function == 0xcf1 && replies.back().data[0] == 1 && !p.feed(m));
    p.close();
    p.visibility(true);
    CHECK(!p.feed(m));  // no presses after shutdown until a new subscription
    sendOk = false;
    m.fkt = 1;
    m.len = 5;
    m.data = subscription;
    subscription[4] = 0xf1;
    p.feed(m);
    CHECK(!p.healthy());
    m.fkt = 0xce8;
    m.len = 1;
    m.data = &press;
    CHECK(!p.feed(m));
    sendOk = true;
}

void write(const char* path, const std::string& text) {
    FILE* file = fopen(path, "w");
    CHECK(file != nullptr);
    if (file) {
        CHECK(fwrite(text.data(), 1, text.size(), file) == text.size());
        fclose(file);
    }
}
void state() {
    const char *file = "/tmp/carlife-test-state", *stop = "/tmp/carlife-test-stop";
    unlink(stop);
    unlink(file);
    CHECK(!evo::app::carLifeSessionConnected(file, stop));
    char connected[80];
    snprintf(connected, sizeof(connected), "connected %ld 0\n", static_cast<long>(getpid()));
    write(file, connected);
    CHECK(evo::app::carLifeSessionConnected(file, stop));
    write(stop, "");
    CHECK(!evo::app::carLifeSessionConnected(file, stop));
    unlink(stop);
    const char* invalid[] = {"connected",     "connected 0 0", "connected -1 0", "connected 2147483647 0",
                             "connected 1 0", "connected 2 3", "connecting 2 0", "connected 2 0 extra"};
    for (unsigned i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        write(file, invalid[i]);
        CHECK(!evo::app::carLifeSessionConnected(file, stop));
    }
    unlink(file);
}

#if defined(__linux__)
std::string events() {
    FILE* file = fopen("/tmp/carlife-test-events", "r");
    std::string text;
    char line[128];
    while (file && fgets(line, sizeof(line), file)) {
        text += line;
    }
    if (file) {
        fclose(file);
    }
    return text;
}
bool waitEvent(const char* event) {
    for (unsigned i = 0; i < 150; ++i) {
        if (events().find(event) != std::string::npos) {
            return true;
        }
        usleep(10000);
    }
    return false;
}
void feed(int fd, const uint8_t* data, size_t size) {
    sockaddr_un address = {};
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, "/tmp/nav-test-feed");
    CHECK(sendto(fd, data, size, 0, reinterpret_cast<sockaddr*>(&address), sizeof(address)) ==
          static_cast<ssize_t>(size));
}
void lifecycle(const char* helper) {
    char directory[] = "/tmp/carlife-settingsXXXXXX";
    CHECK(mkdtemp(directory));
    evo::app::NavShortcutConfig config;
    config.carlifeFile = std::string(directory) + "/carlife-shortcut";
    config.stateFile = std::string(directory) + "/state";
    config.stopFile = std::string(directory) + "/stop";
    config.logFile = std::string(directory) + "/reader.log";
    config.maintenanceFile = std::string(directory) + "/maintenance";
    const char* flag = config.carlifeFile.c_str();
    unlink("/tmp/carlife-test-events");
    unlink("/tmp/carlife-test-occupied");
    unlink("/tmp/carlife-test-hang");
    char connected[80];
    snprintf(connected, sizeof(connected), "connected %ld 0\n", static_cast<long>(getpid()));
    write(config.stateFile.c_str(), connected);
    int marker = socket(AF_UNIX, SOCK_DGRAM, 0);
    sockaddr_un address = {};
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, "/tmp/vmost_sockstream");
    unlink(address.sun_path);
    CHECK(bind(marker, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0);
    evo::app::NavShortcut nav(config);
    nav.poll(true, helper, 10);
    for (unsigned i = 0; i < 150 && !ready; ++i) {
        usleep(10000);
        CHECK(!nav.poll(true, helper, 10));
    }
    CHECK(ready == 1 && events().find("register\n") == std::string::npos);
    CHECK(access(config.logFile.c_str(), F_OK) != 0);  // no worker log without the maintenance file
    // Enabling the configured file takes effect without restarting the worker.
    write(flag, "");
    CHECK(waitEvent("register\n"));
    int sender = socket(AF_UNIX, SOCK_DGRAM, 0);
    const uint8_t subscribe[] = {0xfe, 1, 0, 0, 1, 0x20, 0x22, 0x0c, 0xf1};
    const uint8_t press[] = {0xfe, 0xe8, 0x0c, 0, 0};
    feed(sender, subscribe, sizeof(subscribe));
    CHECK(waitEvent("shown\n"));
    feed(sender, press, sizeof(press));
    bool home = false;
    for (unsigned i = 0; i < 100 && !home; ++i) {
        usleep(10000);
        CHECK(!nav.poll(true, helper, 11));  // HOME must not turn into a physical NAV edge
        home = nav.takeHomePress();
    }
    CHECK(home && !nav.takeHomePress());
    write(config.stateFile.c_str(), "connecting 1 0\n");
    CHECK(waitEvent("hidden\n"));
    feed(sender, press, sizeof(press));
    usleep(100000);
    CHECK(!nav.poll(true, helper, 12) && !nav.takeHomePress());
    write("/tmp/carlife-test-events", "");
    write(config.stateFile.c_str(), connected);
    CHECK(waitEvent("shown\n"));
    write(config.stopFile.c_str(), "");
    CHECK(waitEvent("hidden\n"));
    write("/tmp/carlife-test-events", "");
    unlink(config.stopFile.c_str());
    CHECK(waitEvent("shown\n"));
    unlink(flag);
    CHECK(waitEvent("deregister\n"));
    // Disabling only CarLife leaves the NAV registration and edge decoder alive.
    const uint8_t release[7] = {};
    const uint8_t navPress[7] = {0, 0, 0, 0, 0, 1, 0};
    feed(sender, release, sizeof(release));
    feed(sender, navPress, sizeof(navPress));
    bool physical = false;
    for (unsigned i = 0; i < 100 && !physical; ++i) {
        usleep(10000);
        physical = nav.poll(true, helper, 13);
    }
    CHECK(physical && !nav.takeHomePress());
    // A real provider already using 24.71 must be left alone, including at worker shutdown.
    write("/tmp/carlife-test-events", "");
    write("/tmp/carlife-test-occupied", "");
    write(flag, "");
    CHECK(waitEvent("occupied\n"));
    CHECK(events().find("register\n") == std::string::npos);
    nav.poll(false, helper, 14);
    CHECK(waitEvent("disconnect\n"));
    CHECK(events().find("deregister") == std::string::npos && events().find("INVALID") == std::string::npos);
    for (unsigned i = 0; i < 50; ++i) {
        usleep(10000);
        nav.poll(false, helper, 14);
    }
    unlink("/tmp/carlife-test-events");
    unlink("/tmp/carlife-test-occupied");
    // Own provider shutdown sends hidden before deregister/disconnect on SIGTERM.
    nav.poll(true, helper, 15);
    CHECK(waitEvent("register\n"));
    feed(sender, subscribe, sizeof(subscribe));
    CHECK(waitEvent("shown\n"));
    nav.poll(false, helper, 16);
    CHECK(waitEvent("hidden\nderegister\ndisconnect\n"));
    for (unsigned i = 0; i < 50; ++i) {
        usleep(10000);
        nav.poll(false, helper, 16);
    }
    const int before = ended;
    write("/tmp/carlife-test-hang", "");
    nav.poll(true, helper, 17);
    for (unsigned i = 0; i < 350 && ended == before; ++i) {
        usleep(10000);
        CHECK(!nav.poll(true, helper, 17));
    }
    CHECK(ended == before + 1);  // provider API hang terminates only the worker; HMI parent stays responsive
    const int starts = ready;
    CHECK(!nav.poll(true, helper, 18) && ready == starts);  // no automatic crash loop
    nav.close();
    unlink("/tmp/carlife-test-hang");
    close(sender);
    close(marker);
    unlink(address.sun_path);
    unlink(flag);
    unlink(config.stateFile.c_str());
    unlink(config.logFile.c_str());
    rmdir(directory);
}
#endif
}  // namespace
namespace evo {
namespace app {
void alog(const char* format, ...) {
    if (strstr(format, "READY: reader registered")) {
        ++ready;
    }
    if (strstr(format, "reader ended")) {
        ++ended;
    }
    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
    putchar('\n');
}
}  // namespace app
}  // namespace evo
int main(int argc, char** argv) {
    protocol();
    state();
#if defined(__linux__)
    if (argc == 2) {
        lifecycle(argv[1]);
    }
#else
    (void)argc;
    (void)argv;
#endif
    printf("%s: CarLife protocol, visibility, collision refusal, guarded HOME IPC and cleanup\n",
           failures ? "FAIL" : "PASS");
    return failures ? 1 : 0;
}
