// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// HMI-side lifecycle and private socket to the isolated NAV reader. All methods run on the HMI app thread.
#ifndef ENTRY_AAD_HMIAPP_NAV_SHORTCUT_HPP
#define ENTRY_AAD_HMIAPP_NAV_SHORTCUT_HPP

#include <sys/types.h>

#include <string>

namespace evo {
namespace app {

// File paths passed to the isolated worker; the defaults are the car's, tests use a temporary folder.
struct NavShortcutConfig {
    std::string carlifeFile, stateFile, stopFile, logFile, maintenanceFile;
    NavShortcutConfig();
};

class NavShortcut {
public:
    explicit NavShortcut(const NavShortcutConfig& config = NavShortcutConfig());
    bool poll(bool enabled, const char* helper, long now);
    bool takeHomePress();
    void close();

private:
    const NavShortcutConfig config_;
    pid_t pid_;
    int socket_;
    bool attempted_, ready_, homePressed_;
    long started_, stopped_;
    void stop(long now);
};

}  // namespace app
}  // namespace evo
#endif
