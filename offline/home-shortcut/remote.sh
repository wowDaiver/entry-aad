#!/bin/sh
# Copyright (c) 2026 Jiraiya43
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# HMI-plugin-only test kit. No AA service, resource database or BMW file is replaced; reboot stays manual.
set -eu
KIT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
PLUGIN=/opt/hmi/data/ro/Plugins/EntryAad/libEntryAad.so
DATA=/var/local/data/AA
BACKUP=$DATA/home-shortcut-backup-v3
LOCK=/tmp/home-shortcut-install-v3.lock
KEEP=/opt/hmi/data/ro/Plugins/EntryAad/.home-shortcut-v3
HELPER=${PLUGIN%/*}/nav-shortcut
MODE=${1:-check}

die() { echo "STOP: $*" >&2; exit 1; }
sha() {
    if command -v sha256sum >/dev/null 2>&1; then
        value=$(sha256sum "$1"); value=${value%% *}
    else
        value=$(openssl dgst -sha256 "$1"); value=${value##* }
    fi
    [ "${#value}" -eq 64 ] || die 'SHA256 unavailable'
    printf '%s\n' "$value"
}
regular() { [ -f "$1" ] && [ ! -L "$1" ]; }
verify() {
    checked=0
    while read -r expected relative; do
        regular "$2/$relative" || return 1
        [ "$(sha "$2/$relative")" = "$expected" ] || return 1
        checked=$((checked + 1))
    done <"$1"
    [ "$checked" -gt 0 ]
}
mount_row() {
    awk -v p="$1" '($2=="/" || p==$2 || index(p,$2"/")==1) && length($2)>=n {n=length($2);r=$0} END{print r}' /proc/mounts
}
root_ro() { mount_row / | awk '{n=split($4,a,",");for(i=1;i<=n;i++)if(a[i]=="ro")exit 0;exit 1}'; }
identity() { mount_row / | awk '{print $1 " " $3}'; }
flags_safe() {
    for flag in home-shortcut home-shortcut-probe nav-shortcut maintenance app-guard app.disable; do
        [ ! -L "$DATA/$flag" ] || die "Setting is a symlink: $flag"
        [ ! -e "$DATA/$flag" ] || regular "$DATA/$flag" || die "Setting is not a file: $flag"
    done
}
idle() {
    if pidof entry-aad aa-supervisor >/dev/null 2>&1; then
        die 'AA_RUNNING: use Stop in the Android Auto menu, wait, then repeat this step'
    fi
}
profile() {
    for manifest in "$KIT"/allowed/*.sha256; do
        name=${manifest##*/}; name=${name%.sha256}
        candidate=$(cat "$KIT/allowed/$name.candidate")
        ok=1
        while read -r expected relative; do
            regular "/$relative" || { ok=0; break; }
            actual=$(sha "/$relative")
            if [ "/$relative" = "$PLUGIN" ] && [ "$actual" = "$(sha "$KIT/payload/$candidate.so")" ]; then
                :
            elif [ "/$relative" = "$PLUGIN" ] && regular "$KIT/allowed/$name.previous" &&
                [ "$actual" = "$(cat "$KIT/allowed/$name.previous")" ]; then
                :
            elif [ "/$relative" = "$PLUGIN" ] && regular "$KIT/allowed/$name.upgrade" &&
                [ "$actual" = "$(cat "$KIT/allowed/$name.upgrade")" ]; then
                :
            elif [ "/$relative" = /opt/aa/entry-aad ] && regular "$KIT/allowed/$name.service" &&
                [ "$actual" = "$(cat "$KIT/allowed/$name.service")" ]; then
                :
            elif [ "/$relative" = /opt/aa/entry-aad ] && regular "$KIT/allowed/$name.service-candidate" &&
                [ "$actual" = "$(cat "$KIT/allowed/$name.service-candidate")" ]; then
                :
            elif [ "$actual" != "$expected" ]; then
                ok=0; break
            fi
        done <"$manifest"
        if [ "$ok" = 1 ]; then printf '%s\n' "$name"; return; fi
    done
    die 'UNKNOWN_INSTALLED_VERSION: no files changed; only official 0.12.0-rc.2 is supported'
}
preflight() {
    [ "$(id -u)" = 0 ] || die 'Root SSH is required'
    verify "$KIT/KIT_SHA256SUMS" "$KIT" || die 'Kit checksum mismatch'
    stage_type=$(mount_row "$KIT" | awk '{print $3}')
    case "$stage_type" in tmpfs|ramfs) ;; *) die 'Stage must be in RAM /tmp';; esac
    verify "$KIT/firmware.sha256" / || die 'FIRMWARE_MISMATCH: only the saved exact 146 HMI/App/Core are supported'
    root_ro || die 'ROOT_NOT_READ_ONLY: fully reboot HU, reconnect, then repeat 01-check'
    root=$(mount_row /)
    [ "$(printf '%s\n' "$root" | awk '{print $3}')" = ext4 ] || die 'Unsupported root filesystem'
    [ "$(mount_row "$PLUGIN")" = "$root" ] || die 'Plugin is on a different mount'
    regular "$PLUGIN" || die 'Installed EntryAad plugin missing or symlinked'
    [ -d "$DATA" ] && [ ! -L "$DATA" ] || die 'AA data directory missing or symlinked'
    flags_safe
    if [ -e "$HELPER" ] || [ -L "$HELPER" ]; then
        regular "$HELPER" && [ "$(sha "$HELPER")" = "$(sha "$KIT/payload/nav-shortcut")" ] || die 'UNKNOWN_NAV_HELPER: nothing overwritten'
    fi
    selected=$(profile)
    candidate=$(cat "$KIT/allowed/$selected.candidate")
    candidate_hash=$(sha "$KIT/payload/$candidate.so")
    original_hash=$(sha "$KIT/payload/original-$candidate.so")
    mkdir -p "$KIT/reports"
    printf 'PROFILE=%s\nCANDIDATE=%s\n' "$selected" "$candidate"
}
loader_check() {
    if ! LD_TRACE_LOADED_OBJECTS=1 LD_WARN=yes LD_BIND_NOW=yes \
        LD_LIBRARY_PATH=/usr/local/lib:/opt/hmi/lib:/usr/lib:/lib \
        /lib/ld-linux-armhf.so.3 "$KIT/payload/$candidate.so" >"$KIT/reports/loader.log" 2>&1; then
        cat "$KIT/reports/loader.log"; die 'LOADER_FAILED: plugin not installed'
    fi
    if grep -E 'not found|undefined symbol|not defined in file|symbol lookup error' "$KIT/reports/loader.log"; then
        die 'LOADER_FAILED: unresolved dependencies; plugin not installed'
    fi
    grep -q libAppFramework.A.so "$KIT/reports/loader.log" || die 'Incomplete loader report'
    grep -q libCoreFramework.A.so "$KIT/reports/loader.log" || die 'Incomplete loader report'
    echo LOADER_PASS_NO_PLUGIN_CONSTRUCTORS_RUN
}
save_flags() {
    for flag in maintenance app-guard app.disable; do
        if [ -e "$DATA/$flag" ]; then cp -p "$DATA/$flag" "$BACKUP/$flag"; fi
    done
}
restore_flags() {
    rm -f "$DATA/home-shortcut" "$DATA/home-shortcut-probe" "$DATA/nav-shortcut"
    for flag in maintenance app-guard app.disable; do
        if [ -f "$BACKUP/$flag" ]; then cp -p "$BACKUP/$flag" "$DATA/$flag"; else rm -f "$DATA/$flag"; fi
    done
}
verify_backup() {
    [ -d "$BACKUP" ] && [ ! -L "$BACKUP" ] || die 'BACKUP_MISSING: run 02-install preparation first'
    [ "$(cat "$BACKUP/profile")" = "$selected" ] || die 'Backup belongs to a different installed version'
    verify "$BACKUP/SHA256SUMS" "$BACKUP" || die 'Backup is damaged'
    [ "$(sha "$BACKUP/original.so")" = "$original_hash" ] || die 'Backup plugin does not match baseline'
}
require_loaded() {
    [ "$(sha "$PLUGIN")" = "$candidate_hash" ] || die 'PROTOTYPE_NOT_INSTALLED: run 02-install, then fully reboot HU'
    pids=$(pidof HmiMain3D 2>/dev/null || :)
    set -- $pids
    [ "$#" = 1 ] || die 'HMI_NOT_RUNNING: wait until the native menu appears'
    if grep 'libEntryAad.so' "/proc/$1/maps" | grep -q '(deleted)'; then
        die 'REBOOT_REQUIRED: the old plugin is still mapped; fully reboot HU'
    fi
    inode=$(stat -c %i "$PLUGIN")
    awk -v n="$inode" '$5==n && /libEntryAad.so/ {found=1} END{exit !found}' "/proc/$1/maps" ||
        die 'PLUGIN_NOT_LOADED: check app.disable/app-guard or fully reboot HU'
    [ ! -e "$DATA/app.disable" ] || die 'APP_DISABLED: use 06-restore; do not bypass the guard'
}
connected() {
    [ -f /tmp/entry-aad-state ] || die 'AA_NOT_CONNECTED: connect the phone and repeat this step'
    read -r state process overlay </tmp/entry-aad-state
    [ "$state" = connected ] && [ "$process" -gt 0 ] && kill -0 "$process" 2>/dev/null ||
        die 'AA_NOT_CONNECTED: connect the phone and repeat this step'
}

probe() {
    require_loaded
    rm -f "$DATA/home-shortcut" "$DATA/home-shortcut-probe"
    touch "$DATA/maintenance"
    sleep 2
    lines=0
    if [ -f "$DATA/app.log" ]; then lines=$(wc -l <"$DATA/app.log"); fi
    touch "$DATA/home-shortcut-probe"
    sleep 3
    [ -f "$DATA/app.log" ] || die 'NO_APP_LOG: plugin did not initialize; use 07-collect and 06-restore'
    tail -n "+$((lines + 1))" "$DATA/app.log" | grep -E 'HomeOwned|HomeShortcut' >"$KIT/reports/probe.log" || :
    cat "$KIT/reports/probe.log"
    grep -q 'probe ready: state-1 provider and Media verified' "$KIT/reports/probe.log" ||
        die 'PROBE_NOT_READY: open the iDrive home screen, repeat 03-diagnose once; otherwise use 05-disable/06-restore'
    echo PROBE_READY_BUTTON_NOT_ENABLED
}

if [ "$MODE" = collect ] || [ "$MODE" = disable ] || [ "$MODE" = nav-disable ] || [ "$MODE" = status ]; then
    verify "$KIT/KIT_SHA256SUMS" "$KIT" || die 'Kit checksum mismatch'
    mkdir -p "$KIT/reports"
    if [ "$MODE" = disable ] || [ "$MODE" = nav-disable ]; then
        flags_safe
        if [ "$MODE" = nav-disable ]; then rm -f "$DATA/nav-shortcut";
        else rm -f "$DATA/home-shortcut" "$DATA/home-shortcut-probe" "$DATA/nav-shortcut"; fi
        sleep 3
        if pidof nav-shortcut >/dev/null 2>&1; then die 'NAV_READER_STILL_RUNNING: collect logs before continuing'; fi
        echo SHORTCUTS_DISABLED_NATIVE_ACTIONS_RESTORED
    else
        for file in app.log app.old.log app-guard; do
            if regular "$DATA/$file"; then cp "$DATA/$file" "$KIT/reports/$file"; fi
        done
        cat /proc/mounts >"$KIT/reports/mounts.txt"
        if regular "$BACKUP/last-result"; then cp "$BACKUP/last-result" "$KIT/reports/last-result.txt"; fi
        if regular "$PLUGIN"; then sha "$PLUGIN" >"$KIT/reports/installed-plugin.sha256"; fi
        for manifest in "$KIT"/allowed/*.sha256 "$KIT/firmware.sha256"; do
            while read -r expected relative; do
                if regular "/$relative"; then printf '%s  %s\n' "$(sha "/$relative")" "$relative";
                else printf 'MISSING_OR_SYMLINK  %s\n' "$relative"; fi
            done <"$manifest"
        done >"$KIT/reports/installed-files.sha256"
        if [ -f /tmp/entry-aa-service.log ]; then tail -n 500 /tmp/entry-aa-service.log >"$KIT/reports/service-tail.log"; fi
        if regular /tmp/entry-aad-nav.log; then cp /tmp/entry-aad-nav.log "$KIT/reports/nav-reader.log"; fi
        {
            echo '=== CURRENT STATUS ==='
            date
            if root_ro; then echo ROOT=READ_ONLY; else echo ROOT=READ_WRITE; fi
            for flag in maintenance home-shortcut home-shortcut-probe nav-shortcut app.disable; do
                if [ -e "$DATA/$flag" ]; then echo "$flag=ON"; else echo "$flag=OFF"; fi
            done
            printf 'AA_STATE='; cat /tmp/entry-aad-state 2>/dev/null || echo unavailable
            printf 'HMI_PID='; pidof HmiMain3D || :
            printf 'NAV_READER_PID='; pidof nav-shortcut || :
            printf 'AA_PID='; pidof entry-aad || :
            if regular "$PLUGIN"; then printf 'PLUGIN_SHA256='; sha "$PLUGIN"; fi
        } >"$KIT/reports/status.txt"
        cat "$KIT/reports/status.txt"
        echo LOGS_COPIED_NO_NETWORK_UPLOAD
    fi
    exit 0
fi
preflight
case "$MODE" in
service-prepare) exec sh "$KIT/service-remote.sh" prepare;;
service-install) exec sh "$KIT/service-remote.sh" install;;
service-restore) exec sh "$KIT/service-remote.sh" rollback;;
check)
    idle; loader_check
    if [ "$(sha "$PLUGIN")" = "$candidate_hash" ]; then echo PROTOTYPE_ON_DISK_RUN_03_DIAGNOSE_AFTER_REBOOT;
    else echo CHECK_READY_FOR_INSTALL; fi
    ;;
prepare)
    idle; loader_check
    if [ -e "$BACKUP" ] || [ -L "$BACKUP" ]; then verify_backup; echo BACKUP_ALREADY_VERIFIED; exit 0; fi
    mkdir "$BACKUP"
    cp -p "$KIT/payload/original-$candidate.so" "$BACKUP/original.so"
    printf '%s\n' "$selected" >"$BACKUP/profile"
    cat /proc/sys/kernel/random/boot_id >"$BACKUP/boot-before"
    save_flags
    (cd "$BACKUP"; for file in original.so profile boot-before maintenance app-guard app.disable; do
        if [ -f "$file" ]; then printf '%s  %s\n' "$(sha "$file")" "$file"; fi
    done) >"$BACKUP/SHA256SUMS"
    verify_backup
    echo BACKUP_PREPARED_ROOT_UNCHANGED
    ;;
install|restore|restore-nav)
    idle; verify_backup
    nav_was_enabled=0
    if [ -f "$DATA/nav-shortcut" ]; then nav_was_enabled=1; fi
    rm -f "$DATA/home-shortcut" "$DATA/home-shortcut-probe" "$DATA/nav-shortcut"
    sleep 3
    if pidof nav-shortcut >/dev/null 2>&1; then die 'NAV_READER_STILL_RUNNING: run 05-disable and collect logs'; fi
    if [ "$MODE" = install ]; then loader_check; source=$KIT/payload/$candidate.so; expected=$candidate_hash;
    elif [ "$MODE" = restore-nav ]; then
        source=$KIT/payload/previous-$candidate.so
        regular "$source" || die 'PREVIOUS_NAV_PLUGIN_MISSING'
        expected=$(cat "$KIT/allowed/$selected.previous")
        [ "$(sha "$source")" = "$expected" ] || die 'Previous NAV plugin checksum mismatch'
    else source=$BACKUP/original.so; expected=$original_hash; fi
    [ "$(df -k / | awk 'END{print $4}')" -ge 2048 ] || die 'Less than 2 MiB free on root'
    root_flags=$(mount_row / | awk '{print $4}')
    root_identity=$(identity)
    temporary=${PLUGIN%/*}/.home-shortcut-v3-new.so
    [ ! -e "$temporary" ] && [ ! -L "$temporary" ] || die 'Staging file exists; preserve it for recovery'
    helper_tmp=${HELPER}.new-v3
    [ ! -e "$helper_tmp" ] && [ ! -L "$helper_tmp" ] || die 'NAV staging file exists; preserve for recovery'
    current_hash=$(sha "$PLUGIN")
    boot=$(cat /proc/sys/kernel/random/boot_id)
    pin=$KEEP-$current_hash-$boot-$$.so
    new_pin=$KEEP-$expected-$boot-$$-new.so
    [ ! -e "$pin" ] && [ ! -L "$pin" ] && [ ! -e "$new_pin" ] && [ ! -L "$new_pin" ] || die 'Inode pin path exists'
    mkdir "$LOCK" || die 'INSTALL_LOCK_PRESENT: collect logs; do not start a second writer'
    rw=0; published=0
    cleanup() {
        result=$?
        trap - EXIT INT TERM
        if [ "$rw" = 1 ]; then
            if [ "$published" = 1 ] && [ "$result" != 0 ]; then
                cp -p "$BACKUP/original.so" "$temporary" && mv -f "$temporary" "$PLUGIN" || result=2
                rm -f "$HELPER" || result=2
                restore_flags || result=2
                if [ "$(sha "$PLUGIN")" = "$original_hash" ] && [ ! -e "$HELPER" ]; then echo AUTOMATIC_ROLLBACK_VERIFIED;
                else echo MANUAL_RECOVERY_REQUIRED; result=2; fi
            fi
            rm -f "$temporary" "$helper_tmp" || result=2
            sync || result=2
            mount -o "remount,$root_flags" / || result=2
            root_ro || result=2
        fi
        rmdir "$LOCK" || result=2
        printf 'ACTION=%s\nRESULT=%s\nPLUGIN_SHA256=%s\n' "$MODE" "$result" "$(sha "$PLUGIN")" >"$BACKUP/last-result"
        printf '%s\n' "$result" >"$KIT/reports/worker.exit"
        exit "$result"
    }
    trap cleanup EXIT
    trap 'exit 1' INT TERM
    rw=1
    mount -o remount,rw /
    [ "$(identity)" = "$root_identity" ] || die 'Root mount identity changed'
    # Keep a link to the loaded inode: unlinking a mapped last link can prevent ext4 remount-ro.
    ln "$PLUGIN" "$pin"
    if [ -f "$HELPER" ]; then ln "$HELPER" "$pin-nav"; fi
    cp -p "$source" "$temporary"
    chmod 755 "$temporary"
    [ "$(sha "$temporary")" = "$expected" ] || die 'Staging readback failed'
    # Keep the replacement inode too, so automatic/manual restoration does not orphan a mapped candidate.
    ln "$temporary" "$new_pin"
    if [ "$MODE" = install ] || [ "$MODE" = restore-nav ]; then
        cp -p "$KIT/payload/nav-shortcut" "$helper_tmp"
        chmod 755 "$helper_tmp"
        [ "$(sha "$helper_tmp")" = "$(sha "$KIT/payload/nav-shortcut")" ] || die 'NAV staging readback failed'
        ln "$helper_tmp" "$new_pin-nav"
    fi
    published=1
    if [ "$MODE" = install ] || [ "$MODE" = restore-nav ]; then mv -f "$helper_tmp" "$HELPER"; else rm -f "$HELPER"; fi
    mv -f "$temporary" "$PLUGIN"
    rm -f "$DATA/home-shortcut" "$DATA/home-shortcut-probe" "$DATA/nav-shortcut"
    if [ "$MODE" = install ]; then
        touch "$DATA/maintenance"
        if [ "$nav_was_enabled" = 1 ]; then touch "$DATA/nav-shortcut"; fi
    elif [ "$MODE" = restore-nav ]; then touch "$DATA/maintenance" "$DATA/nav-shortcut";
    else restore_flags; fi
    [ "$(sha "$PLUGIN")" = "$expected" ] || die 'Installed readback failed'
    if [ "$MODE" = install ] || [ "$MODE" = restore-nav ]; then
        [ "$(sha "$HELPER")" = "$(sha "$KIT/payload/nav-shortcut")" ] || die 'Installed NAV reader readback failed'
    else
        [ ! -e "$HELPER" ] || die 'NAV reader removal failed'
    fi
    sync
    mount -o "remount,$root_flags" /
    root_ro || die 'Root is not read-only'
    rw=0
    echo PLUGIN_AND_NAV_READER_VERIFIED_ROOT_RO_FULL_HU_REBOOT_REQUIRED
    ;;
diagnose) probe;;
enable)
    connected
    probe
    lines=$(wc -l <"$DATA/app.log")
    touch "$DATA/home-shortcut"
    sleep 3
    tail -n "+$((lines + 1))" "$DATA/app.log" | grep -E 'HomeOwned|HomeShortcut' >"$KIT/reports/enable.log" || :
    cat "$KIT/reports/enable.log"
    if ! grep -q 'active: owned Android Auto main-menu entry' "$KIT/reports/enable.log"; then
        rm -f "$DATA/home-shortcut"
        die 'ENABLE_FAILED_FLAG_REMOVED: see log above; use 05-disable/06-restore'
    fi
    echo HOME_SHORTCUT_ENABLED
    ;;
nav-enable)
    require_loaded
    connected
    [ -x "$HELPER" ] && [ "$(sha "$HELPER")" = "$(sha "$KIT/payload/nav-shortcut")" ] || die 'NAV_HELPER_NOT_INSTALLED'
    touch "$DATA/maintenance"
    rm -f "$DATA/nav-shortcut"
    sleep 3
    if pidof nav-shortcut >/dev/null 2>&1; then die 'NAV_READER_STILL_RUNNING'; fi
    lines=0; if [ -f "$DATA/app.log" ]; then lines=$(wc -l <"$DATA/app.log"); fi
    touch "$DATA/nav-shortcut"
    sleep 4
    tail -n "+$((lines + 1))" "$DATA/app.log" | grep 'NavShortcut' >"$KIT/reports/nav-enable.log" || :
    cat "$KIT/reports/nav-enable.log"
    if ! grep -q 'READY: reader registered' "$KIT/reports/nav-enable.log" || ! pidof nav-shortcut >/dev/null 2>&1; then
        rm -f "$DATA/nav-shortcut"
        die 'NAV_ENABLE_FAILED_FLAG_REMOVED: collect logs; native NAV retained'
    fi
    echo NAV_ENABLED_TEST_MENU_THEN_NAV_WITH_CONNECTED_AA
    ;;
*) die 'Unknown action';;
esac
