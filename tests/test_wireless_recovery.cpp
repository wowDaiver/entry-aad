// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Actual wireless loop and WPP bytes; only the Alps hardware boundary is fake.
#include <assert.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cstdio>
#include <vector>

#include "alps_spp.hpp"
#include "wireless_loop.hpp"
#include "wireless_retry.hpp"

static int linkFd = -1;
static std::atomic<bool> linkUp(true), borrowed(false);
namespace evo {
AlpsSppLink::AlpsSppLink() : p_(nullptr) {}
AlpsSppLink::~AlpsSppLink() {}
bool AlpsSppLink::running() {
    return true;
}
bool AlpsSppLink::linkUp() {
    return ::linkUp;
}
int AlpsSppLink::waitLink(int) {
    if (!borrowed.exchange(true) && ::linkUp) {
        return linkFd;
    }
    usleep(10000);
    return -1;
}
void AlpsSppLink::closeLink() {
    ::linkUp = false;
}
}  // namespace evo

struct Host : evo::WirelessHost {
    evo::AlpsSppLink bt;
    aa::ApInfo ap;
    std::atomic<bool> stop, busy, accepted;
    std::atomic<unsigned> generation, requests;
    Host() : stop(false), busy(false), accepted(false), generation(0), requests(0) { ap.ip = "172.16.222.49"; }
    bool stopRequested() override { return stop; }
    bool projectionBusy() override { return busy; }
    unsigned recoveryGeneration() override { return generation; }
    bool retryWirelessStart(aa::WirelessSetup& setup) override {
        if (busy) {
            return true;
        }
        ++requests;
        return setup.requestStart();
    }
    void sppLinkOpened() override {}
    void handshakeEnded(bool spoke, bool ok) override { accepted = spoke && ok; }
    static void* run(void* p) {
        Host& h = *static_cast<Host*>(p);
        evo::runWirelessLoop(h.bt, h.ap, 50000, h);
        return nullptr;
    }
};

static std::vector<uint8_t> message(int fd, unsigned expectedId) {
    uint8_t header[4];
    size_t n = 0;
    while (n < 4) {
        pollfd p = {fd, POLLIN, 0};
        assert(poll(&p, 1, 4000) == 1);
        const ssize_t got = read(fd, header + n, 4 - n);
        assert(got > 0);
        n += got;
    }
    assert(header[2] == 0 && header[3] == expectedId);
    std::vector<uint8_t> body((header[0] << 8) | header[1]);
    n = 0;
    while (n < body.size()) {
        const ssize_t got = read(fd, &body[n], body.size() - n);
        assert(got > 0);
        n += got;
    }
    return body;
}

int main() {
    signal(SIGPIPE, SIG_IGN);
    alarm(25);
    evo::WirelessRetry r(0);
    assert(!r.turn(0, 0, false) && !r.turn(60000, 0, false));
    assert(!r.turn(60001, 1, false) && !r.turn(62000, 1, false));
    assert(r.turn(62001, 1, false));
    assert(!r.turn(77000, 1, false) && r.turn(77001, 1, false));
    assert(r.turn(92001, 1, false) && !r.turn(999999, 1, false));
    assert(!r.turn(1000000, 2, false) && !r.turn(1002000, 2, true));
    assert(!r.turn(2000000, 2, false));  // active connection cancelled the old retry budget
    assert(!r.turn(2000001, 3, false) && r.turn(2002001, 3, false));
    puts("PASS recovery timing: no idle retries, 2/15/15 s, three attempts, busy cancels, next end rearms");

    int pair[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    linkFd = pair[0];
    Host host;
    pthread_t thread;
    assert(pthread_create(&thread, nullptr, Host::run, &host) == 0);
    const std::vector<uint8_t> initial = message(pair[1], 1);
    const uint8_t joined[] = {0, 2, 0, 6, 8, 0};
    assert(write(pair[1], joined, sizeof(joined)) == sizeof(joined));
    for (unsigned i = 0; i < 100 && !host.accepted; ++i) {
        usleep(10000);
    }
    assert(host.accepted && host.requests == 0);
    host.generation = 1;  // unexpected TCP end while this WPP link stayed alive
    assert(message(pair[1], 1) == initial && host.requests == 1);
    host.busy = true;
    usleep(1200000);
    assert(host.requests == 1);
    host.busy = false;
    host.generation = 2;
    assert(message(pair[1], 1) == initial && host.requests == 2);
    host.stop = true;
    pthread_join(thread, nullptr);
    close(pair[0]);
    close(pair[1]);
    puts("PASS actual WPP loop requests a fresh TCP connection after each transport failure, preserving link");

    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    aa::ApInfo ap;
    aa::WirelessSetup setup(pair[0], ap, 50000);
    assert(!setup.requestStart());  // an unknown/MyBMW link must get no start request
    const uint8_t pingHead[] = {0, 0};
    const uint8_t pingTail[] = {0, 8};
    assert(write(pair[1], joined, sizeof(joined)) == sizeof(joined));
    assert(setup.serve(10));  // identify this link as WPP
    assert(write(pair[1], pingHead, sizeof(pingHead)) == sizeof(pingHead));
    assert(setup.serve(10));  // buffer a partial WPP message
    assert(setup.requestStart());
    message(pair[1], 1);
    assert(write(pair[1], pingTail, sizeof(pingTail)) == sizeof(pingTail));
    assert(setup.serve(10));
    assert(message(pair[1], 9).empty());  // partial message survived requestStart()
    close(pair[0]);
    close(pair[1]);
    puts("PASS retry preserves partial WPP input and refuses unidentified links");
}
