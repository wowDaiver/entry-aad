#!/bin/sh
# Copyright (c) 2026 Jiraiya43
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Payload launcher: the same fixed library/Wayland environment as the installed HMI.
set -eu
candidate_dir=${0%/*}
if test "$candidate_dir" = "$0"; then
    candidate_dir=.
fi
export LD_LIBRARY_PATH=/usr/local/lib:/opt/hmi/lib:/usr/lib:/lib
export XDG_RUNTIME_DIR=/run/system/0
export WAYLAND_DISPLAY=wayland-0
exec "$candidate_dir/entry-aad" "$@"
