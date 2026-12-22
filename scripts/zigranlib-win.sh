#!/bin/sh
# Run llvm-ranlib from the zig distribution.
ZIG=${ZIG:-zig}
exec "$ZIG" ranlib "$@"
