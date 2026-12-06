// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Native ABI check: initialize installed libusb and resolve public functions; never open or negotiate a phone.
#include <cstdio>

#include "usb_transport.hpp"
int main() {
    aa::UsbBackend* backend = aa::libusbBackend();
    if (!backend) {
        return 1;
    }
    delete backend;
    puts("PASS installed libusb initialization and symbols; no device opened or AOA request sent");
    return 0;
}
