// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Spawn a separate reader with an inherited private datagram socket; never launch AA from the reader.
#include "nav_shortcut.hpp"

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../platform/service_contract.hpp"
#include "app_log.hpp"
#include "log_profile.hpp"
#include "spawn_attr.hpp"

extern char** environ;

namespace evo {
namespace app {
namespace {
void* reap(void* raw) {
    const pid_t pid = static_cast<pid_t>(reinterpret_cast<intptr_t>(raw));
    while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {
    }
    return nullptr;
}
bool keepReaperResident() {
#if defined(__linux__)
    static void* library = nullptr;
    if (!library) {
        Dl_info self = {};
        if (dladdr(reinterpret_cast<void*>(&reap), &self) && self.dli_fname) {
            library = dlopen(self.dli_fname, RTLD_LAZY | RTLD_LOCAL | RTLD_NODELETE);
        }
    }
    return library != nullptr;
#else
    return false;
#endif
}
}  // namespace

NavShortcutConfig::NavShortcutConfig()
    : carlifeFile(contract::kCarLifeShortcut),
      stateFile(contract::kStateFile),
      stopFile(contract::kServiceStop),
      logFile(contract::kNavShortcutLog),
      maintenanceFile(contract::kMaintenance) {}

NavShortcut::NavShortcut(const NavShortcutConfig& config)
    : config_(config),
      pid_(0),
      socket_(-1),
      attempted_(false),
      ready_(false),
      homePressed_(false),
      started_(0),
      stopped_(0) {}

bool NavShortcut::takeHomePress() {
    const bool pressed = homePressed_;
    homePressed_ = false;
    return pressed;
}

void NavShortcut::stop(long now) {
    if (socket_ >= 0) {
        ::close(socket_);
        socket_ = -1;
    }
    ready_ = false;
    homePressed_ = false;
    if (pid_ > 0 && !stopped_) {
        kill(pid_, SIGTERM);
        stopped_ = now;
        alog("[NavShortcut] reader stopping; native NAV retained");
    }
}

bool NavShortcut::poll(bool enabled, const char* helper, long now) {
    if (pid_ > 0) {
        int status = 0;
        const pid_t done = waitpid(pid_, &status, WNOHANG);
        if (done == pid_ || (done < 0 && errno == ECHILD)) {
            alog("[NavShortcut] reader ended (status %d); disable both shortcuts, then enable one to retry", status);
            pid_ = 0;
            stop(now);
            stopped_ = 0;
        } else if (stopped_ && now - stopped_ >= 2) {
            kill(pid_, SIGKILL);  // only our own helper, never a BMW process
        }
    }
    if (!enabled) {
        stop(now);
        attempted_ = false;
        return false;
    }
    if (!pid_ && !attempted_) {
        attempted_ = true;
        int pair[2];
        int flags = SOCK_DGRAM;
#if defined(__linux__)
        flags |= SOCK_CLOEXEC;
#endif
        if (socketpair(AF_UNIX, flags, 0, pair) != 0) {
            alog("[NavShortcut] socketpair failed: %s", strerror(errno));
            return false;
        }
#if !defined(__linux__)
        fcntl(pair[0], F_SETFD, FD_CLOEXEC);
        fcntl(pair[1], F_SETFD, FD_CLOEXEC);
#endif
        posix_spawnattr_t attributes;
        int rc = initServiceSpawnAttr(&attributes);
        if (rc) {
            ::close(pair[0]);
            ::close(pair[1]);
            return false;
        }
        posix_spawn_file_actions_t actions;
        rc = posix_spawn_file_actions_init(&actions);
        if (!rc) {
            rc = posix_spawn_file_actions_adddup2(&actions, pair[1], 0);
            if (!rc) {
                rc = posix_spawn_file_actions_addopen(
                    &actions, 1, serviceLogPath(config_.maintenanceFile.c_str(), config_.logFile.c_str()),
                    O_WRONLY | O_CREAT | O_TRUNC, 0600);
            }
            if (!rc) {
                rc = posix_spawn_file_actions_adddup2(&actions, 1, 2);
            }
            char parent[24];
            snprintf(parent, sizeof(parent), "%ld", static_cast<long>(getpid()));
            char* args[] = {const_cast<char*>(helper),
                            parent,
                            const_cast<char*>(config_.carlifeFile.c_str()),
                            const_cast<char*>(config_.stateFile.c_str()),
                            const_cast<char*>(config_.stopFile.c_str()),
                            nullptr};
            if (!rc) {
                rc = posix_spawn(&pid_, helper, &actions, &attributes, args, environ);
            }
            posix_spawn_file_actions_destroy(&actions);
        }
        posix_spawnattr_destroy(&attributes);
        ::close(pair[1]);
        if (rc) {
            pid_ = 0;
            ::close(pair[0]);
            alog("[NavShortcut] reader spawn failed: %s", strerror(rc));
            return false;
        }
        socket_ = pair[0];
        started_ = now;
        stopped_ = 0;
        alog("[NavShortcut] reader started, pid %d; waiting for registration", static_cast<int>(pid_));
    }
    bool pressed = false;
    if (socket_ >= 0 && !stopped_) {
        for (unsigned i = 0; i < 32; ++i) {
            char message[16] = {};
            const ssize_t count = recv(socket_, message, sizeof(message), MSG_DONTWAIT);
            if (count < 0) {
                break;
            }
            if (count == 5 && !memcmp(message, "READY", 5)) {
                ready_ = true;
                alog("[NavShortcut] READY: reader registered; shortcut requests pass through HMI guards");
            } else if (ready_ && count == 3 && !memcmp(message, "NAV", 3)) {
                pressed = true;
            } else if (ready_ && count == 4 && !memcmp(message, "HOME", 4)) {
                homePressed_ = true;
            }
        }
    }
    if (pid_ > 0 && !ready_ && !stopped_ && now - started_ >= 10) {
        alog("[NavShortcut] FAIL: reader readiness timeout; native NAV retained");
        stop(now);
    }
    return pressed;
}

void NavShortcut::close() {
    stop(1);
    // Finalization must not wait inside BMW's HMI thread. Reap only our child on a short detached thread.
    if (pid_ > 0) {
        kill(pid_, SIGKILL);
        pthread_t thread;
        if (keepReaperResident() &&
            pthread_create(&thread, nullptr, &reap, reinterpret_cast<void*>(static_cast<intptr_t>(pid_))) == 0) {
            pthread_detach(thread);
        } else {
            waitpid(pid_, nullptr, WNOHANG);
        }
        pid_ = 0;
    }
}

}  // namespace app
}  // namespace evo
