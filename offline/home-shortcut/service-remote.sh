#!/bin/sh
# Copyright (c) 2026 Jiraiya43
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Service-only update from the verified single-maneuver build; called only after remote.sh preflight.
set -eu
umask 077
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
SERVICE=/opt/aa/entry-aad
DATA=/var/local/data/AA
BACKUP=$DATA/combined-service-backup-20261112
FLAG=$DATA/kombi-single-maneuver
LOCK=/tmp/entry-aa-combined-service.lock
PIN=/opt/aa/.entry-aad.combined-20261112.original
STAGE=/opt/aa/.entry-aad.combined-20261112.stage
OLD=664168fb998bdd7ed34a31a92f5e57467acb17abf5a019ff9ba7da333b5232bf
NEW=$(cat "$HERE/allowed/upstream-0.12.service-candidate")
MODE=${1:-check}
die() { echo "STOP: $*" >&2; exit 1; }
regular() { test -f "$1" && test ! -L "$1"; }
sha() { value=$(openssl dgst -sha256 "$1"); printf '%s\n' "${value##* }"; }
mount_row() { awk -v p="$1" '($2=="/" || p==$2 || index(p,$2"/")==1) && length($2)>=n {n=length($2);r=$0} END{print r}' /proc/mounts; }
root_ro() { mount_row / | awk '{n=split($4,a,",");for(i=1;i<=n;i++)if(a[i]=="ro")exit 0;exit 1}'; }
case "$MODE" in check|prepare|install|rollback) ;; *) die 'Expected check, prepare, install or rollback';; esac
test "$(id -u)" = 0 || die 'Root required'
regular "$SERVICE" || die 'Service missing or symlinked'
root_ro || die 'Root must initially be read only'
ROOT_ROW=$(mount_row /)
test "$(printf '%s\n' "$ROOT_ROW" | awk '{print $3}')" = ext4 || die 'Unexpected root filesystem'
test "$(mount_row "$SERVICE")" = "$ROOT_ROW" || die 'Service has a separate mount'
for p in /opt/aa "$DATA" "$DATA/updates"; do test -d "$p" && test ! -L "$p" || die "Invalid directory $p"; done
test ! -L "$FLAG" || die 'Setting is a symlink'
if test -e "$FLAG"; then regular "$FLAG" || die 'Setting is not a file'; fi
CURRENT=$(sha "$SERVICE")
case "$CURRENT" in "$OLD"|"$NEW") ;; *) die 'Unknown installed service; preserved';; esac
echo "CURRENT=$CURRENT"
if test "$MODE" = check; then exit 0; fi
if pidof entry-aad aa-supervisor >/dev/null 2>&1; then die 'Use Stop in the AA menu first'; fi
test ! -e /tmp/entry-aa-service/bluetooth-retour.txt || die 'Bluetooth restore is pending'
test ! -d /tmp/entry-aad-upstream-update.lock || die 'Another AA update is running'
test ! -d /tmp/home-shortcut-install-v3.lock || die 'Another plugin update is running'
mkdir "$LOCK" || die 'Another kombi update is running'
RW=0
CHANGED=0
FLAGS=$(printf '%s\n' "$ROOT_ROW" | awk '{print $4}')
restore_ro() { mount -o "remount,$FLAGS" / && root_ro; }
restore_flag() {
    if test "$(cat "$BACKUP/flag-state")" = present; then cp -p "$BACKUP/flag-original" "$FLAG"; else rm -f "$FLAG"; fi
}
finish() {
    rc=$?
    trap - 0 HUP INT TERM
    set +e
    if test "$RW" = 1; then
        if test "$rc" != 0 && test "$CHANGED" = 1; then
            cp -p "$BACKUP/entry-aad" "$STAGE.restore" && mv -f "$STAGE.restore" "$SERVICE" && restore_flag
            echo AUTOMATIC_ROLLBACK_ATTEMPTED
        fi
        sync
        restore_ro || { echo ROOT_READ_ONLY_RESTORE_FAILED; rc=2; }
    fi
    rmdir "$LOCK"
    echo "RESULT=$rc"
    exit "$rc"
}
trap finish 0
trap 'exit 130' HUP INT TERM
if test -e "$BACKUP"; then
    test -d "$BACKUP" && test ! -L "$BACKUP" || die 'Invalid backup directory'
    regular "$BACKUP/entry-aad" && test "$(sha "$BACKUP/entry-aad")" = "$OLD" || die 'Backup integrity failed'
    regular "$BACKUP/flag-state" || die 'Backup setting state missing'
else
    test "$CURRENT" = "$OLD" || die 'No original backup'
    mkdir "$BACKUP"
    cp -p "$SERVICE" "$BACKUP/entry-aad"
    test "$(sha "$BACKUP/entry-aad")" = "$OLD" || die 'Backup copy mismatch'
    if test -e "$FLAG"; then cp -p "$FLAG" "$BACKUP/flag-original"; echo present > "$BACKUP/flag-state"; else echo absent > "$BACKUP/flag-state"; fi
fi
if test "$MODE" = prepare || test "$MODE" = install; then
    regular "$HERE/payload/entry-aad" && test "$(sha "$HERE/payload/entry-aad")" = "$NEW" || die 'Candidate checksum failed'
    if ! LD_TRACE_LOADED_OBJECTS=1 LD_WARN=yes LD_BIND_NOW=yes \
        LD_LIBRARY_PATH=/usr/local/lib:/opt/hmi/lib:/usr/lib:/lib \
        /lib/ld-linux-armhf.so.3 "$HERE/payload/entry-aad" > "$HERE/reports/service-loader.log" 2>&1; then
        cat "$HERE/reports/service-loader.log"; die 'Service loader failed'
    fi
    if grep -E 'not found|undefined symbol|symbol lookup error' "$HERE/reports/service-loader.log"; then
        die 'Service dependencies unresolved'
    fi
fi
if test "$MODE" = prepare; then
    (cd "$BACKUP"; for f in entry-aad flag-state flag-original; do
        if test -f "$f"; then value=$(openssl dgst -sha256 "$f"); printf '%s  %s\n' "${value##* }" "$f"; fi
    done) > "$BACKUP/SHA256SUMS"
    echo SERVICE_BACKUP_PREPARED_ROOT_UNCHANGED
    exit 0
fi
if test "$MODE" = install; then
    regular "$HERE/payload/entry-aad" && test "$(sha "$HERE/payload/entry-aad")" = "$NEW" || die 'Candidate checksum failed'
    if test "$CURRENT" = "$NEW" && test -f "$FLAG"; then echo ALREADY_INSTALLED; echo SERVICE_VERIFIED_ROOT_RO_NO_HU_REBOOT_REQUIRED; exit 0; fi
fi
test ! -e "$STAGE" && test ! -L "$STAGE" || die 'Staging file exists; preserved'
if test -e "$PIN"; then regular "$PIN" && test "$(sha "$PIN")" = "$OLD" || die 'Unknown inode pin'; fi
mount -o remount,rw /
RW=1
if test ! -e "$PIN"; then
    test "$CURRENT" = "$OLD" || die 'Cannot pin original inode'
    ln "$SERVICE" "$PIN"
fi
if test "$MODE" = install; then cp -p "$HERE/payload/entry-aad" "$STAGE"; EXPECTED=$NEW; else cp -p "$BACKUP/entry-aad" "$STAGE"; EXPECTED=$OLD; fi
chmod 755 "$STAGE"
test "$(sha "$STAGE")" = "$EXPECTED" || die 'Staged checksum mismatch'
mv -f "$STAGE" "$SERVICE"
CHANGED=1
if test "$MODE" = install; then touch "$FLAG"; else restore_flag; fi
test "$(sha "$SERVICE")" = "$EXPECTED" || die 'Published checksum mismatch'
sync
restore_ro || die 'Cannot restore root read only'
RW=0
echo "$MODE" > "$BACKUP/last-action"
echo "SERVICE=$EXPECTED"
echo ROOT_READ_ONLY_VERIFIED
echo "${MODE}_COMPLETE"
echo SERVICE_VERIFIED_ROOT_RO_NO_HU_REBOOT_REQUIRED
