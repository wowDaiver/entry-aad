# USB/AOA candidate for the X3 / EntryNav2 002_146

Historical USB transport validation: `0.11.0-rc.1+usb.1`. Current installed automatic selection is described in
[AUTO_TRANSPORT.md](AUTO_TRANSPORT.md). Based on `b7edcc2a4d94f406b9a451269bf7cce2199c7370`.
Separate working copy: `development/entry-aad-usb`; shared upstream, car kit, diagnostics and other task outputs
are not modified. The USB prototype has now been exercised in the car; production/restart acceptance is incomplete.

## What is established

- Car, 2026-11-10: Samsung appears at physical sysfs port `3-1`, VID/PID `04e8:6860`, high-speed USB, on bus 3.
  The phone disappeared from the laptop's ADB list. AOA protocol 2 then re-enumerated it on the same port
  as `18d1:2d01`; interface 0 had IN `0x81`, OUT `0x01`. No phone serial is stored in this report.
- PC: fake-bus selection, AOA requests/re-enumeration, malformed descriptor rejection, ADB interface exclusion,
  timeout-with-progress, buffering across AA frame boundaries, cancellation, unplug/replug, release and retry limits.
- PC: the original 498-line session fixture passes unchanged through both TCP and a fake USB backend, including TLS,
  all AA channels, mic/input queues, focus and repeated start/stop. Original SDR fixtures are unchanged.
- Native 146: immediate loader binding and `--help` work for the daemon and supervisor; installed libusb resolves all
  needed functions and initializes; the fake USB bus test and unchanged 158-line WPP fixture pass on the actual HU.
  These checks do not open the physical phone or send it AOA requests.
- Car, after the collector recorded its stop at 17:08:11 Moscow: 30-second real USB transport run passed with
  6,163,753 bytes RX / 24,898 TX, TLS and service discovery, then successful interface release.
- Car: the bounded 180-second display run passed (about 49 s waiting for the plug, about 131 s of projection).
  Hardware decoder: 2,123 frames, 0 dropped; USB RX 8,152,097 bytes / TX 159,022. The compositor's first-frame
  callback arrived, AA TCP 50000 had no connections. A live sample showed 4,264 KiB RSS / 13 threads.
  User confirmed image, iDrive, Bluetooth sound, microphone and enabled phone hotspot. Touch forwarding, focus
  hide/show and microphone capture (920 ms, 0 errors) also appeared in the logs.
- Real limitation: after the first process released the accessory, BMW `vmostAuxInUSB` claimed interface 0.
  A new process got `LIBUSB_ERROR_BUSY`; no takeover was attempted. Unplug, start the candidate waiting for the
  original Samsung identity, and replug permitted the successful display run. Restart without unplug is unresolved.
- Not established: unplug during active streaming with automatic recovery, camera/reverse behavior, a 20-minute
  sustained session, supervised USB autostart and permanent installation. No candidate replaces installed binaries.

Evidence is under `usb-artifacts/`: `host-results.json`, `arm-results.json`, `native146-check.log`, sanitizer log,
ELF reports and the isolated payload. ARM links use the existing reconstructed SDK with 156 runtime DSOs; native
146 eager binding is additional evidence for the actual car, not a complete hardware/video acceptance test.
The HMI plugin and its firmware-specific C++ ABI are unchanged.

## Implementation

`AASession` owns a `Transport`. Its TLS memory BIOs, framing, service discovery, video decoder, microphone,
GPS, navigation, focus and car-input callbacks are shared. Wireless `start(fd)` wraps the socket implementation.
USB replaces the byte stream, not these channel handlers. Existing media/navigation audio remains routed through
BMW Bluetooth; USB is not an implementation of a new PCM sound sink. Phone hotspot settings are never touched.

USB mode skips WPP, the TCP server, AP credentials and Alps UUID/configuration changes. It checks the original
AA process lock and compositor target. An optional `usb-phone` file routes the existing supervisor to USB, so the
unchanged HMI can start/stop it. The supervisor hands its locked descriptor to the child, which checks its inode,
owner and lock again. A pending wireless restore is completed by the supervisor before a USB start.

Only the configured physical port and pre-AOA VID/PID are accepted. The opened USB descriptor is checked against
sysfs before negotiation. AOA uses control requests 51, 52 and 53; re-enumeration must occur on the same port and
bus, with a fresh device address and `18d1:2d00` or `18d1:2d01`, within 15 seconds. No deprecated AOA audio mode
or AOA HID is enabled. Configuration 1 must already be active; only accessory interface 0 / alternate 0 and its
bulk IN/OUT pair are accepted. ADB interface 1 is never claimed. A busy interface fails without takeover.

No reset, detach, set-configuration, driver unbind, BMW service restart or USB mass-storage access is implemented.
An AOA request changes the selected phone's USB mode, so it is deliberately excluded from the passive checks above.

Reads use a 16 KiB packet-aligned staging buffer; requesting only a four-byte AA header directly from bulk IN
would risk overflow. Remainders are retained. Partial transfers and timeout-with-progress are consumed once.
A frame ending on an exact OUT max-packet multiple is terminated with a zero-length USB packet (no AA bytes).
Bulk polls are bounded to 20 ms IN / 100 ms OUT; session writes have a five-second total deadline. Cancellation
sets an atomic flag, then the session thread releases interface 0 and closes libusb after outstanding I/O returns.
Control transfers are bounded to 250 ms, and re-enumeration checks cancellation every 50 ms.

At most three connection attempts per attachment are made. A successful AOA address follows the same retry budget.
After a process restart, an already-accessory phone requires deliberate `--usb-adopt-accessory`, or unplug/replug.
Automatic supervisor mode requires unplug/replug after such a restart; it does not adopt arbitrary AOA devices.
Protocol selection accepts either a matching phone on that port or explicit accessory adoption: it is not
cryptographic phone authentication, and the operator must keep the intended phone on the selected cable.

The implementation is independent of the GPL wired prototype. Only its interoperability observations were considered;
none of its USB/projection code was copied. The project's PolyForm license and required notice remain intact.
Protocol references: [AOA](https://source.android.com/docs/core/interaction/accessories/aoa),
[AOA 2](https://source.android.com/docs/core/interaction/accessories/aoa2),
[libusb synchronous I/O](https://libusb.sourceforge.io/api-1.0/group__libusb__syncio.html).

## Reproduce local checks

```sh
python3 tools/check_usb_candidate.py
python3 tools/build_usb_candidate.py
```

The build needs the already installed LLVM cross wrapper and SDK from `entrynav2-qemu/lab`, plus old OpenSSL headers.
The isolated D-Bus headers were extracted from Ubuntu's public `libdbus-1-dev_1.6.8-1ubuntu6_armhf.deb`, SHA-256
`8459562b076299b7cfca3992d8dd23d487679089e01d540d68a0de53f00829e9`. They remain under ignored `usb-artifacts/headers`;
they do not change the shared SDK. The local macOS test runner skips execution of the SOCK_SEQPACKET WPP fixture;
that exact fixture is built for ARM and has passed natively on 146.

## Live test procedure and remaining acceptance

1. Let the ongoing diagnostics finish (last confirmed plan: 2026-11-10 17:08 Moscow time), and verify completion
   from the collector's current state; the clock alone is insufficient. Do not stop its process.
2. Obtain authorization to end only the current entry-aad projection through its normal Stop action. Wait for the
   wireless supervisor to finish restoring Bluetooth and releasing its lock. No BMW service is stopped/restarted.
   Leave the phone's mobile hotspot enabled and maintain the ENET SSH connection.
3. Recheck port `3-1`, VID/PID `04e8:6860`, compositor availability, service lock and no pending restore. The uploaded
   candidate is in `/tmp/entry-aad-usb146-candidate-20261110`, separate from `/opt/aa`.
4. First perform a bounded transport check, with no picture or forwarded car input:

   ```sh
   /tmp/entry-aad-usb146-candidate-20261110/run-usb --run \
       --usb-port 3-1 --usb-vid 0x04e8 --usb-pid 0x6860 \
       --no-video --input off --limit-seconds 30
   ```

   Confirm real AOA protocol response, fresh accessory on the same port, correct endpoints, successful claim,
   AA version/TLS/service discovery and subsequent release. A timeout, identity change or busy interface stops
   the test. Preserve the failure log and inspect ownership read-only; never detach or kill a BMW owner.
5. The actual car showed that after a completed session is released, BMW's `vmostAuxInUSB` process can claim
   accessory interface 0. An immediate new process then gets `LIBUSB_ERROR_BUSY`. Do not force a detach. Stop the
   candidate, unplug the phone, launch the bounded picture/input/HMI test while waiting for the normal Samsung
   identity, then plug it back in. The launcher uses the HMI's library environment (required for `libvmostclient`):

   ```sh
   /tmp/entry-aad-usb146-candidate-20261110/run-usb --run --service --limit-seconds 180 \
       --usb-port 3-1 --usb-vid 0x04e8 --usb-pid 0x6860 --input forward
   ```

   Explicit `--usb-adopt-accessory` is useful only when that verified accessory interface is unclaimed; it cannot
   bypass a BMW owner. The launcher is part of the local payload (copy it alongside the RAM binary before use).
   `--service` plus a time limit is supported only in USB mode. Inspect the 1280x480 display, iDrive rotary/keys,
   touchscreen where fitted, MENU/return-to-AA, reverse camera/focus restoration, BMW Bluetooth music and navigation
   prompts, Assistant microphone and day/night. Do not infer functional audio from packet counters.
6. Test physical unplug during streaming, return of iDrive/native USB, replug and a fresh successful AA session;
   also test Stop/restart and SIGTERM cleanup. Confirm interface release, no stale handles/threads, no duplicate
   video surfaces and unchanged BMW device bindings. After a fresh process, use normal VID/PID after replug or
   explicitly adopt only the just-verified accessory.
7. Run a sustained session of at least 20 minutes with the phone hotspot on. Verify USB RX/TX progress and
   `usb_connections`, absence of an AA TCP connection on port 50000, frame/callback progress, input/mic functionality,
   bounded memory/thread counts and unchanged BMW services. Record actual duration and failure counters.
   USB success does not establish that unrelated TLS/framing/decoder defects are fixed.
8. On completion, stop the candidate normally and confirm release; start the original installed AA through iDrive
   if desired. `/opt/aa`, autostart and system/data partitions remain unchanged during this RAM-only test.

The later usb.3 startup-only automatic profile has now been installed and checked; see AUTO_TRANSPORT.md.
The original USB-only procedure below remains a historical/forced-mode reference.
For that later installation, the optional root-owned, non-world-writable `/var/local/data/AA/usb-phone` contains
`3-1 04e8 6860` and a newline. Removing it selects the original wireless supervisor path. A malformed/unsafe
selection refuses startup. This document does not create that file or enable USB autostart.
