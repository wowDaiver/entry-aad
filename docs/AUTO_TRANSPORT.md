# Automatic transport selection at startup

Version: `0.11.0-rc.1+usb.3`. This follows the user's explicit startup-only choice.

The normal iDrive Start action launches the supervisor. With a root-owned, non-writable-by-others
`/var/local/data/AA/usb-phone` containing `auto 3-1 04e8 6860`, it reads USB once:

| State of the selected port at Start | Session started |
| --- | --- |
| Samsung `04e8:6860`, or an AOA accessory at that physical connector | USB |
| No phone, or an unrelated USB device | Original Bluetooth/WPP + Wi-Fi AA |
| USB information exists but cannot be read/validated | Refuse startup and log the error |

The result is fixed for that service's lifetime. Plugging a cable into a running wireless session does not switch it.
Unplugging a running USB session does not start wireless AA; the USB service waits for a USB reconnection.
Stop and Start again to choose from the new cable state. No phone hotspot setting is changed. Wireless mode retains
the original behavior of requesting the **BMW** access point when necessary; this is separate from the phone hotspot.

Without the selection file, the old wireless behavior is retained. A legacy three-field file (`3-1 04e8 6860`)
retains the earlier forced-USB behavior. Malformed files, symlinks, foreign ownership and group/world write permissions
are refused. Selection never scans/claims arbitrary USB devices; the configured physical port and phone VID/PID are
used. In auto mode an already-AOA accessory on that explicitly selected connector may be attempted, but a BMW claim
is never detached. This port selection is not cryptographic phone authentication.

## Current installation and live result

Installed on 2026-11-10 in the X3 / firmware 002_146. Both installed executables were hash-verified, the original
programs remain in the guarded rollback directory, and root was verified read-only after both updates. HMI and
BMW services were not restarted. With no phone on USB, the real supervisor selected wireless at startup. The user
then reported a USB failure: selection correctly chose USB, but BMW won interface 0 after AOA re-enumeration.

usb.3 fixes that first-connect race by using libusb's cached device descriptor, waiting for the fresh accessory's
interface to exist, and claiming interface 0 immediately before configuration reads. This applies only after our
own AOA START on the selected phone/port. An already-owned interface is still not detached. The race and failure
cleanup were added to the fake-bus tests; cached-descriptor ABI and the tests also passed natively on 146.
See [libusb's descriptor API](https://libusb.sourceforge.io/api-1.0/group__libusb__desc.html).

After installation, the user replugged before the normal iDrive Start and confirmed image and controls. The live
log showed `auto transport at startup: USB`, early reservation, bulk IN 0x81 / OUT 0x01, TLS and the hardware
compositor's first frame. There were no AA TCP 50000 entries. The working USB session was left running.
Detailed evidence: `auto-update-result.log`, `auto-fix3-native.log`, `auto-fix3-update-result.log` and
`auto-fix3-live-success.log` under `usb-artifacts/`. This short validation is not a long-run stability claim.
The user subsequently said the phone hotspot no longer needed to remain enabled; no phone hotspot setting was
changed by the updater or selector.

## Known USB ownership limitation

After Stop, BMW's `vmostAuxInUSB` can claim the accessory interface. A later USB start can then get
`LIBUSB_ERROR_BUSY`. The selector still chooses USB because the cable is present; it does not silently fall back to
wireless or steal the interface. If needed: Stop AA, unplug/replug the phone, **then** Start AA again. Connecting the
cable only after Start would deliberately keep the startup choice wireless.

The USB video/input/audio/microphone implementation was exercised in the preceding usb.1 car tests; their exact
binary hashes and limitations remain in `usb-artifacts/car-results.json`. They are not evidence that the new
supervisor was installed or that a long session was validated. The current build/check/native/deployment records
are stored separately in `auto-*.log`, `arm-results.json` and the update result.

## Validation

`python3 tools/check_usb_candidate.py` runs both original AA fixtures and the new startup tests. The real supervisor
is linked with fake BMW boundaries and spawns real child processes. Tests verify startup with/without a phone,
already-accessory detection, unchanged transport after cable changes, inherited lock, recovery, Stop, probe failure
and forced-stop failure. ARM versions of the startup tests use native Linux headers and can run on 146 without
opening a physical USB device or touching a BMW service.

## Prepared update / rollback

`python3 tools/build_usb_candidate.py` builds the two ARM programs and `usb-artifacts/update/`. The updater:

- requires the existing application lock, exact original release checksums, original car-kit ownership, RAM staging,
  the known ext4 root layout/read-only state, and absence of an existing selection or update;
- saves the two original custom AA executables under `/var/local/data/AA/updates/usb-auto-v2-20261110` before writes;
- replaces only `/opt/aa/entry-aad`, `/opt/aa/aa-supervisor`, and creates the `usb-phone` selection last;
- restores/verifies root read-only status, retains a backup/phase record, and attempts rollback on a write failure;
- never changes the HMI plugin, BMW libraries, phone settings, autostart preference or original car-kit transaction.

After AA has stopped normally, execute the prepared check/update from its RAM directory:

```sh
./with-aa-lock sh ./install-auto.sh --check
./with-aa-lock sh ./install-auto.sh --install
```

The actual update should be launched detached from SSH, with its log/result retained. A successful result is 0 plus
`AUTO_UPDATE_VERIFIED_ROOT_RO phase=installed`. If a later rollback is needed, stop AA and use the same staged
bundle's `--rollback` action. It refuses to overwrite later user changes. This restores the original two programs
and removes only this exact auto-selection setting. Perform that rollback before using the old kit's removal
procedure, which correctly expects the original program checksums.
