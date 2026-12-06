#!/bin/sh
# Copyright (c) 2026 Jiraiya43
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Guarded update of the two custom AA binaries and one setting; never changes the HMI plugin or BMW files.
set -eu
KIT_DIR=${0%/*}
export KIT_DIR
. "$KIT_DIR/kit-common.sh"
[ "$#" -eq 1 ] || die 'Usage: install-auto.sh --check | --check-refresh | --install | --refresh | --rollback'
action=$1
case "$action" in --check|--check-refresh|--install|--refresh|--rollback) ;; *) die 'Unknown action' ;; esac
BACKUP=$DATA_DIR/updates/usb-auto-v2-20261110
original_flags=$(root_flags)
signature=$(require_target_mounts)
require_ram_stage
owned "$AA_DIR" || die 'The installed AA directory does not belong to the original car kit'
for path in "$AA_DIR" "$DATA_DIR" "$DATA_DIR/updates" "$BACKUP" "$DATA_DIR/usb-phone"; do not_link "$path"; done
[ ! -f /tmp/entry-aa-service/bluetooth-retour.txt ] || die 'A Bluetooth restore is pending'

hash_match() { [ "$(sha_file "$1")" = "$2" ]; }
verify_named() {
    manifest=$1; directory=$2
    while read -r digest name; do
        case "$name" in entry-aad|aa-supervisor) ;; *) echo 'BLOCK: unexpected file in manifest' >&2; return 1 ;; esac
        [ ! -L "$directory/$name" ] || return 1
        hash_match "$directory/$name" "$digest" || { echo "BLOCK: checksum mismatch: $directory/$name" >&2; return 1; }
    done <"$manifest"
}
verify_named "$KIT_DIR/new.sha256" "$KIT_DIR"
if [ "$action" = --refresh ] || [ "$action" = --check-refresh ]; then
    [ "$(cat "$BACKUP/owner")" = entry-aad-usb-auto-v2 ] || die 'Backup ownership mismatch'
    [ "$(cat "$BACKUP/phase")" = installed ] || die 'Previous update is not complete'
    verify_named "$KIT_DIR/original.sha256" "$BACKUP"
    verify_named "$KIT_DIR/previous.sha256" "$AA_DIR"
    hash_match "$DATA_DIR/usb-phone" "$(sha_file "$KIT_DIR/usb-phone")" || die 'Changed configuration preserved'
elif [ "$action" = --rollback ]; then
    [ "$(cat "$BACKUP/owner")" = entry-aad-usb-auto-v2 ] || die 'Backup ownership mismatch'
    verify_named "$KIT_DIR/original.sha256" "$BACKUP"
    verify_named "$KIT_DIR/new.sha256" "$AA_DIR"
    hash_match "$DATA_DIR/usb-phone" "$(sha_file "$KIT_DIR/usb-phone")" || die 'Changed configuration preserved'
else
    verify_named "$KIT_DIR/original.sha256" "$AA_DIR"
    [ ! -e "$DATA_DIR/usb-phone" ] || die 'Existing configuration preserved for review'
    [ ! -e "$BACKUP" ] || die 'Existing update/backup preserved for review'
fi
if [ "$action" = --check ] || [ "$action" = --check-refresh ]; then
    echo 'AUTO_UPDATE_PREFLIGHT_OK; no files changed'
    exit 0
fi

rw=0
changed=0
restore_binaries() {
    for name in entry-aad aa-supervisor; do
        cp -p "$BACKUP/$name" "$AA_DIR/.$name.usb-auto-rollback" || return 1
        mv -f "$AA_DIR/.$name.usb-auto-rollback" "$AA_DIR/$name" || return 1
    done
    if [ -e "$DATA_DIR/usb-phone" ]; then
        hash_match "$DATA_DIR/usb-phone" "$(sha_file "$KIT_DIR/usb-phone")" || return 1
        rm "$DATA_DIR/usb-phone"
    fi
    sync
    verify_named "$KIT_DIR/original.sha256" "$AA_DIR"
}
finish() {
    rc=$?
    trap - EXIT HUP INT TERM
    if [ "$rc" -ne 0 ] && [ "$changed" -eq 1 ]; then
        echo 'Update failed; restoring saved AA files'
        if [ "$signature" = "$(mount_signature)" ]; then
            mount -o remount,rw / && rw=1
            if [ "$rw" -eq 1 ]; then restore_binaries || rc=2; fi
        else
            echo 'BLOCK: mount identity changed; automatic restore refused'
            rc=2
        fi
    fi
    if [ "$rw" -eq 1 ]; then restore_root_ro || rc=2; fi
    root_is_ro || rc=2
    printf '%s\n' "$rc" >"$KIT_DIR/update.result"
    exit "$rc"
}
trap finish EXIT
trap 'exit 1' HUP INT TERM

if [ "$action" = --install ]; then
    mkdir -p "$DATA_DIR/updates"
    mkdir "$BACKUP"
    printf '%s\n' entry-aad-usb-auto-v2 >"$BACKUP/owner"
    for name in entry-aad aa-supervisor; do cp -p "$AA_DIR/$name" "$BACKUP/$name"; done
    verify_named "$KIT_DIR/original.sha256" "$BACKUP"
    printf '%s\n' prepared >"$BACKUP/phase"
    sync
fi
[ "$signature" = "$(mount_signature)" ] || die 'Root identity changed before remount'
mount -o remount,rw /
rw=1
[ "$signature" = "$(mount_signature)" ] || die 'Root identity changed during remount'
if [ "$action" != --rollback ]; then
    for name in entry-aad aa-supervisor; do
        target=$AA_DIR/.$name.usb-auto-new
        [ ! -e "$target" ] || die 'An earlier staging file is preserved for review'
        cp "$KIT_DIR/$name" "$target"
        chmod 755 "$target"
        hash_match "$target" "$(sha_file "$KIT_DIR/$name")" || die 'Staged binary mismatch'
    done
    changed=1
    for name in entry-aad aa-supervisor; do mv -f "$AA_DIR/.$name.usb-auto-new" "$AA_DIR/$name"; done
    cp "$KIT_DIR/usb-phone" "$DATA_DIR/.usb-phone.usb-auto-new"
    chmod 600 "$DATA_DIR/.usb-phone.usb-auto-new"
    mv -f "$DATA_DIR/.usb-phone.usb-auto-new" "$DATA_DIR/usb-phone"
    verify_named "$KIT_DIR/new.sha256" "$AA_DIR"
    hash_match "$DATA_DIR/usb-phone" "$(sha_file "$KIT_DIR/usb-phone")" || die 'Installed setting mismatch'
    sync
else
    changed=1
    restore_binaries
fi
restore_root_ro
rw=0
changed=0
if [ "$action" != --rollback ]; then phase=installed; else phase=rolled-back; fi
printf '%s\n' "$phase" >"$BACKUP/phase"
sync
echo "AUTO_UPDATE_VERIFIED_ROOT_RO phase=$phase; no HMI/BMW service restart performed"
