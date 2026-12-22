#!/bin/sh
# Run llvm-ar from the zig distribution.
ZIG=${ZIG:-zig}
exec "$ZIG" ar "$@"
