// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Real session sockets: fragmented reads, short outages, receive silence, TX backpressure and reuse.
#include <assert.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cstdio>
#include <vector>

#include "aa_session.hpp"

struct Ended {
    aa::AASession* session;
    std::atomic<unsigned> count;
    std::atomic<bool> reconnect;
    explicit Ended(aa::AASession& s) : session(&s), count(0), reconnect(false) {}
    static void callback(void* user) {
        Ended& e = *static_cast<Ended*>(user);
        e.reconnect = e.session->reconnectRequested();
        ++e.count;
    }
};

static void readExactly(int fd, const uint8_t* expected, size_t size) {
    std::vector<uint8_t> data(size);
    size_t n = 0;
    while (n < size) {
        pollfd p = {fd, POLLIN, 0};
        assert(poll(&p, 1, 2000) == 1);
        const ssize_t got = read(fd, &data[n], size - n);
        assert(got > 0);
        n += got;
    }
    for (size_t i = 0; i < size; ++i) {
        assert(data[i] == expected[i]);
    }
}

static void version(int fd) {
    const uint8_t request[] = {0, 3, 0, 8, 0, 1, 0, 1, 0, 6, 0, 0};
    readExactly(fd, request, sizeof(request));
}

static void writeBytes(int fd, const uint8_t* data, size_t size) {
    assert(write(fd, data, size) == static_cast<ssize_t>(size));
}

static void awaitEnd(aa::AASession& s, Ended& ended, uint64_t since) {
    while (aa::locationClockMs() - since < 7000 && ended.count == 0) {
        s.postVideoFocus(true);  // wake pipe traffic cannot hide silence
        usleep(10000);
    }
    assert(ended.count == 1 && !s.isActive() && ended.reconnect);
    const uint64_t elapsed = aa::locationClockMs() - since;
    assert(elapsed >= 4900 && elapsed < 6500);
}

static void fragmentedAndReconnect() {
    aa::AASession s;
    Ended ended(s);
    s.setDisconnectCallback(Ended::callback, &ended);
    int pair[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0 && s.start(pair[0]));
    version(pair[1]);
    // Two separate 3 s gaps inside a single frame; total >5 s, no individual silence >=5 s.
    const uint8_t ping[] = {0, 3, 0, 4, 0, 0x0b, 8, 42};
    writeBytes(pair[1], ping, 2);
    usleep(3000000);
    writeBytes(pair[1], ping + 2, 5);
    usleep(3000000);
    writeBytes(pair[1], ping + 7, 1);
    const uint8_t pong[] = {0, 3, 0, 4, 0, 0x0c, 8, 42};
    readExactly(pair[1], pong, sizeof(pong));
    assert(s.isActive() && ended.count == 0);
    close(pair[1]);
    for (unsigned i = 0; i < 200 && ended.count == 0; ++i) {
        usleep(10000);
    }
    assert(ended.count == 1 && ended.reconnect);
    // The exact same AASession joins the old thread, clears partial state and accepts a new stream.
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0 && s.start(pair[0]));
    version(pair[1]);
    writeBytes(pair[1], ping, sizeof(ping));
    readExactly(pair[1], pong, sizeof(pong));
    s.stop();
    assert(ended.count == 1);  // explicit stop must never request recovery
    close(pair[1]);
    puts("PASS partial header/payload, two short outages, same-session reconnect, stop callback suppression");
}

static void partialTimeout(const std::vector<uint8_t>& fragment) {
    int pair[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    aa::AASession s;
    Ended ended(s);
    s.setDisconnectCallback(Ended::callback, &ended);
    assert(s.start(pair[0]));
    version(pair[1]);
    writeBytes(pair[1], &fragment[0], fragment.size());
    awaitEnd(s, ended, aa::locationClockMs());
    s.stop();
    close(pair[1]);
}

static void blockedWrite(bool cancel) {
    int pair[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    int small = 1024;
    assert(setsockopt(pair[0], SOL_SOCKET, SO_SNDBUF, &small, sizeof(small)) == 0);
    assert(fcntl(pair[0], F_SETFL, O_NONBLOCK) == 0);
    // Fill the outbound stream before the VersionRequest. The phone stays open but never drains it.
    std::vector<uint8_t> bytes(1024, 0xa5);
    while (send(pair[0], &bytes[0], bytes.size(), MSG_DONTWAIT) > 0) {
    }
    aa::AASession s;
    Ended ended(s);
    s.setDisconnectCallback(Ended::callback, &ended);
    const uint64_t since = aa::locationClockMs();
    assert(s.start(pair[0]));
    if (cancel) {
        usleep(100000);
        const uint64_t stop = aa::locationClockMs();
        s.stop();
        assert(aa::locationClockMs() - stop < 500 && ended.count == 0);
    } else {
        awaitEnd(s, ended, since);
        s.stop();
    }
    close(pair[1]);
}

static void normalByeBye() {
    int pair[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    aa::AASession s;
    Ended ended(s);
    s.setDisconnectCallback(Ended::callback, &ended);
    assert(s.start(pair[0]));
    version(pair[1]);
    const uint8_t bye[] = {0, 3, 0, 2, 0, 0x0f};
    writeBytes(pair[1], bye, sizeof(bye));
    for (unsigned i = 0; i < 200 && ended.count == 0; ++i) {
        usleep(10000);
    }
    assert(ended.count == 1 && !ended.reconnect);
    s.stop();
    close(pair[1]);
    puts("PASS explicit phone ByeBye does not arm recovery");
}

static void failedPingReply() {
    int pair[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    aa::AASession s;
    Ended ended(s);
    s.setDisconnectCallback(Ended::callback, &ended);
    assert(s.start(pair[0]));
    version(pair[1]);
    assert(shutdown(pair[0], SHUT_WR) == 0);  // cut only the HU's write direction; receiving still works
    const uint8_t ping[] = {0, 3, 0, 4, 0, 0x0b, 8, 42};
    writeBytes(pair[1], ping, sizeof(ping));
    for (unsigned i = 0; i < 50 && ended.count == 0; ++i) {
        usleep(10000);
    }
    assert(ended.count == 1 && ended.reconnect && !s.isActive());
    s.stop();
    close(pair[1]);
    puts("PASS failed write from void ping handler immediately terminates stream and notifies once");
}

int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);
    signal(SIGPIPE, SIG_IGN);
    alarm(60);
    fragmentedAndReconnect();
    normalByeBye();
    failedPingReply();
    partialTimeout({0});                    // incomplete base header
    partialTimeout({0, 1, 0, 4, 0});        // incomplete extended header
    partialTimeout({0, 3, 0, 4, 0, 0x0b});  // incomplete payload
    puts("PASS timeout in base header, extended header and payload despite car wakeups");
    blockedWrite(false);
    blockedWrite(true);
    puts("PASS bounded TX backpressure, one ended callback, prompt stop during blocked TX");
}
