// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Hold the application's existing lock while an update/check/rollback command runs. Never stop another service.
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
int main(int argc, char** argv) {
    if (argc < 2) {
        return 2;
    }
    const char* path = "/tmp/entry-aad-wireless.lock";
    const int fd = open(path, O_RDWR | O_CREAT | O_NOFOLLOW, 0600);
    struct stat st, named;
    if (fd < 0 || fstat(fd, &st) || lstat(path, &named) || !S_ISREG(st.st_mode) || !S_ISREG(named.st_mode) ||
        st.st_uid != getuid() || st.st_dev != named.st_dev || st.st_ino != named.st_ino ||
        flock(fd, LOCK_EX | LOCK_NB)) {
        puts("BLOCK: AA is running, or its lock is unsafe; stop AA normally before updating");
        return 1;
    }
    // Intentionally inherited by the command, so HMI cannot launch AA during atomic file replacement.
    execvp(argv[1], argv + 1);
    perror("exec update command");
    return 1;
}
