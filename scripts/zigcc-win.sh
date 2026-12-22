#!/bin/sh
# Cross-compile helper: run "zig cc" for 64-bit Windows.
# Set ZIG to the zig binary when it is not on PATH.
ZIG=${ZIG:-zig}
exec "$ZIG" cc -target x86_64-windows-gnu "$@"
